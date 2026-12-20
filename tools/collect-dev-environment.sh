#!/usr/bin/env bash
# HIOS development-environment inventory.
# Read-only inspection; writes only the requested Markdown report.
# Does not install packages, change configuration, or run builds.
set -Eeuo pipefail
umask 077

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
OUTPUT="${1:-${REPO_ROOT}/inventory/dev-environment-report.md}"
mkdir -p -- "$(dirname -- "$OUTPUT")"

tool() {
  local name="$1"
  local version_arg="${2:---version}"
  local version=""

  if command -v "$name" >/dev/null 2>&1; then
    version="$("$name" "$version_arg" 2>&1 | head -n 1 | tr '\t' ' ' | cut -c1-180 || true)"
    printf -- '- **%s:** available' "$name" >> "$OUTPUT"
    [[ -n "$version" ]] && printf ' — %s' "$version" >> "$OUTPUT"
    printf '\n' >> "$OUTPUT"
  else
    printf -- '- **%s:** not found\n' "$name" >> "$OUTPUT"
  fi
}

{
  printf '# HIOS development environment inventory\n\n'
  printf -- '- Collected (UTC): %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
  printf -- '- Collection: read-only user-space inspection\n'
  printf -- '- Root required: no\n'
  printf -- '- No package installation, build, bootloader, firmware, EFI-variable or disk operation is performed\n'
  printf -- '- Hostname, username, serial numbers, UUIDs, MAC/IP addresses and full filesystem paths are not recorded\n'
} > "$OUTPUT"

printf '\n## Host and repository\n\n' >> "$OUTPUT"
printf -- '- Distribution: ' >> "$OUTPUT"
if [[ -r /etc/os-release ]]; then
  . /etc/os-release
  printf '%s\n' "${PRETTY_NAME:-unknown}" >> "$OUTPUT"
else
  printf 'unknown\n' >> "$OUTPUT"
fi
printf -- '- Architecture: %s\n' "$(uname -m)" >> "$OUTPUT"
printf -- '- Kernel: %s\n' "$(uname -r)" >> "$OUTPUT"
printf -- '- Online logical CPUs: %s\n' "$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf unknown)" >> "$OUTPUT"
if [[ -r /proc/meminfo ]]; then
  awk '/^MemTotal:/ {printf "- RAM visible to Linux: %.1f GiB\n", $2 / 1024 / 1024}
       /^MemAvailable:/ {printf "- RAM available at collection: %.1f GiB\n", $2 / 1024 / 1024}' /proc/meminfo >> "$OUTPUT"
fi
free_gib="$(df -Pk "$REPO_ROOT" 2>/dev/null | awk 'NR==2 {printf "%.1f", $4 / 1024 / 1024}')"
printf -- '- Free space on the filesystem containing this HIOS checkout: %s GiB\n' "${free_gib:-unknown}" >> "$OUTPUT"

if git -C "$REPO_ROOT" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  printf -- '- HIOS Git branch: %s\n' "$(git -C "$REPO_ROOT" branch --show-current 2>/dev/null || printf unknown)" >> "$OUTPUT"
  printf -- '- HIOS Git revision: %s\n' "$(git -C "$REPO_ROOT" rev-parse --short HEAD 2>/dev/null || printf unknown)" >> "$OUTPUT"
  dirty_count="$(git -C "$REPO_ROOT" status --porcelain 2>/dev/null | wc -l | tr -d ' ')"
  printf -- '- Modified/untracked paths in checkout: %s\n' "${dirty_count:-unknown}" >> "$OUTPUT"
fi

printf '\n## CPU features relevant to candidate builds\n\n' >> "$OUTPUT"
if [[ -r /proc/cpuinfo ]]; then
  cpu_flags="$(awk -F: '/^flags[[:space:]]*:/ {print $2; exit}' /proc/cpuinfo)"
  for flag in pat xsave fpu sse pdpe1gb fsgsbase; do
    case " ${cpu_flags:-} " in
      *" $flag "*) result="present in Linux CPU flags" ;;
      *) result="not reported by Linux; re-check CPUID before configuring a kernel" ;;
    esac
    printf -- '- %s: %s\n' "$flag" "$result" >> "$OUTPUT"
  done
else
  printf 'Linux CPU flags are unavailable; feature status is unknown.\n' >> "$OUTPUT"
fi

printf '\n## Core build tools\n\n' >> "$OUTPUT"
tool git
tool make
tool gcc
tool g++
tool clang
tool clang++
tool ld.lld
tool cmake
tool ninja
tool python3
tool perl
tool pkg-config
tool ccache
tool sccache
tool shellcheck
tool shfmt

printf '\n## L4Re / Fiasco toolchain\n\n' >> "$OUTPUT"
tool ham
tool x86_64-linux-gnu-gcc
tool x86_64-linux-gnu-g++
tool x86_64-linux-gnu-ld
tool x86_64-pc-linux-gnu-gcc
tool x86_64-elf-gcc

printf '\n## seL4 / Microkit toolchain\n\n' >> "$OUTPUT"
tool repo
tool rustc
tool cargo
tool rustup

printf '\n## Emulator and boot-image tools\n\n' >> "$OUTPUT"
tool qemu-system-x86_64
tool qemu-img
tool grub-mkrescue
tool grub-file
tool xorriso
tool mcopy
tool mkfs.fat
tool gdb
tool gdb-multiarch
tool socat

printf '\n## UEFI test firmware files\n\n' >> "$OUTPUT"
ovmf_found=0
for candidate in \
  /usr/share/OVMF/OVMF_CODE.fd \
  /usr/share/ovmf/OVMF_CODE.fd \
  /usr/share/edk2/x64/OVMF_CODE.fd \
  /usr/share/qemu/OVMF_CODE.fd; do
  if [[ -r "$candidate" ]]; then
    printf -- '- OVMF firmware: found (standard system location)\n' >> "$OUTPUT"
    ovmf_found=1
    break
  fi
done
if [[ "$ovmf_found" -eq 0 ]]; then
  printf -- '- OVMF firmware: not found in checked standard locations; availability unknown elsewhere\n' >> "$OUTPUT"
fi

cat >> "$OUTPUT" <<'NOTES'

## Interpretation notes

- Missing tools are recorded only; this script does not suggest installing a package automatically.
- L4Re build instructions use Ham, GNU Make and an x86_64 cross compiler. The exact manifest revision must be pinned before a reproducible build.
- seL4 test builds use the seL4 project tooling and Ninja/CMake; the exact build target and required CPU features must be checked against the selected configuration.
- Microkit x86_64 generic documents CPU flags PAT, XSAVE, FPU, SSE, 1 GiB pages and FSGSBASE. This report only records whether Linux exposed those flags; it does not qualify the kernel on hardware.
- QEMU is for development tests only. No VM-based system architecture is implied.
- Free-space values refer only to the filesystem containing this checkout; they are not a reserved build allocation.
- Review the report before publishing it. It is intended to remain local.
NOTES

chmod 600 "$OUTPUT"
printf 'Development environment report written to: %s\n' "$OUTPUT"
printf 'Review it for privacy before sharing.\n'
