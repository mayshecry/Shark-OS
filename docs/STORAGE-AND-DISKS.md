# Storage, disks and the host toolchain

## Disk detection

Boot the desktop ISO, choose a live session, and run `disks` in the shell.
A disk is listed only after a completed ATA IDENTIFY and record checks. The
model and byte count come from the device; `inventory only` means the driver
will not issue data transfers. The shell reports PCI AHCI separately: a
controller is not evidence of an attached disk. An active direct SATA port
must answer IDENTIFY before an AHCI disk is listed.

`/System/devices` and `/System/partitions` come from the live drive inventory;
they do not contain sample disk entries, and `/System/partitions` is a
whole-device inventory rather than a partition parser. Installed sessions use
their boot-time enumeration to avoid renumbering their backing device.

AHCI uses polled DMA, a fixed per-port bounce buffer, non-queued LBA48
reads/writes and a cache flush on writes. A command failure stops further
I/O on that port.

## SharkFS snapshots

The installed desktop stores its working file tree in two checksummed banks
on a dedicated data partition. A new snapshot is flushed before its header
is published; if the newest snapshot is damaged at boot, SharkOS tries the
older one. If neither is readable it runs in RAM rather than formatting the
volume. The boot ESP is not used as a writable desktop filesystem.

Limits: 128 nodes, 64 children per directory, 31-byte names, and just under
4 MiB per snapshot for file bytes **and** metadata. `sync` reports the
storage status and should be run before power-off. Do not attach multiple
installations made from the same image at once: ambiguous matches disable
saving. See [INSTALL-AND-CC.md](INSTALL-AND-CC.md) for installation and
Explorer details.

## ATA FAT16 volumes

SharkOS probes ATA PIO disks during boot. The shell `mount` command detects
available drives and mounts FAT16 volumes from either a partition table or a
superfloppy volume. The first mount without an explicit mountpoint creates
`/mnt/diskN`.

```text
mount
mount 0
cd /mnt/disk0
ls
cat readme.txt
edit readme.txt
```

An explicit existing directory can be supplied as the second argument:
`mount 0 /mnt`. Use `umount /mnt/disk0` to detach a mounted volume.
Filesystem traversal supports FAT16 8.3 names and ordinary directories.
File data is cached in the kernel filesystem, and Ctrl+S writes it back to
the original FAT16 clusters and updates the directory entry. Edits must fit
in the file's existing cluster allocation; this driver does not allocate or
free clusters, create persistent directory entries, support FAT32, long
filenames, or large files beyond SharkOS's RAM file limit. `touch`, `mkdir`,
and copies into a mounted directory are RAM overlays and disappear after
unmount. Back up disks before testing: SharkOS runs entirely in ring 0.

## In-guest compiler and host toolchain

The desktop shell also has an in-guest compiler: `cc -c square.c -o square.o`
(alias `tcc`) produces a standard x86-64 ELF relocatable object, while
`cc hello.c` links a SharkOS application. See
[INSTALL-AND-CC.md](INSTALL-AND-CC.md#compiling-inside-sharkos) for header
support, application format and limits.

On the host, `make` builds all images offline with GNU make, GCC, binutils,
Python 3.8+, gzip, bzip2, tar, xorriso and mtools. TinyCC and musl sources
and their license notices are included under `vendor/`. Set
`PYTHON=/absolute/path/to/python3` if the default interpreter is unsuitable.

## Storage tests

```sh
make -j2
make test-sharkapi
qemu-system-x86_64 -m 512 -cdrom sharkos.iso -serial stdio
```

Then run `disks`, `mount`, and `cat /System/devices` inside the guest.
