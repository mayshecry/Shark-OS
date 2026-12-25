SharkSSH Client — patch bundle
=============================
Contents:
  README.txt        this file
  ssh-client.patch  unified diff (a/ b/ prefixes) covering the SSH-client
                    changes. src/net/ssh_client.c is included as a full
                    "new file" hunk inside the patch — no separate
                    file-creation step is needed.

Patched files:
  Makefile                 desktop + server link rules, SERVER32 sources
  include/ssh.h            public ssh_client_* API
  include/tls.h            ed25519_verify prototype
  src/net/ed25519.c        ed25519_verify export
  src/shell/commands.c     cmd_ssh command (desktop + server variants)
  src/net/ssh_client.c     new client (not present in the base tree)

How to apply — from the repository root (the directory that contains
Makefile, src/ and include/):
  - git:   git apply ssh-client.patch
  - or:    patch -p1 < ssh-client.patch

Do NOT extract/copy src/net/ssh_client.c by hand before applying — the
patch already creates it, and a pre-existing file will make git apply fail.

The patch is verified to apply cleanly with both tools against an unmodified
checkout of the base tree, and the applied files match the working tree
byte-for-byte.

Deliberately NOT included (unrelated to the SSH client):
  - src/server/main.c install/erase-confirmation changes
  - build output (desktop/, doom/, sharkos*.bin, ...)
  - host test harnesses (test_ed25519, test_wire) — see workspace README
