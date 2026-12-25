/*
 * SharkOS SSH client (SSH-2, curve25519-sha256 / ssh-ed25519 / aes128-ctr /
 * hmac-sha2-256). A small outbound counterpart to src/net/ssh.c.
 *
 * Notably: no panics/aborts. On any failure a NULL/-1 is returned and the
 * session is closed. The server is the authoritative protocol reference here,
 * so packet framing, the kex exchange-hash and key derivation intentionally
 * mirror src/net/ssh.c byte for byte.
 */

#include "kernel.h"
#include "net.h"
#include "tls.h"
#include "ssh.h"

#define SSH_CLIENT_VERSION "SSH-2.0-SharkOS_0.1"
#define SSH_MAX_PACKET    65536
#define SSH_STREAM_SIZE   16384
#define SSH_TEXT_SIZE     512
#define SSH_MAX_OUTPUT    32768

typedef struct {
    aes128_t aes;
    uint8_t  counter[16];
    uint8_t  stream[16];
    uint8_t  used;
} ssh_ctr_t;

typedef struct {
    const uint8_t* p;
    uint32_t len;
    uint32_t pos;
    int bad;
} ssh_reader_t;

typedef struct {
    uint8_t* p;
    uint32_t len;
    uint32_t cap;
    int bad;
} ssh_writer_t;

typedef struct ssh_client_s {
    int active;

    /* stream buffer fed by net_tcp_recv */
    uint8_t stream[SSH_STREAM_SIZE];
    uint32_t stream_len;
    uint32_t stream_rd;

    /* packet buffers */
    uint8_t wire[SSH_MAX_PACKET + 64];
    uint32_t wire_len;
    uint32_t packet_need;
    uint32_t packet_len;
    uint8_t length_decrypted;
    uint8_t payload[SSH_MAX_PACKET];
    uint32_t payload_len;

    uint8_t client_version[256];
    uint32_t client_version_len;
    uint8_t server_version[256];
    uint32_t server_version_len;
    uint8_t client_kexinit[2048];
    uint32_t client_kexinit_len;
    uint8_t server_kexinit[1024];
    uint32_t server_kexinit_len;

    uint8_t key_private[32];
    uint8_t key_public[32];
    uint8_t shared[32];
    uint8_t exchange_hash[32];
    uint8_t session_id[32];
    uint8_t host_blob[512];
    uint32_t host_blob_len;
    uint8_t host_pub[32];
    uint8_t host_sign[64];
    uint8_t host_sig_blob[256];
    uint32_t host_sig_blob_len;

    uint8_t in_encrypted;
    uint8_t out_encrypted;
    uint8_t in_ctr_ready;
    uint8_t out_ctr_ready;
    ssh_ctr_t in_ctr;
    ssh_ctr_t out_ctr;
    uint8_t in_mac_key[32];
    uint8_t out_mac_key[32];
    uint32_t in_seq;
    uint32_t out_seq;

    uint8_t state;      /* 0=init 1=kex 2=auth 3=channel 4=shell/exec 5=closed */
    uint32_t channel_client_id;
    uint32_t channel_window;
    uint32_t channel_max_packet;
    uint8_t channel_open;
    uint8_t channel_shell;
    uint8_t channel_exec;
    uint8_t channel_eof;
    uint8_t channel_closed;

    /* exec output staging */
    uint8_t out_buf[SSH_MAX_OUTPUT];
    uint32_t out_buf_len;

    char host_fingerprint[128];
} ssh_client_t;

/* -------------------------------------------------- low level helpers */

static void ssh_writer_init(ssh_writer_t* w, uint8_t* p, uint32_t cap){w->p=p;w->len=0;w->cap=cap;w->bad=0;}
static void ssh_put_bytes(ssh_writer_t* w, const uint8_t* p, uint32_t n){if(w->bad||n>w->cap-w->len){w->bad=1;return;}if(n)memcpy(w->p+w->len,p,n);w->len+=n;}
static void ssh_put_u8(ssh_writer_t* w, uint8_t v){ssh_put_bytes(w,&v,1);}
static void ssh_put_u32(ssh_writer_t* w, uint32_t v){uint8_t b[4]={(uint8_t)(v>>24),(uint8_t)(v>>16),(uint8_t)(v>>8),(uint8_t)v};ssh_put_bytes(w,b,4);}
static void ssh_put_string(ssh_writer_t* w, const uint8_t* p, uint32_t n){ssh_put_u32(w,n);ssh_put_bytes(w,p,n);}
static void ssh_put_text(ssh_writer_t* w, const char* s){ssh_put_string(w,(const uint8_t*)s,(uint32_t)strlen(s));}

static void ssh_reader_init(ssh_reader_t* r, const uint8_t* p, uint32_t len){r->p=p;r->len=len;r->pos=0;r->bad=0;}
static uint8_t ssh_get_u8(ssh_reader_t* r){if(r->pos>=r->len){r->bad=1;return 0;}return r->p[r->pos++];}
static uint32_t ssh_get_u32(ssh_reader_t* r){if(r->len-r->pos<4){r->bad=1;return 0;}uint32_t v=((uint32_t)r->p[r->pos]<<24)|((uint32_t)r->p[r->pos+1]<<16)|((uint32_t)r->p[r->pos+2]<<8)|r->p[r->pos+3];r->pos+=4;return v;}
static const uint8_t* ssh_get_string(ssh_reader_t* r, uint32_t* n){uint32_t len=ssh_get_u32(r);if(r->bad||len>r->len-r->pos){r->bad=1;*n=0;return NULL;}const uint8_t* p=r->p+r->pos;r->pos+=len;*n=len;return p;}

