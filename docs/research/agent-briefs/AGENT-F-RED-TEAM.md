# Agent F — independent red-team review of HIOS architecture

Status: OPEN RESEARCH TASK. This agent must be skeptical and independent.

## Objective

Challenge HIOS's proposed direction as if reviewing a high-assurance OS project with limited engineering resources. Do not assume the current preferred ideas are correct.

## Required review scope

- Native no-VM component architecture.
- seL4 as a kernel candidate.
- L4Re/Fiasco.OC and NOVA alternatives.
- QNX/BlackBerry-inspired service model.
- Selective code reuse from Linux/BSD/ReactOS/Redox/GrapheneOS.
- Genode reference-only constraint.
- HIOS-owned ABI, driver adapters, GUI, package manager and file trust system.
- HP EliteBook x360 1030 G4 Target 001.

## Required challenge questions

1. Is combining code from unrelated OSes actually cheaper than writing selected components from scratch?
2. Which imported components will drag in their original kernel assumptions and create a "Franken-OS"?
3. Does a microkernel meaningfully reduce the TCB after adding PCI, ACPI, IOMMU, firmware, USB, network, GPU and storage services?
4. Is seL4's verification story compatible with the features HIOS needs on this Intel x86 target?
5. Is the no-VM requirement consistent with desired compatibility and strong isolation? What are the trade-offs?
6. What is the smallest credible end-to-end prototype?
7. Which requirements should be deferred or dropped?
8. What can realistically be achieved by a small team using coding agents, and what still needs expert review, hardware access, formal methods, or vendor documentation?
9. Which assumptions in existing HIOS documents are unsupported, ambiguous or contradictory?
10. What alternative architecture would you recommend if starting from zero?

## Required output

Write `docs/research/reports/REPORT-F-CRITICAL-REVIEW.md`.

Must contain:
- top 10 risks ranked by severity and likelihood;
- contradictions and incorrect assumptions found in repository docs;
- minimum viable native prototype definition;
- estimate ranges for major subsystems, with basis and uncertainty;
- stop/go criteria;
- proposed ADR changes;
- a deliberately strong counterproposal to the current direction.

Do not modify the kernel choice, ADR status, or implementation. This is a review, not a decision.
