#!/usr/bin/env python3
"""Fail-closed static audit of the HIOS X86-64 W^X patch after application.

This is a source-shape and build-precondition check, not runtime proof. The
separate QEMU build workflow compiles the modified kernel and root task.
"""
from __future__ import annotations

import argparse
from pathlib import Path


def require(path: Path, needle: str, label: str) -> None:
    text = path.read_text(encoding="utf-8")
    if needle not in text:
        raise SystemExit(f"FAIL: {label}: expected source invariant missing in {path}")
    print(f"PASS: {label}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("kernel", type=Path)
    root = parser.parse_args().kernel.resolve()
    if not (root / ".git").exists() and not (root / ".git").is_file():
        raise SystemExit(f"FAIL: not a Git kernel checkout: {root}")

    structures = root / "include/arch/x86/arch/64/mode/object/structures.bf"
    rights = root / "include/api/types.h"
    libsel4 = root / "libsel4/include/sel4/shared_types.h"
    arch_caps = root / "src/arch/x86/object/objecttype.c"
    x64_caps = root / "src/arch/x86/64/object/objecttype.c"
    api = root / "libsel4/arch_include/x86/interfaces/object-api-arch.xml"
    common_vspace = root / "src/arch/x86/kernel/vspace.c"
    x64_vspace = root / "src/arch/x86/64/kernel/vspace.c"
    elf = root / "src/arch/x86/kernel/elf.c"
    boot = root / "src/kernel/boot.c"
    boot_sys = root / "src/arch/x86/kernel/boot_sys.c"

    require(structures, "field       capFExecute         1", "X64 frame cap stores execute authority")
    require(rights, "MASK(seL4_CapRightsBits + 1)", "kernel preserves X64 execute bit in rights word")
    require(libsel4, "seL4_X86_CapRights_setExecute", "libsel4 exposes explicit X64 execute-right setter")
    require(libsel4, "seL4_X86_CapRights_getExecute", "libsel4 exposes explicit X64 execute-right getter")
    require(arch_caps, "cap_frame_cap_set_capFExecute", "CNode Copy/Mint attenuation handles execute authority")
    require(arch_caps, "writable executable source capability rejected", "CNode derivation rejects any writable+executable source cap")
    require(x64_caps, "0                   /* capFExecute", "new RAM and device frame caps default to NX")
    require(common_vspace, "cap_frame_cap_get_capFExecute(cap)", "Page Map intersects requested execute with cap authority")
    require(common_vspace, "Execute requested for device frame", "Page Map rejects Execute requests for device frames")
    require(common_vspace, "HIOS_GOP_PTE_AUDIT", "debug build reads back the installed device-frame PTE")
    require(common_vspace, "pte_ptr_get_xd(ptSlot)", "device-frame PTE audit reads the effective XD bit")
    require(common_vspace, "pte_ptr_get_pat(ptSlot)", "device-frame PTE audit reads the PAT selector")
    require(common_vspace, "pat_index != 3", "device-frame PTE audit fails closed unless PAT index selects UC")
    require(common_vspace, "x86_rdmsr_low(IA32_PAT_MSR)", "device-frame PTE audit reads the live PAT MSR")
    require(common_vspace, "pat_pa3 != IA32_PAT_MT_UNCACHEABLE", "device-frame PTE audit verifies PAT entry 3 remains UC")
    require(common_vspace, "pte_paddr != cap_paddr", "device-frame PTE audit verifies exact frame identity")
    require(common_vspace, "Writable and executable mapping rejected", "Page Map rejects raw writable+executable requests")
    require(common_vspace, "(w_rightsMask & 1)", "W+X request rejected even when Execute authority is attenuated")
    require(common_vspace, "case X86PageMakeExecutable", "kernel exposes the one-way frame sealing operation")
    require(common_vspace, "#ifdef CONFIG_ARCH_X86_64", "frame seal syscall is X64-only")
    require(api, '<condition><config var="CONFIG_ARCH_X86_64"/></condition>', "frame seal API is X64-only")
    require(common_vspace, "isFinalCapability(cte)", "frame sealing requires the final MDB capability")
    require(common_vspace, "cap_frame_cap_get_capFMappedASID(cap) != asidInvalid", "frame sealing rejects mapped frames")
    require(common_vspace, "cap_frame_cap_get_capFIsDevice(cap)", "frame sealing rejects device frames")
    require(common_vspace, "cap_frame_cap_get_capFVMRights(cap) != VMReadWrite", "frame sealing only accepts writable authority")
    require(common_vspace, "cap_frame_cap_get_capFExecute(cap)", "frame sealing only accepts NX frames")
    require(common_vspace, "cap_frame_cap_set_capFVMRights(cap, wordFromVMRights(VMReadOnly))", "frame sealing permanently drops write authority")
    require(common_vspace, "cap_frame_cap_set_capFExecute(cap, 1)", "frame sealing grants Execute only after dropping write authority")
    require(api, "X86PageMakeExecutable", "libsel4 generates the X64 MakeExecutable invocation")
    require(api, "final capability to the frame object", "public API documents MDB finality requirement")
    require(x64_vspace, "!executable,                                    /* xd", "4 KiB PTE XD follows effective execute permission")
    require(x64_vspace, "1,                                              /* xd", "large-page PTEs default to execute-disabled")
    require(x64_vspace, "1,          /* xd", "huge-page PTEs default to execute-disabled")
    require(x64_vspace, "cap_frame_cap_get_capFExecute(frame_cap)", "boot mapping honors frame-cap execute authority")
    require(x64_vspace, "executable                     /* capFExecute", "trusted root image boot frames retain explicit execute classification")
    require(x64_vspace, "WritableFromVMRights(cap_frame_cap_get_capFVMRights(frame_cap))", "boot PTE writable bit follows boot frame rights")
    require(elf, "elf_getPagePermissions", "initial ELF permissions are queried per 4 KiB frame")
    require(elf, "ELF_PF_W", "ELF PF_W permission is considered")
    require(elf, "ELF_PF_X", "ELF PF_X permission is considered")
    require(elf, "((flags & ELF_PF_W) && (flags & ELF_PF_X))", "ELF pages combining writable and executable segments are rejected")
    require(elf, "segment_start = ROUND_DOWN", "ELF segment permissions are expanded to full page boundaries")
    require(elf, "HIOS_ELF_QUERY", "ELF metadata snapshot and PT_LOAD entries expose bounded boot diagnostics")
    require(boot, "writable ? VMReadWrite : VMReadOnly", "initial task frame caps retain ELF-derived write permissions")
    require(boot, "HIOS_BOOT_ELF_PERMISSIONS", "boot reports initial image permission classes and root_rwx=0")
    require(boot, "elf_file != NULL", "the initial user image is not mapped using blanket executable rights")
    require(boot, "HIOS_ELF_FIRST_PAGE", "first initial-image page classification is observable in QEMU evidence")
    require(boot, "pptr_to_paddr((void *)(f - pv_offset))", "ELF permission classification uses the user virtual address, not the kernel-window alias")
    require(boot_sys, "HIOS_MAX_BOOT_ELF_PHDRS 128u", "ELF metadata snapshot has a strict program-header bound")
    require(boot_sys, "hios_boot_elf_snapshot.header.e_phoff = sizeof(Elf_Header_t)", "ELF program headers are copied into stable BOOT_BSS storage")
    require(boot_sys, "boot_state.ui_info.elf_file = &hios_boot_elf_snapshot.header", "per-page permission checks use the preserved ELF snapshot, not overwritten GRUB memory")

    print("LIMIT: static source audit only; it does not prove runtime PTE state, capability non-escalation, or execute-fault behavior.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