static int ssh_bytes_equal(const uint8_t* a, const uint8_t* b, uint32_t n){uint8_t d=0;for(uint32_t i=0;i<n;i++)d|=a[i]^b[i];return d==0;}
static int ssh_string_is(const uint8_t* p, uint32_t n, const char* text){return p&&n==strlen(text)&&ssh_bytes_equal(p,(const uint8_t*)text,n);}
static int ssh_name_list_has(const uint8_t* p, uint32_t n, const char* name){uint32_t start=0;uint32_t want=(uint32_t)strlen(name);while(start<n){uint32_t end=start;while(end<n&&p[end]!=',')end++;if(end-start==want&&ssh_bytes_equal(p+start,(const uint8_t*)name,want))return 1;start=end+1;}return 0;}

static void ssh_ctr_init(ssh_ctr_t* c, const uint8_t key[16], const uint8_t iv[16]){aes128_init(&c->aes,key);memcpy(c->counter,iv,16);memset(c->stream,0,16);c->used=16;}
static void ssh_ctr_xor(ssh_ctr_t* c, uint8_t* data, uint32_t len){for(uint32_t i=0;i<len;i++){if(c->used==16){aes128_encrypt_block(&c->aes,c->counter,c->stream);for(int j=15;j>=0;j--){c->counter[j]++;if(c->counter[j])break;}c->used=0;}data[i]^=c->stream[c->used++];}}

static void ssh_put_mpint_from_shared(ssh_writer_t* w, const uint8_t little[32]){
    uint8_t be[33];be[0]=0;for(int i=0;i<32;i++)be[i+1]=little[i];
    uint32_t start=1;while(start<33&&be[start]==0)start++;
    if(start==33){ssh_put_u32(w,0);return;}
    if(be[start]&0x80)start--;
    ssh_put_string(w,be+start,33-start);
}

static int ssh_derive_key(const uint8_t* k_mpint, uint32_t k_len, const uint8_t h[32], uint8_t letter, const uint8_t sid[32], uint8_t* out, uint32_t out_len){
    uint32_t done=0;uint8_t previous[32];uint32_t prev_len=0;
    while(done<out_len){
        sha256_ctx_t c;uint8_t digest[32];sha256_init(&c);
        sha256_update(&c,k_mpint,k_len);sha256_update(&c,h,32);
        if(!prev_len){sha256_update(&c,&letter,1);sha256_update(&c,sid,32);}
        else sha256_update(&c,previous,prev_len);
        sha256_final(&c,digest);
        uint32_t n=out_len-done;if(n>32)n=32;
        memcpy(out+done,digest,n);done+=n;memcpy(previous,digest,32);prev_len=32;
    }
    return 0;
}

/* -------------------------------------------------- wire framing */

static int ssh_client_send_packet(ssh_client_t* s, const uint8_t* payload, uint32_t payload_len){
    uint8_t packet[SSH_MAX_PACKET + 64];
    uint8_t mac_input[SSH_MAX_PACKET + 8];
    if(payload_len > SSH_MAX_PACKET - 64)return -1;
    uint32_t block = s->out_encrypted ? 16 : 8;
    uint32_t pad = block - ((4 + 1 + payload_len) % block);if(pad < 4)pad += block;
    uint32_t packet_len = 1 + payload_len + pad;
    uint32_t total = 4 + packet_len;
    if(total + (s->out_encrypted ? 32 : 0) > sizeof(packet))return -1;
    packet[0]=(uint8_t)(packet_len>>24);packet[1]=(uint8_t)(packet_len>>16);packet[2]=(uint8_t)(packet_len>>8);packet[3]=(uint8_t)packet_len;
    packet[4]=(uint8_t)pad;
    if(payload_len)memcpy(packet + 5, payload, payload_len);
    if(pad && crypto_random_bytes(packet + 5 + payload_len, pad) != 0)return -1;
    if(s->out_encrypted){
        mac_input[0]=(uint8_t)(s->out_seq>>24);mac_input[1]=(uint8_t)(s->out_seq>>16);mac_input[2]=(uint8_t)(s->out_seq>>8);mac_input[3]=(uint8_t)s->out_seq;
        memcpy(mac_input+4, packet, total);
        uint8_t mac[32];hmac_sha256(s->out_mac_key,32,mac_input,total+4,mac);
        ssh_ctr_xor(&s->out_ctr, packet, total);
        memcpy(packet+total, mac, 32);total+=32;
    }
    if(net_tcp_send(packet, total) != (int)total)return -1;
    s->out_seq++;
    return 0;
}

static uint32_t ssh_client_stream_take(ssh_client_t* s, uint8_t* out, uint32_t max){
    uint32_t n = s->stream_len - s->stream_rd;
    if(n > max)n = max;
    if(n){memcpy(out, s->stream + s->stream_rd, n);s->stream_rd += n;if(s->stream_rd == s->stream_len)s->stream_rd = s->stream_len = 0;}
    return n;
}

