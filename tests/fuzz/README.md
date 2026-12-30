# FS-07 storage parser fuzzing

The storage fuzz target is read-only. It exercises the bounded HIOS GPT,
FatFs/FAT32, ext2, ext4 and JBD2 inspection entry points against an immutable
memory-backed image. When an image mounts, it also exercises bounded root
directory enumeration and inode reads. The FatFs wrapper's disk-write hook
returns write-protected and is never called by this target.

## Local run

Use a native Clang/LLVM installation with libFuzzer and sanitizers; Docker is
not used.

```sh
clang -std=c11 -O1 -g -fno-omit-frame-pointer \
  -fsanitize=fuzzer,address,undefined \
  -I services/storage/include -I third_party/fatfs-r0.16 \
  tests/fuzz/hios_storage_fuzz.c \
  services/storage/src/hios_block.c services/storage/src/hios_gpt.c \
  services/storage/src/hios_ext2.c services/storage/src/hios_ext4.c \
  services/storage/src/hios_jbd2.c services/storage/src/hios_fatfs.c \
  services/storage/src/hios_fatfs_diskio.c third_party/fatfs-r0.16/ff.c \
  -o /tmp/hios-storage-fuzz

mkdir -p /tmp/hios-storage-corpus
printf 'EFI PART' > /tmp/hios-storage-corpus/gpt-signature
printf '\\x55\\xaa' > /tmp/hios-storage-corpus/mbr-signature
printf '\\x53\\xef' > /tmp/hios-storage-corpus/ext-magic
printf '\\xc0\\x3b\\x39\\x98' > /tmp/hios-storage-corpus/jbd2-magic
dd if=/dev/zero of=/tmp/hios-storage-corpus/zero-sector bs=512 count=1 status=none

ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1 \
  /tmp/hios-storage-fuzz -max_len=131072 -timeout=2 \
    -dict=tests/fuzz/storage.dict /tmp/hios-storage-corpus
```

The required CI smoke run executes 5,000 libFuzzer mutations with a 128 KiB
maximum input and ASan/UBSan. Run longer locally and retain any crashing or
interesting input under a named regression-corpus entry before fixing it.
The target's bounded directory walk is deliberately limited to eight entries
per call; it is a parser fuzz entry point, not a namespace-proof substitute.

A fuzz smoke pass is evidence only for the exact source and mutation budget
run. It does not establish exhaustive parser correctness, a completed
security audit, or physical storage qualification.
