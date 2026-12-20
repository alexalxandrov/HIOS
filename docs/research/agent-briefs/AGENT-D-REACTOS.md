# Agent D — ReactOS, Windows driver models and compatibility research

Status: OPEN RESEARCH TASK. No implementation authorization.

## Objective

Determine what HIOS can legitimately and practically learn from or selectively reuse from ReactOS, and distinguish:
- reusable independent algorithms/libraries;
- Windows-compatible user-mode APIs;
- NT object/process/memory models;
- WDM/KMDF driver framework implementation;
- actual device drivers;
- code tightly coupled to the ReactOS kernel.

HIOS is not required to run Windows binaries or drivers. Any compatibility layer is optional and must remain outside the trusted core.

## Questions

1. What are the current ReactOS architecture, supported architectures, and quality/maturity statements?
2. How are WDM driver objects, IRPs, PnP, power management, DMA, interrupts and device stacks modeled?
3. Which parts of ReactOS are sufficiently self-contained to be candidates for selective porting?
4. Could a native HIOS subsystem expose a limited NT/Win32 compatibility API without importing NT kernel assumptions?
5. What would be required to execute an actual Windows kernel driver? Explain why copying a .sys file is not a meaningful port.
6. How does ReactOS licensing work in practice? Review repository-level licensing, file headers, public-domain headers, GPL components, third-party notices and provenance requirements.
7. Which parts of the source tree are relevant to HIOS's exact target hardware?
8. Is code reuse preferable to reimplementation from public specifications?

## Required output

Write `docs/research/reports/REPORT-D-REACTOS.md`.

Include:
- subsystem map;
- compatibility boundary proposal;
- file-level sample audit for at least 10 representative files from different subsystems;
- licensing/provenance table;
- realistic driver-reuse conclusion;
- a strict "not reusable as-is" list;
- recommendation on whether HIOS should ever pursue Win32/NT compatibility.

Do not copy code into HIOS. Do not make licensing assertions based only on a GitHub repository's top-level license badge.


## Additional findings required — checked 2026-12-20

The initial survey is available at docs/research/reports/REPORT-D-REACTOS.md. Complete the independent review by checking these boundaries against current upstream sources:
- NT 5.2 object model, I/O Manager, IRP stack/completion/cancellation, PnP and power manager flows;
- PDO/FDO/filter device stacks and bus/function/class layering;
- kernel-mode WDM/KMDF dependencies (IRQL, DPC/APC, MDL, DMA, ISR, device objects and NT handles);
- current x64 maturity separately from the stable x86 release, and the fact that 0.4.16 remains alpha;
- actual file-level license/provenance, especially GPL kernel code, LGPL/Wine, MIT uACPI, Microsoft FastFAT and unlabelled DDK header files.

Do not recommend direct .sys loading or a full WDM compatibility kernel as an early HIOS driver strategy. Consider only a later optional user-mode Win32 subsystem, separately from the native HIOS ABI. Any selected source must be audited at an immutable upstream commit, including dependencies and notices.