/* Read more bytes from the TCP stream into the buffer. */
static int ssh_client_stream_fill(ssh_client_t* s, uint32_t timeout_ms){
    if(s->stream_rd && s->stream_rd == s->stream_len)s->stream_rd = s->stream_len = 0;
    if(s->stream_rd && s->stream_len == sizeof(s->stream)){uint32_t n = s->stream_len - s->stream_rd;memcpy(s->stream, s->stream + s->stream_rd, n);s->stream_len = n;s->stream_rd = 0;}
    if(s->stream_len == sizeof(s->stream))return 0;
    int n = net_tcp_recv(s->stream + s->stream_len, sizeof(s->stream) - s->stream_len, timeout_ms);
    if(n > 0){s->stream_len += (uint32_t)n;return n;}
    if(n < 0)return -1;
    return 0;
}

/* Parse the next packet. Returns 1 (got a packet), 0 (need more data), -1 (error/close). */
static int ssh_client_packet_next(ssh_client_t* s, uint32_t timeout_ms){
    uint32_t mac_len = s->in_encrypted ? 32 : 0;
    if(s->wire_len < 4){
        uint32_t n = ssh_client_stream_take(s, s->wire + s->wire_len, 4 - s->wire_len);
        s->wire_len += n;
        if(s->wire_len < 4){
            int got = ssh_client_stream_fill(s, timeout_ms);
            if(got < 0)return -1;
            n = ssh_client_stream_take(s, s->wire + s->wire_len, 4 - s->wire_len);
            s->wire_len += n;
            if(s->wire_len < 4)return 0;
            if(got < 0)return -1;
        }
    }
    if(!s->length_decrypted){
        if(s->in_encrypted)ssh_ctr_xor(&s->in_ctr, s->wire, 4);
        s->packet_len = ((uint32_t)s->wire[0]<<24)|((uint32_t)s->wire[1]<<16)|((uint32_t)s->wire[2]<<8)|s->wire[3];
        if(s->packet_len < 5 || s->packet_len > SSH_MAX_PACKET - 64)return -1;
        if(((s->packet_len + 4) & (s->in_encrypted ? 15u : 7u)) != 0)return -1;
        s->packet_need = 4 + s->packet_len + mac_len;
        s->length_decrypted = 1;
    }
    if(s->wire_len < s->packet_need){
        uint32_t n = ssh_client_stream_take(s, s->wire + s->wire_len, s->packet_need - s->wire_len);
        s->wire_len += n;
        if(s->wire_len < s->packet_need){
            int got = ssh_client_stream_fill(s, timeout_ms);
            if(got < 0)return -1;
            n = ssh_client_stream_take(s, s->wire + s->wire_len, s->packet_need - s->wire_len);
            s->wire_len += n;
            if(s->wire_len < s->packet_need)return 0;
        }
    }
    if(s->in_encrypted){
        ssh_ctr_xor(&s->in_ctr, s->wire + 4, s->packet_len);
        uint8_t mac_input[SSH_MAX_PACKET + 8], mac[32];
        mac_input[0]=(uint8_t)(s->in_seq>>24);mac_input[1]=(uint8_t)(s->in_seq>>16);mac_input[2]=(uint8_t)(s->in_seq>>8);mac_input[3]=(uint8_t)s->in_seq;
        memcpy(mac_input+4, s->wire, 4 + s->packet_len);
        hmac_sha256(s->in_mac_key, 32, mac_input, 8 + s->packet_len, mac);
        uint8_t diff = 0;
        for(int i = 0; i < 32; i++)diff |= mac[i] ^ s->wire[4 + s->packet_len + i];
        if(diff)return -1;
    }
    uint32_t padding = s->wire[4];
    if(padding < 4 || padding + 1 > s->packet_len)return -1;
    s->payload_len = s->packet_len - padding - 1;
    if(s->payload_len > sizeof(s->payload))return -1;
    if(s->payload_len)memcpy(s->payload, s->wire + 5, s->payload_len);
    s->in_seq++;
    s->wire_len = 0;
    s->packet_need = 0;
    s->packet_len = 0;
    s->length_decrypted = 0;
    return 1;
}

/* -------------------------------------------------- banner / kex */

static int ssh_client_send_banner(ssh_client_t* s){
    const char* banner = SSH_CLIENT_VERSION "\r\n";
    return net_tcp_send((const uint8_t*)banner, (uint32_t)strlen(banner)) == (int)strlen(banner) ? 0 : -1;
}

/* Read the server banner until end of line. Returns the banner length or -1. */
static int ssh_client_read_banner(ssh_client_t* s){
    int got = 0;
    for(;;){
        uint32_t avail = s->stream_len - s->stream_rd;
        while(s->stream_rd < s->stream_len){
            uint8_t c = s->stream[s->stream_rd++];
            if(c == '\n'){
                uint32_t len = s->server_version_len;
                if(len && s->server_version[len-1] == '\r')len--;
                s->server_version[len] = 0;
                s->server_version_len = len;
                /* shift remainder */
                uint32_t remain = s->stream_len - s->stream_rd;
                if(remain)memcpy(s->stream, s->stream + s->stream_rd, remain);
                s->stream_len = remain;
                s->stream_rd = 0;
                if(s->server_version_len < 8 || !ssh_bytes_equal(s->server_version, (const uint8_t*)"SSH-2.0-", 8))return -1;
                return 0;
            }
            if(s->server_version_len + 1 >= sizeof(s->server_version))return -1;
            s->server_version[s->server_version_len++] = c;
        }
        int n = ssh_client_stream_fill(s, 500);
        if(n < 0)return -1;
        if(!n)return -1;   /* no data within timeout */
        got++;
        if(got > 40)return -1;
    }
}

/* -------------------------------------------------- KEX + crypto */

