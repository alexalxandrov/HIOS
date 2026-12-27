#!/usr/bin/env bash
# Read-only Target 001 Synaptics I2C-HID topology inventory.
# SPDX-License-Identifier: MIT
#
# This script reads sysfs and PCI identification only. It does not scan I2C
# addresses, invoke I2C transfers, write device registers, reset controllers,
# change firmware settings, or enable PCI bus mastering.

set -Eeuo pipefail

ACPI_NODE="/sys/bus/acpi/devices/SYNA30A0:00"
PCI_FUNCTIONS=("0000:00:15.0" "0000:00:15.1")

section() {
    printf '\n=== %s ===\n' "$1"
}

read_attribute() {
    local path="$1"
    if [[ -r "$path" ]]; then
        printf '%s: ' "$(basename "$path")"
        tr '\n' ' ' < "$path"
        printf '\n'
    else
        printf '%s: <not exposed>\n' "$(basename "$path")"
    fi
}

section "Target identity"
printf 'Kernel: '
uname -r
printf 'Architecture: '
uname -m

section "Synaptics ACPI device"
if [[ -d "$ACPI_NODE" ]]; then
    for attribute in hid modalias path uid adr sta status; do
        read_attribute "$ACPI_NODE/$attribute"
    done
    for link in physical_node subsystem firmware_node; do
        path="$ACPI_NODE/$link"
        if [[ -e "$path" || -L "$path" ]]; then
            printf '%s -> %s\n' "$link" "$(readlink -f "$path" 2>/dev/null || echo '<unresolved>')"
        fi
    done
else
    echo "ACPI sysfs node $ACPI_NODE is not present."
fi

section "Intel Serial IO I2C PCI functions"
for function in "${PCI_FUNCTIONS[@]}"; do
    printf '\n--- %s ---\n' "$function"
    device="/sys/bus/pci/devices/$function"
    if [[ ! -d "$device" ]]; then
        echo "PCI function not present."
        continue
    fi

    if command -v lspci >/dev/null 2>&1; then
        lspci -nnk -s "${function#0000:}" || true
        lspci -vv -s "${function#0000:}" || true
    else
        echo "lspci is unavailable; showing sysfs identity only."
    fi

    for attribute in vendor device class enable; do
        read_attribute "$device/$attribute"
    done

    if [[ -r "$device/resource" ]]; then
        echo "resource BAR table:"
        cat "$device/resource"
    fi

    if [[ -L "$device/driver" ]]; then
        printf 'driver -> %s\n' "$(readlink -f "$device/driver")"
    else
        echo "driver: <unbound>"
    fi

    echo "I2C adapter children:"
    found=0
    for adapter in /sys/bus/i2c/devices/i2c-*; do
        [[ -e "$adapter" ]] || continue
        parent="$(readlink -f "$adapter/device" 2>/dev/null || true)"
        if [[ "$parent" == "$device"* ]]; then
            printf '%s -> %s\n' "$(basename "$adapter")" "$parent"
            found=1
        fi
    done
    [[ "$found" -eq 1 ]] || echo "<no directly linked adapter found>"
done

section "Enumerated I2C adapters (no bus scan)"
found=0
for adapter in /sys/bus/i2c/devices/i2c-*; do
    [[ -e "$adapter" ]] || continue
    found=1
    printf '%s -> %s\n'         "$(basename "$adapter")"         "$(readlink -f "$adapter/device" 2>/dev/null || echo '<unresolved>')"
done
[[ "$found" -eq 1 ]] || echo "<no I2C adapters exposed in sysfs>"

section "Enumerated I2C client devices (no probing)"
for client in /sys/bus/i2c/devices/[0-9]*-*; do
    [[ -e "$client" ]] || continue
    printf '%s -> %s\n'         "$(basename "$client")"         "$(readlink -f "$client" 2>/dev/null || echo '<unresolved>')"
done

section "ACPI table tooling"
if command -v acpidump >/dev/null 2>&1; then
    echo "acpidump is available. Do not run arbitrary AML methods."
    echo "A separate, read-only table dump may be captured if requested:"
    echo "  acpidump -o target001-acpi.dat"
else
    echo "acpidump is not installed; no package installation is attempted."
fi

section "Safety boundary"
cat <<'EOF'
This output does not identify an I2C address by probing. It reports only
devices already enumerated by the running Linux kernel and read-only sysfs
resources. Do not run i2cdetect, i2cset, i2cget, controller reset tools, or
generic ACPI method calls as an initial discovery method.
EOF
