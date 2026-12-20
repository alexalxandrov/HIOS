#!/usr/bin/env bash
# HIOS target hardware inventory collector.
# Read-only system inspection; writes only the requested Markdown report.
# No root is required. Optional tools are used only when already installed.
set -Eeuo pipefail
umask 077

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
OUTPUT="${1:-${REPO_ROOT}/inventory/hardware-report.md}"
mkdir -p -- "$(dirname -- "$OUTPUT")"

have() { command -v "$1" >/dev/null 2>&1; }

section() {
  printf '\n## %s\n\n' "$1" >> "$OUTPUT"
}

run_cmd() {
  local title="$1"; shift
  printf '**%s**\n\n' "$title" >> "$OUTPUT"
  printf '\`\`\`text\n' >> "$OUTPUT"
  if "$@" >> "$OUTPUT" 2>&1; then
    :
  else
    printf '[command returned non-zero status]\n' >> "$OUTPUT"
  fi
  printf '\`\`\`\n' >> "$OUTPUT"
}

{
  printf '# HIOS hardware inventory\n\n'
  printf -- '- Collected (UTC): %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
  printf -- '- Collection method: read-only user-space inspection\n'
  printf -- '- Root required: no\n'
  printf -- '- Hostname, serial numbers, UUIDs, MAC/IP addresses and mounted paths: intentionally omitted\n'
  printf -- '- Review this report before publishing it\n'
} > "$OUTPUT"

section "Operating system and boot"
if [[ -r /etc/os-release ]]; then
  {
    . /etc/os-release
    printf -- '- Distribution: %s\n' "${PRETTY_NAME:-unknown}"
  } >> "$OUTPUT"
fi
printf -- '- Architecture: %s\n' "$(uname -m)" >> "$OUTPUT"
printf -- '- Kernel: %s\n' "$(uname -r)" >> "$OUTPUT"
if [[ -d /sys/firmware/efi ]]; then
  printf -- '- Boot mode: UEFI\n' >> "$OUTPUT"
else
  printf -- '- Boot mode: Legacy BIOS or UEFI sysfs unavailable\n' >> "$OUTPUT"
fi
if have mokutil; then
  run_cmd "Secure Boot state (mokutil)" mokutil --sb-state
else
  printf -- '- Secure Boot state: mokutil not installed; not checked\n' >> "$OUTPUT"
fi

section "CPU"
if have lscpu; then
  run_cmd "CPU details (lscpu)" lscpu
else
  printf 'lscpu is unavailable\n' >> "$OUTPUT"
fi

section "Memory"
if have free; then
  run_cmd "Memory summary" free -h
else
  grep -E '^(MemTotal|MemFree|MemAvailable|SwapTotal|SwapFree):' /proc/meminfo >> "$OUTPUT" || true
fi

section "System, motherboard and firmware (DMI)"
for field in sys_vendor product_name product_version board_vendor board_name board_version bios_vendor bios_version bios_date; do
  path="/sys/devices/virtual/dmi/id/$field"
  if [[ -r "$path" ]]; then
    value="$(tr -d '\000' < "$path" | head -c 240)"
    printf -- '- %s: %s\n' "$field" "${value:-unknown}" >> "$OUTPUT"
  fi
done
printf '\nSerial-number and UUID DMI fields are deliberately not read.\n' >> "$OUTPUT"

section "PCI devices and drivers"
if have lspci; then
  run_cmd "PCI inventory (numeric IDs and bound kernel drivers)" lspci -nnk
else
  printf 'lspci is unavailable; install pciutils only if you choose to do so.\n' >> "$OUTPUT"
fi

section "USB devices"
if have lsusb; then
  run_cmd "USB inventory (device IDs and descriptions; no verbose serial output)" lsusb
else
  printf 'lsusb is unavailable; install usbutils only if you choose to do so.\n' >> "$OUTPUT"
fi

section "Storage devices"
if have lsblk; then
  printf '**Block devices (serials and mount paths omitted)**\n\n' >> "$OUTPUT"
  printf '\`\`\`text\n' >> "$OUTPUT"
  lsblk -e 7 -o NAME,PATH,TYPE,SIZE,MODEL,TRAN,ROTA,RM,FSTYPE >> "$OUTPUT" 2>&1 || true
  printf '\`\`\`\n' >> "$OUTPUT"
else
  printf 'lsblk is unavailable\n' >> "$OUTPUT"
fi

section "TPM"
if [[ -d /sys/class/tpm ]]; then
  printf -- '- TPM sysfs devices: %s\n' "$(find /sys/class/tpm -mindepth 1 -maxdepth 1 -type l -printf '%f ' 2>/dev/null || true)" >> "$OUTPUT"
  for tpm in /sys/class/tpm/tpm*; do
    [[ -e "$tpm" ]] || continue
    for field in tpm_version_major; do
      if [[ -r "$tpm/$field" ]]; then
        printf -- '- %s %s: %s\n' "$(basename "$tpm")" "$field" "$(cat "$tpm/$field")" >> "$OUTPUT"
      fi
    done
  done
else
  printf -- '- TPM sysfs interface not present\n' >> "$OUTPUT"
fi

section "IOMMU"
if [[ -d /sys/kernel/iommu_groups ]]; then
  group_count="$(find /sys/kernel/iommu_groups -mindepth 1 -maxdepth 1 -type d 2>/dev/null | wc -l | tr -d ' ')"
  printf -- '- IOMMU group directory: present\n' >> "$OUTPUT"
  printf -- '- IOMMU group count: %s\n' "$group_count" >> "$OUTPUT"
else
  printf -- '- IOMMU groups: not exposed by the running kernel (this does not prove hardware lacks IOMMU)\n' >> "$OUTPUT"
fi
if [[ -r /proc/cmdline ]]; then
  iommu_args="$(tr ' ' '\n' < /proc/cmdline | grep -E '^(intel_iommu|amd_iommu|iommu)(=.*)?$' || true)"
  printf -- '- Relevant kernel command-line flags: %s\n' "${iommu_args:-none detected}" >> "$OUTPUT"
fi

section "Graphics"
if have glxinfo; then
  renderer="$(glxinfo -B 2>/dev/null | grep -E '^(    )?(OpenGL vendor string|OpenGL renderer string|OpenGL core profile version string):' || true)"
  if [[ -n "$renderer" ]]; then
    printf '\`\`\`text\n%s\n\`\`\`\n' "$renderer" >> "$OUTPUT"
  else
    printf 'glxinfo exists but did not return renderer details (possibly no active graphical session).\n' >> "$OUTPUT"
  fi
else
  printf 'glxinfo is unavailable; GPU PCI identity is listed in the PCI section.\n' >> "$OUTPUT"
fi

section "Collection notes"
cat >> "$OUTPUT" <<'NOTES'
- This report describes what the currently running Kali kernel exposes; it is not a complete firmware audit.
- A missing device or feature in this report does not prove the hardware lacks it.
- No package installation, firmware modification, mount operation, or system configuration change was performed by this script.
- Review the report before committing it to a public repository.
NOTES

chmod 600 "$OUTPUT"
printf 'Hardware report written to: %s\n' "$OUTPUT"
printf 'Review it for privacy before committing or sharing.\n'