static int ssh_client_kex_init_send(ssh_client_t* s){
    uint8_t kexinit[1024];
    ssh_writer_t w; ssh_writer_init(&w, kexinit, sizeof(kexinit));
    ssh_put_u8(&w, 20);
    uint8_t cookie[16];
    if(crypto_random_bytes(cookie, sizeof(cookie)) != 0)return -1;
    ssh_put_bytes(&w, cookie, sizeof(cookie));
    ssh_put_text(&w, "curve25519-sha256,curve25519-sha256@libssh.org");
    ssh_put_text(&w, "ssh-ed25519");
    ssh_put_text(&w, "aes128-ctr");
    ssh_put_text(&w, "aes128-ctr");
    ssh_put_text(&w, "hmac-sha2-256");
    ssh_put_text(&w, "hmac-sha2-256");
    ssh_put_text(&w, "none");
    ssh_put_text(&w, "none");
    ssh_put_text(&w, "");
    ssh_put_text(&w, "");
    ssh_put_u8(&w, 0);
    ssh_put_u32(&w, 0);
    if(w.bad)return -1;
    memcpy(s->client_kexinit, kexinit, w.len);
    s->client_kexinit_len = w.len;
    return ssh_client_send_packet(s, kexinit, w.len);
}

static int ssh_client_validate_kexinit(ssh_client_t* s){
    /* parse the server's kexinit */
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 20 || r.len - r.pos < 16)return -1;
    r.pos += 16; /* cookie */
    const uint8_t* lists[10]; uint32_t lens[10];
    for(int i = 0; i < 10; i++)lists[i] = ssh_get_string(&r, &lens[i]);
    uint8_t follows = ssh_get_u8(&r);
    ssh_get_u32(&r);
    if(r.bad || r.pos != r.len)return -1;
    if(!ssh_name_list_has(lists[0], lens[0], "curve25519-sha256") &&
       !ssh_name_list_has(lists[0], lens[0], "curve25519-sha256@libssh.org"))return -1;
    if(!ssh_name_list_has(lists[1], lens[1], "ssh-ed25519"))return -1;
    if(!ssh_name_list_has(lists[2], lens[2], "aes128-ctr"))return -1;
    if(!ssh_name_list_has(lists[3], lens[3], "aes128-ctr"))return -1;
    if(!ssh_name_list_has(lists[4], lens[4], "hmac-sha2-256"))return -1;
    if(!ssh_name_list_has(lists[5], lens[5], "hmac-sha2-256"))return -1;
    if(!ssh_name_list_has(lists[6], lens[6], "none"))return -1;
    if(!ssh_name_list_has(lists[7], lens[7], "none"))return -1;
    if(follows)return -1; /* server sending ECDH init directly is not supported */
    memcpy(s->server_kexinit, s->payload, s->payload_len);
    s->server_kexinit_len = s->payload_len;
    return 0;
}

static int ssh_client_kex_ecdhe_init_send(ssh_client_t* s){
    if(crypto_random_bytes(s->key_private, 32) != 0)return -1;
    x25519_base(s->key_public, s->key_private);
    uint8_t reply[64];
    ssh_writer_t w; ssh_writer_init(&w, reply, sizeof(reply));
    ssh_put_u8(&w, 30);
    ssh_put_string(&w, s->key_public, 32);
    if(w.bad)return -1;
    return ssh_client_send_packet(s, reply, w.len);
}

