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
    common_vspace = root / "src/arch/x86/kernel/vspace.c"
    x64_vspace = root / "src/arch/x86/64/kernel/vspace.c"

    require(structures, "field       capFExecute         1", "X64 frame cap stores execute authority")
    require(rights, "MASK(seL4_CapRightsBits + 1)", "kernel preserves X64 execute bit in rights word")
    require(libsel4, "seL4_X86_CapRights_setExecute", "libsel4 exposes explicit X64 execute-right setter")
    require(libsel4, "seL4_X86_CapRights_getExecute", "libsel4 exposes explicit X64 execute-right getter")
    require(arch_caps, "cap_frame_cap_set_capFExecute", "CNode Copy/Mint attenuation handles execute authority")
    require(x64_caps, "!deviceMemory       /* capFExecute", "device frame caps default to no execute authority")
    require(common_vspace, "cap_frame_cap_get_capFExecute(cap)", "Page Map intersects requested execute with cap authority")
    require(common_vspace, "Execute requested for device frame", "Page Map rejects Execute requests for device frames")
    require(common_vspace, "Writable and executable mapping rejected", "Page Map rejects writable+executable requests")
    require(common_vspace, "createSafeMappingEntries_PTE(paddr, vaddr, vmRights, executable,", "effective execute permission reaches PTE construction")
    require(x64_vspace, "!executable,                                    /* xd", "4 KiB PTE XD follows effective execute permission")
    require(x64_vspace, "1,                                              /* xd", "large-page PTEs default to execute-disabled")
    require(x64_vspace, "1,          /* xd", "huge-page PTEs default to execute-disabled")
    require(x64_vspace, "cap_frame_cap_get_capFExecute(frame_cap)", "boot mapping honors frame-cap execute authority")

    print("LIMIT: static source audit only; it does not prove runtime PTE state, capability non-escalation, or execute-fault behavior.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
