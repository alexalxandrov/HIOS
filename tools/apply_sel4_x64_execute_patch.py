#!/usr/bin/env python3
"""Apply the HIOS X64 Execute-capability patch to the pinned seL4 checkout.

Every source edit is guarded by an exact-match count. The script is intentionally
fail-closed: it validates all expected upstream snippets before writing any file.
"""
from __future__ import annotations

import sys
from pathlib import Path


def replace_exact(content: str, old: str, new: str, *, count: int = 1, label: str) -> str:
    actual = content.count(old)
    if actual != count:
        raise RuntimeError(f"{label}: expected {count} exact match(es), found {actual}")
    return content.replace(old, new)


def resolve_patch_target(root: Path, relative: str) -> Path:
    """Resolve a regular source file strictly inside root; reject path/symlink escapes."""
    root = root.resolve(strict=True)
    if not root.is_dir():
        raise RuntimeError(f"patch root is not a directory: {root}")

    relative_path = Path(relative)
    if relative_path.is_absolute() or not relative_path.parts or any(
        part in (".", "..") for part in relative_path.parts
    ):
        raise RuntimeError(f"patch target must be a safe relative path: {relative!r}")

    candidate = root
    for part in relative_path.parts:
        candidate = candidate / part
        if candidate.is_symlink():
            raise RuntimeError(f"patch target contains a symlink: {relative!r}")

    try:
        resolved = candidate.resolve(strict=True)
        resolved.relative_to(root)
    except (OSError, RuntimeError, ValueError) as exc:
        raise RuntimeError(f"patch target escapes or is missing under root: {relative!r}") from exc
    if not resolved.is_file():
        raise RuntimeError(f"patch target is not a regular file: {relative!r}")
    return resolved


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: apply_sel4_x64_execute_patch.py KERNEL_SOURCE_DIR")
    try:
        root = Path(sys.argv[1]).resolve(strict=True)
    except (OSError, RuntimeError) as exc:
        raise SystemExit(f"invalid seL4 kernel source root: {exc}") from exc
    if not root.is_dir() or not (root / "src/arch/x86/64/kernel/vspace.c").is_file():
        raise SystemExit(f"not a pinned seL4 kernel source tree: {root}")

    files: dict[str, str] = {}

    def edit(relative: str, old: str, new: str, *, count: int = 1, label: str) -> None:
        content = files.get(relative)
        if content is None:
            content = resolve_patch_target(root, relative).read_text(encoding="utf-8")
        files[relative] = replace_exact(content, old, new, count=count, label=label)

    edit(
        "include/arch/x86/arch/64/mode/object/structures.bf",
        "    field       capFVMRights        2\n"
        "    field       capFIsDevice        1\n"
        "    padding                         4",
        "    field       capFVMRights        2\n"
        "    field       capFIsDevice        1\n"
        "    field       capFExecute         1\n"
        "    padding                         3",
        label="X64 frame-cap Execute bit",
    )

    edit(
        "include/api/types.h",
        "static inline word_t CONST wordFromRights(seL4_CapRights_t seL4_CapRights)\n"
        "{\n"
        "    return seL4_CapRights.words[0] & MASK(seL4_CapRightsBits);\n"
        "}",
        "static inline word_t CONST wordFromRights(seL4_CapRights_t seL4_CapRights)\n"
        "{\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    return seL4_CapRights.words[0] & MASK(seL4_CapRightsBits + 1);\n"
        "#else\n"
        "    return seL4_CapRights.words[0] & MASK(seL4_CapRightsBits);\n"
        "#endif\n"
        "}",
        label="X64 rights-word Execute preservation",
    )

    edit(
        "libsel4/include/sel4/shared_types.h",
        "#define seL4_NoRights      seL4_CapRights_new(0, 0, 0, 0)\n",
        "#define seL4_NoRights      seL4_CapRights_new(0, 0, 0, 0)\n"
        "\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "static inline seL4_CapRights_t seL4_X86_CapRights_setExecute(seL4_CapRights_t rights, seL4_Word allowExecute)\n"
        "{\n"
        "    const seL4_Word executeBit = ((seL4_Word)1) << seL4_CapRightsBits;\n"
        "    rights.words[0] = (rights.words[0] & ~executeBit) | ((allowExecute != 0) ? executeBit : 0);\n"
        "    return rights;\n"
        "}\n"
        "\n"
        "static inline seL4_Word seL4_X86_CapRights_getExecute(seL4_CapRights_t rights)\n"
        "{\n"
        "    return (rights.words[0] >> seL4_CapRightsBits) & 1;\n"
        "}\n"
        "#endif\n",
        label="X64 libsel4 Execute-right helpers",
    )

    edit(
        "src/arch/x86/object/objecttype.c",
        "cap_t CONST Arch_maskCapRights(seL4_CapRights_t cap_rights_mask, cap_t cap)\n"
        "{\n"
        "    if (cap_get_capType(cap) == cap_frame_cap) {\n"
        "        vm_rights_t vm_rights;\n"
        "\n"
        "        vm_rights = vmRightsFromWord(cap_frame_cap_get_capFVMRights(cap));\n"
        "        vm_rights = maskVMRights(vm_rights, cap_rights_mask);\n"
        "        return cap_frame_cap_set_capFVMRights(cap, wordFromVMRights(vm_rights));\n"
        "    } else {\n"
        "        return cap;\n"
        "    }\n"
        "}",
        "cap_t CONST Arch_maskCapRights(seL4_CapRights_t cap_rights_mask, cap_t cap)\n"
        "{\n"
        "    if (cap_get_capType(cap) == cap_frame_cap) {\n"
        "        vm_rights_t vm_rights;\n"
        "\n"
        "        vm_rights = vmRightsFromWord(cap_frame_cap_get_capFVMRights(cap));\n"
        "        vm_rights = maskVMRights(vm_rights, cap_rights_mask);\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "        cap = cap_frame_cap_set_capFExecute(cap, cap_frame_cap_get_capFExecute(cap) &&\n"
        "                                           ((cap_rights_mask.words[0] >> seL4_CapRightsBits) & 1));\n"
        "#endif\n"
        "        return cap_frame_cap_set_capFVMRights(cap, wordFromVMRights(vm_rights));\n"
        "    } else {\n"
        "        return cap;\n"
        "    }\n"
        "}",
        label="X64 CNode frame-cap Execute attenuation",
    )

    edit(
        "src/arch/x86/64/object/objecttype.c",
        "                   VMReadWrite,        /* capFVMRights             */\n"
        "                   deviceMemory        /* capFIsDevice             */",
        "                   VMReadWrite,        /* capFVMRights             */\n"
        "                   deviceMemory,       /* capFIsDevice             */\n"
        "                   0                   /* capFExecute              */",
        count=3,
        label="X64 retyped frame Execute authority initialization",
    )

    edit(
        "src/arch/x86/object/objecttype.c",
        "    switch (cap_get_capType(cap)) {\n"
        "    case cap_page_table_cap:",
        "    switch (cap_get_capType(cap)) {\n"
        "    case cap_frame_cap:\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "        if (cap_frame_cap_get_capFExecute(slot->cap) &&\n"
        "            cap_frame_cap_get_capFVMRights(slot->cap) == VMReadWrite) {\n"
        "            userError(\"X86FrameDerive: writable executable source capability rejected.\");\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            ret.cap = cap_null_cap_new();\n"
        "            ret.status = EXCEPTION_SYSCALL_ERROR;\n"
        "            return ret;\n"
        "        }\n"
        "#endif\n"
        "        ret.cap = cap;\n"
        "        ret.status = EXCEPTION_NONE;\n"
        "        return ret;\n"
        "    case cap_page_table_cap:",
        label="X64 CNode derivation rejects writable+executable source caps",
    )

    edit(
        "include/arch/x86/arch/kernel/elf.h",
        "#define EM_X86_64  62 /* AMD x86-64 */",
        "#define EM_X86_64  62 /* AMD x86-64 */\n"
        "#define ELF_PF_X   1u\n"
        "#define ELF_PF_W   2u\n"
        "#define ELF_PF_R   4u",
        label="ELF PT_LOAD permission flags",
    )

    edit(
        "include/arch/x86/arch/kernel/elf.h",
        "void elf_load(Elf_Header_t *elfFile, seL4_Word offset);",
        "void elf_load(Elf_Header_t *elfFile, seL4_Word offset);\n"
        "bool_t elf_getPagePermissions(Elf_Header_t *elfFile, vptr_t page_vaddr,\n"
        "                              bool_t *covered, bool_t *writable,\n"
        "                              bool_t *executable);",
        label="ELF per-page permission query API",
    )

    edit(
        "src/arch/x86/kernel/elf.c",
        "            phdr[i].p_memsz > ~0UL - phdr[i].p_vaddr) {",
        "            phdr[i].p_memsz > ~0UL - phdr[i].p_vaddr ||\n"
        "            (phdr[i].p_memsz > 0 &&\n"
        "             phdr[i].p_vaddr + phdr[i].p_memsz >\n"
        "                 ~0UL - (BIT(PAGE_BITS) - 1))) {",
        label="ELF segment page-rounding overflow rejection",
    )

    edit(
        "src/arch/x86/kernel/elf.c",
        "BOOT_CODE void elf_load(Elf_Header_t *elfFile, seL4_Word offset)",
        "BOOT_CODE bool_t elf_getPagePermissions(Elf_Header_t *elfFile, vptr_t page_vaddr,\n"
        "                                       bool_t *covered, bool_t *writable,\n"
        "                                       bool_t *executable)\n"
        "{\n"
        "    Elf_Phdr_t *phdr;\n"
        "    vptr_t page_end;\n"
        "    vptr_t segment_start;\n"
        "    vptr_t segment_end;\n"
        "    uint32_t flags = 0;\n"
        "    uint32_t i;\n"
        "    bool_t found = false;\n"
        "\n"
        "    if (elfFile == NULL || covered == NULL || writable == NULL ||\n"
        "        executable == NULL || !IS_ALIGNED(page_vaddr, PAGE_BITS) ||\n"
        "        page_vaddr > ~0UL - BIT(PAGE_BITS)) {\n"
        "        return false;\n"
        "    }\n"
        "    page_end = page_vaddr + BIT(PAGE_BITS);\n"
        "    phdr = (Elf_Phdr_t *)((paddr_t)elfFile + elfFile->e_phoff);\n"
        "    if (page_vaddr == 0x400000 && elfFile->e_phnum >= 3) {\n"
        "        printf(\"HIOS_ELF_QUERY page=0x%lx phnum=%u phoff=0x%lx p0=%u/%lx/%lx/%x p1=%u/%lx/%lx/%x p2=%u/%lx/%lx/%x\\n\",\n"
        "               (word_t)page_vaddr, (unsigned)elfFile->e_phnum,\n"
        "               (word_t)elfFile->e_phoff, phdr[0].p_type,\n"
        "               (word_t)phdr[0].p_vaddr, (word_t)phdr[0].p_memsz, phdr[0].p_flags,\n"
        "               phdr[1].p_type, (word_t)phdr[1].p_vaddr,\n"
        "               (word_t)phdr[1].p_memsz, phdr[1].p_flags,\n"
        "               phdr[2].p_type, (word_t)phdr[2].p_vaddr,\n"
        "               (word_t)phdr[2].p_memsz, phdr[2].p_flags);\n"
        "    }\n"
        "    for (i = 0; i < elfFile->e_phnum; i++) {\n"
        "        if (phdr[i].p_type != PT_LOAD || phdr[i].p_memsz == 0) {\n"
        "            continue;\n"
        "        }\n"
        "        segment_start = ROUND_DOWN(phdr[i].p_vaddr, PAGE_BITS);\n"
        "        segment_end = phdr[i].p_vaddr + phdr[i].p_memsz;\n"
        "        if (segment_end > ~0UL - (BIT(PAGE_BITS) - 1)) {\n"
        "            return false;\n"
        "        }\n"
        "        segment_end = ROUND_UP(segment_end, PAGE_BITS);\n"
        "        if (page_vaddr < segment_end && segment_start < page_end) {\n"
        "            flags |= phdr[i].p_flags & (ELF_PF_R | ELF_PF_W | ELF_PF_X);\n"
        "            found = true;\n"
        "        }\n"
        "    }\n"
        "\n"
        "    *covered = found;\n"
        "    *writable = false;\n"
        "    *executable = false;\n"
        "    if (!found) {\n"
        "        return true;\n"
        "    }\n"
        "    if (!(flags & ELF_PF_R) ||\n"
        "        ((flags & ELF_PF_W) && (flags & ELF_PF_X))) {\n"
        "        return false;\n"
        "    }\n"
        "    *writable = (flags & ELF_PF_W) != 0;\n"
        "    *executable = (flags & ELF_PF_X) != 0;\n"
        "    return true;\n"
        "}\n"
        "\n"
        "BOOT_CODE void elf_load(Elf_Header_t *elfFile, seL4_Word offset)",
        label="derive safe page rights from intersecting PT_LOAD segments",
    )

    edit(
        "include/arch/x86/arch/kernel/vspace.h",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights);",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights, bool_t executable);",
        label="X86 PTE builder declaration",
    )

    edit(
        "src/arch/x86/32/kernel/vspace.c",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights, bool_t executable UNUSED)",
        label="IA32 PTE builder compatibility",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "*(pt + GET_PT_INDEX(vptr)) = pte_new(\n"
        "                                     0,                      /* xd                   */",
        "*(pt + GET_PT_INDEX(vptr)) = pte_new(\n"
        "                                     !cap_frame_cap_get_capFExecute(frame_cap), /* xd                   */",
        label="boot frame mapping XD from frame cap",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "static BOOT_CODE cap_t create_it_frame_cap(pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large, seL4_Word map_type)",
        "static BOOT_CODE cap_t create_it_frame_cap(pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large, seL4_Word map_type, bool_t executable)",
        label="boot frame-cap constructor signature",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "            wordFromVMRights(VMReadWrite), /* capFVMRights       */\n"
        "            0                              /* capFIsDevice       */",
        "            wordFromVMRights(VMReadWrite), /* capFVMRights       */\n"
        "            0,                             /* capFIsDevice       */\n"
        "            executable                     /* capFExecute        */",
        label="boot frame-cap Execute initialization",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "return create_it_frame_cap(pptr, 0, asidInvalid, use_large, X86_MappingNone);",
        "return create_it_frame_cap(pptr, 0, asidInvalid, use_large, X86_MappingNone, false);",
        label="unmapped boot frame defaults NX",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "BOOT_CODE cap_t create_mapped_it_frame_cap(cap_t vspace_cap, pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large,\n"
        "                                           bool_t executable UNUSED)\n"
        "{\n"
        "    cap_t cap = create_it_frame_cap(pptr, vptr, asid, use_large, X86_MappingVSpace);",
        "BOOT_CODE cap_t create_mapped_it_frame_cap(cap_t vspace_cap, pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large,\n"
        "                                           bool_t executable)\n"
        "{\n"
        "    cap_t cap = create_it_frame_cap(pptr, vptr, asid, use_large, X86_MappingVSpace, executable);",
        label="boot mapped frame executable argument",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "    *(pt + GET_PT_INDEX(vptr)) = pte_new(\n"
        "                                     !cap_frame_cap_get_capFExecute(frame_cap), /* xd                   */\n"
        "                                     pptr_to_paddr(pptr),    /* page_base_address    */\n"
        "                                     0,                      /* global               */\n"
        "                                     0,                      /* pat                  */\n"
        "                                     0,                      /* dirty                */\n"
        "                                     0,                      /* accessed             */\n"
        "                                     0,                      /* cache_disabled       */\n"
        "                                     0,                      /* write_through        */\n"
        "                                     1,                      /* super_user           */\n"
        "                                     1,                      /* read_write           */\n"
        "                                     1                       /* present              */",
        "    *(pt + GET_PT_INDEX(vptr)) = pte_new(\n"
        "                                     !cap_frame_cap_get_capFExecute(frame_cap), /* xd                   */\n"
        "                                     pptr_to_paddr(pptr),    /* page_base_address    */\n"
        "                                     0,                      /* global               */\n"
        "                                     0,                      /* pat                  */\n"
        "                                     0,                      /* dirty                */\n"
        "                                     0,                      /* accessed             */\n"
        "                                     0,                      /* cache_disabled       */\n"
        "                                     0,                      /* write_through        */\n"
        "                                     1,                      /* super_user           */\n"
        "                                     WritableFromVMRights(cap_frame_cap_get_capFVMRights(frame_cap)), /* read_write */\n"
        "                                     1                       /* present              */",
        label="boot PTE writable permission follows boot frame capability",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "pde_t CONST makeUserPDELargePage(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)\n"
        "{\n"
        "    return pde_pde_large_new(\n"
        "               0,                                              /* xd                   */",
        "pde_t CONST makeUserPDELargePage(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)\n"
        "{\n"
        "    return pde_pde_large_new(\n"
        "               1,                                              /* xd                   */",
        label="2 MiB user mapping defaults NX",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "static pdpte_t CONST makeUserPDPTEHugePage(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)\n"
        "{\n"
        "    return pdpte_pdpte_1g_new(\n"
        "               0,          /* xd               */",
        "static pdpte_t CONST makeUserPDPTEHugePage(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)\n"
        "{\n"
        "    return pdpte_pdpte_1g_new(\n"
        "               1,          /* xd               */",
        label="1 GiB user mapping defaults NX",
    )
    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights)\n"
        "{\n"
        "    return pte_new(\n"
        "               0,                                              /* xd                   */",
        "pte_t CONST makeUserPTE(paddr_t paddr, vm_attributes_t vm_attr, vm_rights_t vm_rights, bool_t executable)\n"
        "{\n"
        "    return pte_new(\n"
        "               !executable,                                    /* xd                   */",
        label="4 KiB user PTE Execute permission",
    )

    edit(
        "src/arch/x86/kernel/vspace.c",
        "static create_mapping_pte_return_t createSafeMappingEntries_PTE(paddr_t base, word_t vaddr, vm_rights_t vmRights,\n"
        "                                                                vm_attributes_t attr,",
        "static create_mapping_pte_return_t createSafeMappingEntries_PTE(paddr_t base, word_t vaddr, vm_rights_t vmRights, bool_t executable,\n"
        "                                                                vm_attributes_t attr,",
        label="common X86 safe PTE mapping signature",
    )
    edit(
        "src/arch/x86/kernel/vspace.c",
        "    ret.pte = makeUserPTE(base, attr, vmRights);",
        "    ret.pte = makeUserPTE(base, attr, vmRights, executable);",
        label="common X86 PTE Execute propagation",
    )
    edit(
        "src/arch/x86/kernel/vspace.c",
        "        vm_rights_t     vmRights;\n"
        "        vm_attributes_t vmAttr;",
        "        vm_rights_t     vmRights;\n"
        "        bool_t          executable;\n"
        "        vm_attributes_t vmAttr;",
        label="Page Map effective Execute local",
    )
    edit(
        "src/arch/x86/kernel/vspace.c",
        "        vmRights = maskVMRights(capVMRights, rightsFromWord(w_rightsMask));\n",
        "        vmRights = maskVMRights(capVMRights, rightsFromWord(w_rightsMask));\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "        if (((w_rightsMask >> seL4_CapRightsBits) & 1) &&\n"
        "            cap_frame_cap_get_capFIsDevice(cap)) {\n"
        "            userError(\"X86FrameMap: Execute requested for device frame.\");\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        executable = cap_frame_cap_get_capFExecute(cap) &&\n"
        "                     ((w_rightsMask >> seL4_CapRightsBits) & 1);\n"
        "#else\n"
        "        executable = false;\n"
        "#endif\n"
        "        if ((((w_rightsMask >> seL4_CapRightsBits) & 1) &&\n"
        "             (w_rightsMask & 1)) ||\n"
        "            (executable && vmRights == VMReadWrite)) {\n"
        "            userError(\"X86FrameMap: Writable and executable mapping rejected.\");\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        if (executable && frameSize != X86_SmallPage) {\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n",
        label="Page Map Execute intersection and W^X rejection",
    )
    edit(
        "src/arch/x86/kernel/vspace.c",
        "#include <mode/kernel/vspace.h>\n",
        "#include <mode/kernel/vspace.h>\n"
        "#include <arch/machine.h>\n"
        "#include <object/cnode.h>\n",
        label="frame sealing uses final MDB capability check",
    )

    edit(
        "src/arch/x86/kernel/vspace.c",
        "    case X86PageUnmap: { /* Unmap */\n"
        "        setThreadState(NODE_STATE(ksCurThread), ThreadState_Restart);\n"
        "        return performX86FrameInvocationUnmap(cap, cte);\n"
        "    }",
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    case X86PageMakeExecutable: {\n"
        "        if (cap_frame_cap_get_capFIsDevice(cap) ||\n"
        "            cap_frame_cap_get_capFSize(cap) != X86_SmallPage ||\n"
        "            cap_frame_cap_get_capFVMRights(cap) != VMReadWrite ||\n"
        "            cap_frame_cap_get_capFExecute(cap)) {\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        if (cap_frame_cap_get_capFMappedASID(cap) != asidInvalid ||\n"
        "            cap_frame_cap_get_capFMapType(cap) != X86_MappingNone) {\n"
        "            current_syscall_error.type = seL4_InvalidCapability;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        if (!isFinalCapability(cte)) {\n"
        "            current_syscall_error.type = seL4_RevokeFirst;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        cap = cap_frame_cap_set_capFVMRights(cap, wordFromVMRights(VMReadOnly));\n"
        "        cap = cap_frame_cap_set_capFExecute(cap, 1);\n"
        "        cte->cap = cap;\n"
        "        setThreadState(NODE_STATE(ksCurThread), ThreadState_Restart);\n"
        "        return EXCEPTION_NONE;\n"
        "    }\n"
        "#endif\n"
        "    case X86PageUnmap: { /* Unmap */\n"
        "        setThreadState(NODE_STATE(ksCurThread), ThreadState_Restart);\n"
        "        return performX86FrameInvocationUnmap(cap, cte);\n"
        "    }",
        label="one-way unmapped final frame seal to read-only executable",
    )

    edit(
        "src/arch/x86/kernel/vspace.c",
        "map_ret = createSafeMappingEntries_PTE(paddr, vaddr, vmRights, vmAttr, vspace);",
        "map_ret = createSafeMappingEntries_PTE(paddr, vaddr, vmRights, executable, vmAttr, vspace);",
        label="Page Map PTE Execute argument",
    )

    edit(
        "src/arch/x86/kernel/vspace.c",
        "static exception_t performX86PageInvocationMapPTE(cap_t cap, cte_t *ctSlot, pte_t *ptSlot, pte_t pte,\n"
        "                                                  vspace_root_t *vspace)\n"
        "{\n"
        "    ctSlot->cap = cap;\n"
        "    *ptSlot = pte;\n"
        "    invalidatePageStructureCacheASID(pptr_to_paddr(vspace), cap_frame_cap_get_capFMappedASID(cap),\n"
        "                                     SMP_TERNARY(tlb_bitmap_get(vspace), 0));\n"
        "    return EXCEPTION_NONE;\n"
        "}",
        "static exception_t performX86PageInvocationMapPTE(cap_t cap, cte_t *ctSlot, pte_t *ptSlot, pte_t pte,\n"
        "                                                  vspace_root_t *vspace)\n"
        "{\n"
        "    *ptSlot = pte;\n"
        "#if defined(CONFIG_DEBUG_BUILD) && defined(CONFIG_ARCH_X86_64)\n"
        "    if (cap_frame_cap_get_capFIsDevice(cap)) {\n"
        "        static bool_t hios_device_pte_audit_logged = false;\n"
        "        const paddr_t pte_paddr = pte_ptr_get_page_base_address(ptSlot);\n"
        "        const paddr_t cap_paddr = pptr_to_paddr((void *)cap_frame_cap_get_capFBasePtr(cap));\n"
        "        const word_t xd = pte_ptr_get_xd(ptSlot);\n"
        "        const word_t pat = pte_ptr_get_pat(ptSlot);\n"
        "        const word_t pcd = pte_ptr_get_cache_disabled(ptSlot);\n"
        "        const word_t pwt = pte_ptr_get_write_through(ptSlot);\n"
        "        const word_t pat_index = (pat << 2) | (pcd << 1) | pwt;\n"
        "        const word_t pat_pa3 = (x86_rdmsr_low(IA32_PAT_MSR) >> 24) & 0xffu;\n"
        "        const word_t writable = pte_ptr_get_read_write(ptSlot);\n"
        "        const word_t present = pte_ptr_get_present(ptSlot);\n"
        "        const word_t execute_authority = cap_frame_cap_get_capFExecute(cap);\n"
        "        if (pte_paddr != cap_paddr || xd != 1 || pat_index != 3 ||\n"
        "            pat_pa3 != IA32_PAT_MT_UNCACHEABLE || writable != 1 ||\n"
        "            present != 1 || execute_authority != 0) {\n"
        "            printf(\"HIOS_GOP_PTE_AUDIT_ERROR cap_paddr=0x%lx pte_paddr=0x%lx xd=%lu pat=%lu pcd=%lu pwt=%lu pat_index=%lu pat_pa3=%lu rw=%lu present=%lu execute_cap=%lu\\n\",\n"
        "                   (word_t)cap_paddr, (word_t)pte_paddr, xd, pat, pcd, pwt,\n"
        "                   pat_index, pat_pa3, writable, present, execute_authority);\n"
        "            *ptSlot = makeUserPTEInvalid();\n"
        "            current_syscall_error.type = seL4_IllegalOperation;\n"
        "            return EXCEPTION_SYSCALL_ERROR;\n"
        "        }\n"
        "        if (!hios_device_pte_audit_logged) {\n"
        "            printf(\"HIOS_GOP_PTE_AUDIT device=1 paddr=0x%lx xd=%lu pat=%lu pcd=%lu pwt=%lu pat_index=%lu pat_pa3=%lu rw=%lu present=%lu execute_cap=0 memory_type=UC\\n\",\n"
        "                   (word_t)pte_paddr, xd, pat, pcd, pwt, pat_index, pat_pa3, writable, present);\n"
        "            hios_device_pte_audit_logged = true;\n"
        "        }\n"
        "    }\n"
        "#endif\n"
        "    ctSlot->cap = cap;\n"
        "    invalidatePageStructureCacheASID(pptr_to_paddr(vspace), cap_frame_cap_get_capFMappedASID(cap),\n"
        "                                     SMP_TERNARY(tlb_bitmap_get(vspace), 0));\n"
        "    return EXCEPTION_NONE;\n"
        "}",
        label="debug-only GOP device PTE readback enforces XD, UC PAT index and exact frame identity",
    )

    edit(
        "libsel4/arch_include/x86/interfaces/object-api-arch.xml",
        "        <method id=\"X86PageMapIO\"",
        "        <method id=\"X86PageMakeExecutable\" name=\"MakeExecutable\" manual_name=\"Make Executable\" manual_label=\"page_make_executable\">\n"
        "            <condition><config var=\"CONFIG_ARCH_X86_64\"/></condition>\n"
        "            <brief>Irreversibly seal an unmapped 4 KiB RAM frame as read-only executable.</brief>\n"
        "            <description>The operation succeeds only when this is the final capability to the frame object in the MDB. Delete or revoke all copies first. The transition cannot be reversed: all descendants of the sealed capability remain read-only, so the frame cannot acquire a writable alias.</description>\n"
        "            <error name=\"seL4_IllegalOperation\"><description>The frame is device memory, is not 4 KiB, or does not have writable non-executable authority.</description></error>\n"
        "            <error name=\"seL4_InvalidCapability\"><description>The frame is already mapped and must be unmapped before sealing.</description></error>\n"
        "            <error name=\"seL4_RevokeFirst\"><description>Another capability to the same frame object exists.</description></error>\n"
        "        </method>\n"
        "        <method id=\"X86PageMapIO\"",
        label="generated public X64 MakeExecutable API",
    )

    edit(
        "include/kernel/boot.h",
        "    bool_t   do_map,\n"
        "    sword_t  pv_offset",
        "    bool_t   do_map,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    bool_t   executable,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        label="X64 initial-task frame execution policy parameter",
    )

    edit(
        "src/kernel/boot.c",
        "    bool_t   do_map,\n"
        "    sword_t  pv_offset",
        "    bool_t   do_map,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    bool_t   executable,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        label="X64 initial-task frame execution policy plumbing",
    )

    edit(
        "src/arch/x86/kernel/boot.c",
        "            extra_bi_region,\n"
        "            true,\n"
        "            pptr_to_paddr((void *)(extra_bi_region.start - extra_bi_frame_vptr))",
        "            extra_bi_region,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            false,\n"
        "#endif\n"
        "            pptr_to_paddr((void *)(extra_bi_region.start - extra_bi_frame_vptr))",
        label="X64 extra boot info frames are non-executable",
    )

    edit(
        "src/arch/x86/kernel/boot.c",
        "            ui_reg,\n"
        "            true,\n"
        "            ui_info.pv_offset",
        "            ui_reg,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            true,\n"
        "#endif\n"
        "            ui_info.pv_offset",
        label="X64 initial task image keeps explicit trusted boot execute permission",
    )

    edit(
        "include/arch/x86/arch/kernel/boot.h",
        "#include <sel4/arch/bootinfo_types.h>",
        "#include <sel4/arch/bootinfo_types.h>\n"
        "#include <arch/kernel/elf.h>\n"
        "#include <object/structures.h>",
        label="X86 boot metadata can retain ELF and VM rights types",
    )

    edit(
        "include/arch/x86/arch/kernel/boot.h",
        "    vptr_t     v_entry;   /* entry point (virtual address) of userland image */",
        "    vptr_t     v_entry;   /* entry point (virtual address) of userland image */\n"
        "    Elf_Header_t *elf_file; /* stable BOOT_BSS snapshot, not relocated GRUB module */",
        label="UI boot information retains its ELF program headers",
    )

    edit(
        "include/arch/x86/arch/kernel/boot.h",
        "cap_t create_mapped_it_frame_cap(cap_t pd_cap, pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large,\n"
        "                                 bool_t executable);",
        "#ifdef CONFIG_ARCH_X86_64\n"
        "cap_t create_mapped_it_frame_cap(cap_t pd_cap, pptr_t pptr, vptr_t vptr, asid_t asid,\n"
        "                                 bool_t use_large, vm_rights_t vm_rights, bool_t executable);\n"
        "#else\n"
        "cap_t create_mapped_it_frame_cap(cap_t pd_cap, pptr_t pptr, vptr_t vptr, asid_t asid,\n"
        "                                 bool_t use_large, bool_t executable);\n"
        "#endif",
        label="X64 boot frame constructor accepts ELF-derived VM rights",
    )

    edit(
        "include/kernel/boot.h",
        "#include <arch/bootinfo.h>",
        "#include <arch/bootinfo.h>\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "#include <arch/kernel/elf.h>\n"
        "#endif",
        label="generic boot API can carry X64 initial ELF metadata",
    )

    edit(
        "include/kernel/boot.h",
        "    bool_t   executable,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        "    bool_t   executable,\n"
        "    Elf_Header_t *elf_file,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        label="X64 create_frames_of_region receives initial ELF headers",
    )

    edit(
        "src/kernel/boot.c",
        "    bool_t   executable,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        "    bool_t   executable,\n"
        "    Elf_Header_t *elf_file,\n"
        "#endif\n"
        "    sword_t  pv_offset",
        label="X64 boot frame creation receives initial ELF headers",
    )

    edit(
        "src/kernel/boot.c",
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.ipc_buf, vptr, IT_ASID, false, false);",
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.ipc_buf, vptr,\n"
        "                                          IT_ASID, false, VMReadWrite, false);\n"
        "#else\n"
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.ipc_buf, vptr, IT_ASID, false, false);\n"
        "#endif",
        label="root IPC buffer is explicitly RW/NX",
    )

    edit(
        "src/kernel/boot.c",
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.boot_info, vptr, IT_ASID, false, false);",
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.boot_info, vptr,\n"
        "                                          IT_ASID, false, VMReadWrite, false);\n"
        "#else\n"
        "    cap_t cap = create_mapped_it_frame_cap(pd_cap, rootserver.boot_info, vptr, IT_ASID, false, false);\n"
        "#endif",
        label="BootInfo frame is explicitly RW/NX",
    )

    edit(
        "src/kernel/boot.c",
        "            frame_cap = create_mapped_it_frame_cap(pd_cap, f, pptr_to_paddr((void *)(f - pv_offset)), IT_ASID, false, true);",
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            if (elf_file != NULL) {\n"
        "                bool_t covered;\n"
        "                bool_t writable;\n"
        "                bool_t page_executable;\n"
        "                const vptr_t page_vaddr = pptr_to_paddr((void *)(f - pv_offset));\n"
        "                if (!elf_getPagePermissions(elf_file, page_vaddr, &covered,\n"
        "                                            &writable, &page_executable)) {\n"
        "                    printf(\"HIOS_BOOT_ELF_PERMISSION_ERROR vaddr=0x%lx invalid_or_wx=1\\n\",\n"
        "                           (word_t)page_vaddr);\n"
        "                    return (create_frames_of_region_ret_t) {\n"
        "                        .region = S_REG_EMPTY,\n"
        "                        .success = false\n"
        "                    };\n"
        "                }\n"
        "                if (user_image_pages == 0) {\n"
        "                    printf(\"HIOS_ELF_FIRST_PAGE vaddr=0x%lx covered=%u writable=%u executable=%u elf=%p phnum=%u phoff=0x%lx\\n\",\n"
        "                           (word_t)page_vaddr, (unsigned)covered,\n"
        "                           (unsigned)writable, (unsigned)page_executable,\n"
        "                           (void *)elf_file, (unsigned)elf_file->e_phnum,\n"
        "                           (word_t)elf_file->e_phoff);\n"
        "                }\n"
        "                frame_cap = create_mapped_it_frame_cap(\n"
        "                    pd_cap, f, pptr_to_paddr((void *)(f - pv_offset)), IT_ASID,\n"
        "                    false, writable ? VMReadWrite : VMReadOnly, page_executable);\n"
        "                user_image_pages++;\n"
        "                if (!covered) {\n"
        "                    user_image_holes++;\n"
        "                } else if (page_executable) {\n"
        "                    user_image_rx++;\n"
        "                } else if (writable) {\n"
        "                    user_image_rw_nx++;\n"
        "                } else {\n"
        "                    user_image_r_nx++;\n"
        "                }\n"
        "            } else {\n"
        "                frame_cap = create_mapped_it_frame_cap(\n"
        "                    pd_cap, f, pptr_to_paddr((void *)(f - pv_offset)), IT_ASID,\n"
        "                    false, VMReadWrite, executable);\n"
        "            }\n"
        "#else\n"
        "            frame_cap = create_mapped_it_frame_cap(pd_cap, f, pptr_to_paddr((void *)(f - pv_offset)), IT_ASID, false, true);\n"
        "#endif",
        label="initial root image frames derive ROX/RWNX/RO_NX from PT_LOAD segments",
    )
    edit(
        "src/kernel/boot.c",
        "    seL4_SlotPos slot_pos_after;\n"
        "\n"
        "    slot_pos_before = ndks_boot.slot_pos_cur;",
        "    seL4_SlotPos slot_pos_after;\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    word_t user_image_pages = 0;\n"
        "    word_t user_image_rx = 0;\n"
        "    word_t user_image_rw_nx = 0;\n"
        "    word_t user_image_r_nx = 0;\n"
        "    word_t user_image_holes = 0;\n"
        "#endif\n"
        "\n"
        "    slot_pos_before = ndks_boot.slot_pos_cur;",
        label="count initial ELF page permission classes",
    )

    edit(
        "src/kernel/boot.c",
        "    slot_pos_after = ndks_boot.slot_pos_cur;\n"
        "\n"
        "    return (create_frames_of_region_ret_t) {",
        "    slot_pos_after = ndks_boot.slot_pos_cur;\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "    if (elf_file != NULL) {\n"
        "        printf(\"HIOS_BOOT_ELF_PERMISSIONS pages=%lu rx=%lu rw_nx=%lu r_nx=%lu holes=%lu wx_rejected=1 root_rwx=0\\n\",\n"
        "               user_image_pages, user_image_rx, user_image_rw_nx,\n"
        "               user_image_r_nx, user_image_holes);\n"
        "    }\n"
        "#endif\n"
        "\n"
        "    return (create_frames_of_region_ret_t) {",
        label="report initial task W^X page class totals",
    )

    edit(
        "src/arch/x86/kernel/boot.c",
        "            extra_bi_region,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            false,\n"
        "#endif\n"
        "            pptr_to_paddr((void *)(extra_bi_region.start - extra_bi_frame_vptr))",
        "            extra_bi_region,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            false,\n"
        "            NULL,\n"
        "#endif\n"
        "            pptr_to_paddr((void *)(extra_bi_region.start - extra_bi_frame_vptr))",
        label="extra BootInfo frames have no ELF metadata and remain RW/NX",
    )

    edit(
        "src/arch/x86/kernel/boot.c",
        "            ui_reg,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            true,\n"
        "#endif\n"
        "            ui_info.pv_offset",
        "            ui_reg,\n"
        "            true,\n"
        "#ifdef CONFIG_ARCH_X86_64\n"
        "            false,\n"
        "            ui_info.elf_file,\n"
        "#endif\n"
        "            ui_info.pv_offset",
        label="initial root task uses per-page PT_LOAD permissions, not blanket RWX",
    )

    edit(
        "src/arch/x86/kernel/boot_sys.c",
        "#define HIGHMEM_PADDR 0x100000",
        "#define HIGHMEM_PADDR 0x100000\n"
        "#define HIOS_MAX_BOOT_ELF_PHDRS 128u\n"
        "\n"
        "typedef struct {\n"
        "    Elf_Header_t header;\n"
        "    Elf_Phdr_t phdr[HIOS_MAX_BOOT_ELF_PHDRS];\n"
        "} hios_boot_elf_snapshot_t;\n"
        "\n"
        "BOOT_BSS static hios_boot_elf_snapshot_t hios_boot_elf_snapshot;",
        label="reserve bounded persistent BOOT_BSS storage for initial ELF metadata",
    )

    edit(
        "src/arch/x86/kernel/boot_sys.c",
        "    if (!elf_checkFile(elf_file, boot_module_end - boot_module_start)) {\n"
        "        printf(\"Boot module does not contain a valid ELF image\\n\");\n"
        "        return 0;\n"
        "    }",
        "    if (!elf_checkFile(elf_file, boot_module_end - boot_module_start)) {\n"
        "        printf(\"Boot module does not contain a valid ELF image\\n\");\n"
        "        return 0;\n"
        "    }\n"
        "    if (elf_file->e_phnum > HIOS_MAX_BOOT_ELF_PHDRS) {\n"
        "        printf(\"Boot module ELF has too many program headers (%u > %u)\\n\",\n"
        "               elf_file->e_phnum, HIOS_MAX_BOOT_ELF_PHDRS);\n"
        "        return 0;\n"
        "    }\n"
        "    memcpy(&hios_boot_elf_snapshot.header, elf_file, sizeof(Elf_Header_t));\n"
        "    hios_boot_elf_snapshot.header.e_phoff = sizeof(Elf_Header_t);\n"
        "    memcpy(hios_boot_elf_snapshot.phdr,\n"
        "           (void *)((paddr_t)elf_file + elf_file->e_phoff),\n"
        "           elf_file->e_phnum * sizeof(Elf_Phdr_t));",
        label="copy validated ELF program headers before image relocation can overwrite GRUB module",
    )

    edit(
        "src/arch/x86/kernel/boot_sys.c",
        "    boot_state.ui_info.v_entry = entry;",
        "    boot_state.ui_info.v_entry = entry;\n"
        "    boot_state.ui_info.elf_file = &hios_boot_elf_snapshot.header;",
        label="retain stable BOOT_BSS ELF snapshot for per-page permission mapping",
    )

    edit(
        "src/arch/x86/kernel/elf.c",
        "#include <linker.h>",
        "#include <linker.h>\n"
        "#include <util.h>",
        label="ELF segment page classification uses checked alignment helpers",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "static BOOT_CODE cap_t create_it_frame_cap(pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large, seL4_Word map_type, bool_t executable)",
        "static BOOT_CODE cap_t create_it_frame_cap(pptr_t pptr, vptr_t vptr, asid_t asid,\n"
        "                                               bool_t use_large, seL4_Word map_type,\n"
        "                                               vm_rights_t vm_rights, bool_t executable)",
        label="boot frame cap constructor accepts ELF VM rights",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "            wordFromVMRights(VMReadWrite), /* capFVMRights       */\n"
        "            0,                             /* capFIsDevice       */\n"
        "            executable                     /* capFExecute        */",
        "            wordFromVMRights(vm_rights),  /* capFVMRights       */\n"
        "            0,                             /* capFIsDevice       */\n"
        "            executable                     /* capFExecute        */",
        label="initial frame cap preserves ELF-derived VM rights",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "return create_it_frame_cap(pptr, 0, asidInvalid, use_large, X86_MappingNone, false);",
        "return create_it_frame_cap(pptr, 0, asidInvalid, use_large, X86_MappingNone,\n"
        "                               VMReadWrite, false);",
        label="unmapped initial frame defaults RW/NX",
    )

    edit(
        "src/arch/x86/64/kernel/vspace.c",
        "BOOT_CODE cap_t create_mapped_it_frame_cap(cap_t vspace_cap, pptr_t pptr, vptr_t vptr, asid_t asid, bool_t use_large,\n"
        "                                           bool_t executable)\n"
        "{\n"
        "    cap_t cap = create_it_frame_cap(pptr, vptr, asid, use_large, X86_MappingVSpace, executable);",
        "BOOT_CODE cap_t create_mapped_it_frame_cap(cap_t vspace_cap, pptr_t pptr, vptr_t vptr,\n"
        "                                           asid_t asid, bool_t use_large,\n"
        "                                           vm_rights_t vm_rights, bool_t executable)\n"
        "{\n"
        "    cap_t cap = create_it_frame_cap(pptr, vptr, asid, use_large,\n"
        "                                    X86_MappingVSpace, vm_rights, executable);",
        label="boot frame map installs ELF-derived VM rights",
    )

    # Only write after every exact source match has been validated. Re-check
    # every destination immediately before writing so a static symlink in the
    # source tree cannot redirect the patch outside the pinned checkout.
    for relative, content in files.items():
        resolve_patch_target(root, relative).write_text(content, encoding="utf-8")
    print(f"HIOS_X64_EXECUTE_PATCH_APPLIED files={len(files)}")
    for relative in sorted(files):
        print(f"  {relative}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