/* Handle the KEX_ECDH_REPLY + NEWKEYS exchange. Returns 0 on success. */
static int ssh_client_kex_reply_handle(ssh_client_t* s){
    /* need to have processed KEX_ECDH_REPLY packet already (s->payload) */
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 31)return -1;
    uint32_t host_blob_len, key_public_len, sig_blob_len;
    const uint8_t* host_blob = ssh_get_string(&r, &host_blob_len);
    const uint8_t* server_ephemeral_pub = ssh_get_string(&r, &key_public_len);
    const uint8_t* sig_blob = ssh_get_string(&r, &sig_blob_len);
    if(r.bad || r.pos != r.len)return -1;
    if(host_blob_len > sizeof(s->host_blob) || key_public_len != 32 || sig_blob_len > sizeof(s->host_sig_blob))return -1;
    if(key_public_len != 32)return -1;

    memcpy(s->host_blob, host_blob, host_blob_len);
    s->host_blob_len = host_blob_len;
    memcpy(s->host_sig_blob, sig_blob, sig_blob_len);
    s->host_sig_blob_len = sig_blob_len;

    /* extract host public key: host_blob = string("ssh-ed25519") + string(pub) */
    ssh_reader_t hr; ssh_reader_init(&hr, host_blob, host_blob_len);
    uint32_t algo_len; const uint8_t* algo = ssh_get_string(&hr, &algo_len);
    if(hr.bad || algo_len != 11 || !ssh_bytes_equal(algo, (const uint8_t*)"ssh-ed25519", 11))return -1;
    uint32_t pub_len; const uint8_t* pub = ssh_get_string(&hr, &pub_len);
    if(hr.bad || hr.pos != hr.len || pub_len != 32)return -1;
    memcpy(s->host_pub, pub, 32);

    /* extract signature: sig_blob = string("ssh-ed25519") + string(sig) */
    ssh_reader_t sr; ssh_reader_init(&sr, sig_blob, sig_blob_len);
    uint32_t salgo_len; const uint8_t* salgo = ssh_get_string(&sr, &salgo_len);
    if(sr.bad || salgo_len != 11 || !ssh_bytes_equal(salgo, (const uint8_t*)"ssh-ed25519", 11))return -1;
    uint32_t sig_len; const uint8_t* sig = ssh_get_string(&sr, &sig_len);
    if(sr.bad || sr.pos != sr.len || sig_len != 64)return -1;
    memcpy(s->host_sign, sig, 64);

    /* compute shared secret */
    x25519(s->shared, s->key_private, server_ephemeral_pub);
    uint8_t nonzero = 0;
    for(int i = 0; i < 32; i++)nonzero |= s->shared[i];
    if(!nonzero)return -1;

    /* mpint of the shared secret */
    uint8_t kenc[40];
    ssh_writer_t kw; ssh_writer_init(&kw, kenc, sizeof(kenc));
    ssh_put_mpint_from_shared(&kw, s->shared);
    if(kw.bad)return -1;

    /* exchange hash = client_banner || server_banner || client_kexinit || server_kexinit || host_blob || client_ephemeral_pub || server_ephemeral_pub || kenc */
    uint8_t exchange[4096];
    ssh_writer_t ew; ssh_writer_init(&ew, exchange, sizeof(exchange));
    ssh_put_string(&ew, s->client_version, s->client_version_len);
    ssh_put_string(&ew, s->server_version, s->server_version_len);
    ssh_put_string(&ew, s->client_kexinit, s->client_kexinit_len);
    ssh_put_string(&ew, s->server_kexinit, s->server_kexinit_len);
    ssh_put_string(&ew, s->host_blob, s->host_blob_len);
    ssh_put_string(&ew, s->key_public, 32);
    ssh_put_string(&ew, server_ephemeral_pub, 32);
    ssh_put_bytes(&ew, kenc, kw.len);
    if(ew.bad)return -1;
    sha256(exchange, ew.len, s->exchange_hash);
    memcpy(s->session_id, s->exchange_hash, 32);

    /* verify the server's signature with the host public key */
    if(ed25519_verify(s->host_pub, s->exchange_hash, 32, s->host_sign) != 1)return -1;

    /* fingerprint: sha256 of host_blob */
    uint8_t fp[32];
    sha256(s->host_blob, s->host_blob_len, fp);
    static const char hex[] = "0123456789abcdef";
    for(int i = 0; i < 32; i++){s->host_fingerprint[i*2] = hex[fp[i] >> 4];s->host_fingerprint[i*2+1] = hex[fp[i] & 0xf];}
    s->host_fingerprint[64] = 0;

    /* derive keys */
    uint8_t iv_c2s[16], iv_s2c[16], key_c2s[16], key_s2c[16], mac_c2s[32], mac_s2c[32];
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'A', s->session_id, iv_c2s, 16);
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'B', s->session_id, iv_s2c, 16);
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'C', s->session_id, key_c2s, 16);
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'D', s->session_id, key_s2c, 16);
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'E', s->session_id, mac_c2s, 32);
    ssh_derive_key(kenc, kw.len, s->exchange_hash, 'F', s->session_id, mac_s2c, 32);

    ssh_ctr_init(&s->out_ctr, key_c2s, iv_c2s);
    ssh_ctr_init(&s->in_ctr, key_s2c, iv_s2c);
    memcpy(s->out_mac_key, mac_c2s, 32);
    memcpy(s->in_mac_key, mac_s2c, 32);
    s->out_ctr_ready = 1;
    s->in_ctr_ready = 1;

    /* send NEWKEYS (unencrypted) */
    uint8_t newkeys_pkt[5];
    {
        ssh_writer_t nw; ssh_writer_init(&nw, newkeys_pkt, sizeof(newkeys_pkt));
        ssh_put_u8(&nw, 21);
        if(nw.bad)return -1;
        if(ssh_client_send_packet(s, newkeys_pkt, nw.len) != 0)return -1;
    }
    s->out_encrypted = 1;
    return 0;
}

/* -------------------------------------------------- SERVICE / auth */

static int ssh_client_service_request(ssh_client_t* s, const char* service){
    uint8_t p[256];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 5); /* SERVICE_REQUEST */
    ssh_put_string(&w, (const uint8_t*)service, (uint32_t)strlen(service));
    if(w.bad)return -1;
    return ssh_client_send_packet(s, p, w.len);
}

static int ssh_client_service_accept_handle(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 6)return -1; /* SERVICE_ACCEPT */
    uint32_t n; const uint8_t* name = ssh_get_string(&r, &n);
    if(r.bad || r.pos != r.len || !ssh_string_is(name, n, "ssh-userauth"))return -1;
    return 0;
}

static int ssh_client_userauth_request(ssh_client_t* s, const char* user, const char* password){
    uint8_t p[512];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 50); /* USERAUTH_REQUEST */
    ssh_put_string(&w, (const uint8_t*)user, (uint32_t)strlen(user));
    ssh_put_string(&w, (const uint8_t*)"ssh-connection", 15);
    ssh_put_text(&w, "password");
    ssh_put_u8(&w, 0); /* change not allowed */
    ssh_put_string(&w, (const uint8_t*)password, (uint32_t)strlen(password));
    if(w.bad)return -1;
    return ssh_client_send_packet(s, p, w.len);
}

static int ssh_client_userauth_success_handle(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 52)return -1; /* USERAUTH_SUCCESS */
    return 0;
}

static int ssh_client_userauth_failure_handle(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 51)return -1; /* USERAUTH_FAILURE */
    return -1;
}

/* -------------------------------------------------- channel helpers */

static int ssh_client_channel_open(ssh_client_t* s){
    uint8_t p[64];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 90); /* CHANNEL_OPEN */
    ssh_put_string(&w, (const uint8_t*)"session", 7);
    ssh_put_u32(&w, 0);          /* sender: our channel id */
    ssh_put_u32(&w, 65536);      /* window */
    ssh_put_u32(&w, 32768);      /* max packet */
    if(w.bad)return -1;
    s->channel_client_id = 0;
    s->channel_window = 65536;
    s->channel_max_packet = 32768;
    return ssh_client_send_packet(s, p, w.len);
}

static int ssh_client_channel_open_confirm(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 91)return -1;  /* CHANNEL_OPEN_CONFIRMATION */
    uint32_t recipient = ssh_get_u32(&r);
    if(r.bad || recipient != s->channel_client_id)return -1;
    s->channel_open = 1;
    return 0;
}

static int ssh_client_channel_request_exec(ssh_client_t* s, const char* command){
    uint32_t cmdlen = (uint32_t)strlen(command);
    if(cmdlen >= sizeof(uint32_t))return -1;
    uint8_t p[1024];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 98); /* CHANNEL_REQUEST */
    ssh_put_u32(&w, s->channel_client_id);
    ssh_put_string(&w, (const uint8_t*)"exec", 4);
    ssh_put_u8(&w, 1); /* want */
    ssh_put_string(&w, (const uint8_t*)command, cmdlen);
    if(w.bad)return -1;
    s->channel_exec = 1;
    return ssh_client_send_packet(s, p, w.len);
}

static int ssh_client_channel_request_shell(ssh_client_t* s){
    uint8_t p[64];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 98); /* CHANNEL_REQUEST */
    ssh_put_u32(&w, s->channel_client_id);
    ssh_put_string(&w, (const uint8_t*)"shell", 5);
    ssh_put_u8(&w, 1); /* want */
    if(w.bad)return -1;
    s->channel_shell = 1;
    return ssh_client_send_packet(s, p, w.len);
}

static int ssh_client_channel_success(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 99)return -1; /* CHANNEL_SUCCESS */
    uint32_t recipient = ssh_get_u32(&r);
    if(r.bad || recipient != s->channel_client_id)return -1;
    return 0;
}

static int ssh_client_channel_data(ssh_client_t* s, char* out, uint32_t max, uint32_t* out_len){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 94)return -1; /* CHANNEL_DATA */
    uint32_t recipient = ssh_get_u32(&r);
    uint32_t n; const uint8_t* data = ssh_get_string(&r, &n);
    if(r.bad || r.pos != r.len || recipient != s->channel_client_id)return -1;
    uint32_t take = n < max ? n : max;
    if(take)memcpy(out, data, take);
    if(out_len)*out_len = take;
    /* window adjust: tell the server we consumed n bytes */
    uint8_t p[9];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 93); /* CHANNEL_WINDOW_ADJUST */
    ssh_put_u32(&w, s->channel_client_id);
    ssh_put_u32(&w, n);
    if(w.bad)return -1;
    if(ssh_client_send_packet(s, p, w.len) != 0)return -1;
    return 0;
}

static int ssh_client_channel_exit_status(ssh_client_t* s, uint32_t* status_out){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 98)return -1; /* CHANNEL_EXIT_STATUS (as a request) */
    uint32_t recipient = ssh_get_u32(&r);
    uint32_t n; const uint8_t* name = ssh_get_string(&r, &n);
    uint8_t want = ssh_get_u8(&r);
    uint32_t status = ssh_get_u32(&r);
    if(r.bad || r.pos != r.len || recipient != s->channel_client_id || want)return -1;
    if(!ssh_string_is(name, n, "exit-status"))return -1;
    if(status_out)*status_out = status;
    return 0;
}

static int ssh_client_channel_close(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 96 && ssh_get_u8(&r) != 97)return -1; /* CHANNEL_CLOSE / EOF */
    uint32_t recipient = ssh_get_u32(&r);
    (void)recipient;
    s->channel_closed = 1;
    return 0;
}

static int ssh_client_channel_failure(ssh_client_t* s){
    ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
    if(ssh_get_u8(&r) != 100)return -1; /* CHANNEL_FAILURE */
    return -1;
}

/* -------------------------------------------------- session helpers */

static void ssh_client_teardown(ssh_client_t* s){
    if(!s)return;
    s->active = 0;
    net_tcp_close();
    kfree(s);
}

static int ssh_client_send_raw(ssh_client_t* s, const uint8_t* data, uint32_t len){
    return net_tcp_send(data, len) == (int)len ? 0 : -1;
}

/* -------------------------------------------------- public API */

/* Parse "hostpart" into host and optional port. *port is set. */
static int ssh_client_parse_hostport(const char* hostport, char* host, uint32_t hostcap, uint16_t* port){
    uint32_t plen = (uint32_t)strlen(hostport);
    if(plen == 0 || plen >= hostcap)return -1;
    /* find last ':' */
    const char* colon = NULL;
    for(uint32_t i = 0; i < plen; i++)if(hostport[i] == ':')colon = hostport + i;
    if(colon){
        uint32_t hlen = (uint32_t)(colon - hostport);
        if(hlen == 0 || hlen >= hostcap)return -1;
        memcpy(host, hostport, hlen);host[hlen] = 0;
        uint32_t p = 0;
        for(const char* q = colon + 1; *q; q++){
            if(*q < '0' || *q > '9')return -1;
            p = p * 10u + (uint32_t)(*q - '0');
            if(p > 65535)return -1;
        }
        if(p == 0)return -1;
        *port = (uint16_t)p;
        return 0;
    }
    memcpy(host, hostport, plen);host[plen] = 0;
    *port = 22;
    return 0;
}

/* Resolve either a host name or an IPv4 literal. Returns 1 on success. */
static int ssh_client_resolve(const char* host, uint8_t* ip_out){
    if(net_parse_ip4(host, ip_out))return 1;
    return net_dns_lookup(host, ip_out);
}

ssh_client_t* ssh_client_connect(const char* host, uint16_t port, const char* user, const char* password){
    if(!host || !user || !password || !*host || !*user)return NULL;

    uint8_t ip[4];
    if(!ssh_client_resolve(host, ip))return NULL;

    ssh_client_t* s = (ssh_client_t*)kmalloc(sizeof(ssh_client_t));
    if(!s)return NULL;
    memset(s, 0, sizeof(*s));
    s->active = 1;

    /* open TCP connection to the server */
    if(net_tcp_open(ip, port) < 0){kfree(s);return NULL;}

    /* send local banner */
    if(ssh_client_send_banner(s) != 0)goto fail;
    /* receive server banner */
    if(ssh_client_read_banner(s) != 0)goto fail;
    s->client_version_len = 0;
    {
        const char* v = SSH_CLIENT_VERSION;
        uint32_t n = (uint32_t)strlen(v);
        if(n > sizeof(s->client_version))n = sizeof(s->client_version);
        memcpy(s->client_version, v, n);
        s->client_version_len = n;
    }

    /* KEX_INIT: send */
    if(ssh_client_kex_init_send(s) != 0)goto fail;
    /* read server KEX_INIT */
    {
        int rc = ssh_client_packet_next(s, 3000);
        if(rc < 0)goto fail;
        if(rc == 0)goto fail;
        if(ssh_client_validate_kexinit(s) != 0)goto fail;
    }
    /* KEX_ECDH_INIT: send */
    if(ssh_client_kex_ecdhe_init_send(s) != 0)goto fail;
    /* read KEX_ECDH_REPLY */
    {
        int rc = ssh_client_packet_next(s, 3000);
        if(rc < 0)goto fail;
        if(rc == 0)goto fail;
        if(ssh_client_kex_reply_handle(s) != 0)goto fail;
    }
    /* read server NEWKEYS */
    {
        int rc = ssh_client_packet_next(s, 3000);
        if(rc < 0)goto fail;
        if(rc == 0)goto fail;
        ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
        if(ssh_get_u8(&r) != 21)goto fail;
        s->in_encrypted = 1;
    }
    /* SERVICE_REQUEST */
    if(ssh_client_service_request(s, "ssh-userauth") != 0)goto fail;
    /* read SERVICE_ACCEPT */
    {
        int rc = ssh_client_packet_next(s, 3000);
        if(rc != 1)goto fail;
        if(ssh_client_service_accept_handle(s) != 0)goto fail;
    }
    /* USERAUTH_REQUEST */
    if(ssh_client_userauth_request(s, user, password) != 0)goto fail;
    /* read USERAUTH_SUCCESS/FAILURE */
    {
        int rc = ssh_client_packet_next(s, 3000);
        if(rc != 1)goto fail;
        if(ssh_client_userauth_success_handle(s) == 0){
            /* success: keep going */
        } else {
            /* failure: check failure packet */
            ssh_reader_t r; ssh_reader_init(&r, s->payload, s->payload_len);
            uint8_t t = ssh_get_u8(&r);
            if(t == 51){ /* USERAUTH_FAILURE */
                goto fail;
            }
            goto fail;
        }
    }
    s->state = 2; /* channel phase */
    return s;

fail:
    ssh_client_teardown(s);
    return NULL;
}

const char* ssh_client_host_fingerprint(ssh_client_t* cli){
    if(!cli)return "";
    return cli->host_fingerprint;
}

int ssh_client_exec(ssh_client_t* cli, const char* command, char* out, uint32_t outcap, uint32_t* out_len){
    if(!cli || !command || !out || !outcap)return -1;
    uint32_t total = 0;
    if(out_len)*out_len = 0;

    /* open session channel */
    if(ssh_client_channel_open(cli) != 0)return -1;
    /* wait for CHANNEL_OPEN_CONFIRMATION */
    int open_ok = 0;
    int timeouts = 0;
    while(!open_ok && timeouts < 2000){
        int r = ssh_client_packet_next(cli, 500);
        if(r < 0)return -1;
        if(r == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 91){
            if(ssh_client_channel_open_confirm(cli) != 0)return -1;
            open_ok = 1;
            continue;
        }
        if(type == 100){(void)ssh_client_channel_failure(cli);return -1;}
        if(type == 96 || type == 97){if(ssh_client_channel_close(cli) != 0)return -1;return -1;}
        /* ignore others */
    }
    if(!open_ok)return -1;

    /* send exec request */
    if(ssh_client_channel_request_exec(cli, command) != 0)return -1;

    /* wait for CHANNEL_SUCCESS */
    open_ok = 0;
    timeouts = 0;
    while(!open_ok && timeouts < 2000){
        int r = ssh_client_packet_next(cli, 500);
        if(r < 0)return -1;
        if(r == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 99){
            if(ssh_client_channel_success(cli) != 0)return -1;
            open_ok = 1;
            continue;
        }
        if(type == 100){(void)ssh_client_channel_failure(cli);return -1;}
        if(type == 96 || type == 97){if(ssh_client_channel_close(cli) != 0)return -1;return -1;}
        /* ignore others */
    }
    if(!open_ok)return -1;

    /* collect output until channel closes */
    timeouts = 0;
    uint8_t got_close = 0;
    while(!got_close && timeouts < 3000){
        int rc = ssh_client_packet_next(cli, 500);
        if(rc < 0)return -1;
        if(rc == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 94){ /* CHANNEL_DATA */
            uint32_t room = outcap - 1 - total;
            uint32_t n = 0;
            if(ssh_client_channel_data(cli, out + total, room, &n) != 0)return -1;
            total += n;
            if(total >= outcap - 1){ out[total] = 0; if(out_len)*out_len = total; return 0; }
            continue;
        }
        if(type == 98){ /* CHANNEL_EXIT_STATUS */
            uint32_t st = 0;
            (void)ssh_client_channel_exit_status(cli, &st);
            continue;
        }
        if(type == 96 || type == 97){ /* CHANNEL_CLOSE / CHANNEL_EOF */
            if(ssh_client_channel_close(cli) != 0)return -1;
            got_close = 1;
            break;
        }
        /* ignore others */
    }
    out[total] = 0;
    if(out_len)*out_len = total;
    return 0;
}

int ssh_client_shell_open(ssh_client_t* cli){
    if(!cli)return -1;
    if(ssh_client_channel_open(cli) != 0)return -1;

    /* wait for CHANNEL_OPEN_CONFIRMATION */
    int open_ok = 0;
    int timeouts = 0;
    while(!open_ok && timeouts < 2000){
        int r = ssh_client_packet_next(cli, 500);
        if(r < 0)return -1;
        if(r == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 91){if(ssh_client_channel_open_confirm(cli) != 0)return -1;open_ok = 1;break;}
        if(type == 100){(void)ssh_client_channel_failure(cli);return -1;}
        if(type == 96 || type == 97){if(ssh_client_channel_close(cli) != 0)return -1;return -1;}
        /* ignore others */
    }
    if(!open_ok)return -1;

    if(ssh_client_channel_request_shell(cli) != 0)return -1;

    /* wait for CHANNEL_SUCCESS of the shell request */
    int got_success = 0;
    timeouts = 0;
    while(!got_success && timeouts < 2000){
        int r = ssh_client_packet_next(cli, 500);
        if(r < 0)return -1;
        if(r == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 99){if(ssh_client_channel_success(cli) != 0)return -1;got_success = 1;break;}
        if(type == 100){(void)ssh_client_channel_failure(cli);return -1;}
        if(type == 96 || type == 97){if(ssh_client_channel_close(cli) != 0)return -1;return -1;}
        if(type == 94){
            uint32_t n = 0;
            char tmp[8192];
            if(ssh_client_channel_data(cli, tmp, sizeof(tmp), &n) != 0)return -1;
            if(n > 0 && (cli->out_buf_len + n) < (uint32_t)sizeof(cli->out_buf)){
                memcpy(cli->out_buf + cli->out_buf_len, tmp, n);
                cli->out_buf_len += n;
            }
            continue;
        }
        /* ignore others */
    }
    if(!got_success)return -1;
    return 0;
}

int ssh_client_shell_send(ssh_client_t* cli, const char* data, uint32_t len){
    if(!cli || !data || !len)return -1;
    uint8_t p[4096];
    ssh_writer_t w; ssh_writer_init(&w, p, sizeof(p));
    ssh_put_u8(&w, 94); /* CHANNEL_DATA */
    ssh_put_u32(&w, cli->channel_client_id);
    ssh_put_string(&w, (const uint8_t*)data, len);
    if(w.bad)return -1;
    return ssh_client_send_packet(cli, p, w.len);
}

int ssh_client_shell_recv(ssh_client_t* cli, char* out, uint32_t max, uint32_t timeout_ms){
    if(!cli || !out || !max)return -1;
    /* drain any stashed output (e.g. prompt) first */
    if(cli->out_buf_len){
        uint32_t n = cli->out_buf_len < max ? cli->out_buf_len : max;
        memcpy(out, cli->out_buf, n);
        uint32_t keep = cli->out_buf_len - n;
        if(keep){uint8_t* src = cli->out_buf + n;uint8_t* dst = cli->out_buf;for(uint32_t i = 0; i < keep; i++)dst[i] = src[i];}
        cli->out_buf_len -= n;
        return (int)n;
    }
    uint32_t total = 0;
    int timeouts = 0;
    while(total < max && timeouts < 20){
        int rc = ssh_client_packet_next(cli, timeout_ms);
        if(rc < 0)return -1;
        if(rc == 0){timeouts++;continue;}
        timeouts = 0;
        uint8_t type = cli->payload[0];
        if(type == 94){
            uint32_t n = 0;
            char buf[4096];
            if(ssh_client_channel_data(cli, buf, sizeof(buf), &n) != 0)return -1;
            uint32_t room = max - total;
            if(n > room)n = room;
            if(n){memcpy(out + total, buf, n);total += n;}
            return (int)total;
        }
        if(type == 96 || type == 97){
            if(ssh_client_channel_close(cli) != 0)return -1;
            return total ? (int)total : 0;
        }
        /* ignore other packets */
    }
    return (int)total;
}

void ssh_client_close(ssh_client_t* cli){
    ssh_client_teardown(cli);
}
