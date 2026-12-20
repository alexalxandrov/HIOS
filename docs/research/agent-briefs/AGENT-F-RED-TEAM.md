# Agent F — independent red-team review of HIOS architecture

Status: OPEN RESEARCH TASK. This agent must be skeptical and independent.

## Objective

Independently challenge HIOS's owner-approved standalone seL4 kernel decision and the system architecture around it, as if reviewing a high-assurance OS project with limited engineering resources. Do not assume the decision is correct; identify concrete blockers or confirm it within a bounded threat model. Only the owner may reopen ADR-0001.

## Required review scope

- Native no-VM component architecture.
- standalone seL4 17.0.0 as the selected kernel, including X64 proof scope, SMP, IOMMU, boot/startup and DMA trust assumptions.
- L4Re/Fiasco.OC as a conditional fallback only; NOVA only if evidence identifies a concrete reason to reopen ADR-0001.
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

Do not modify the kernel choice, ADR status, or implementation. This is an independent challenge of the accepted decision, not a decision-making authority.


## Independence protocol — 2026-12-20

A same-session preliminary review exists at docs/research/reports/REPORT-F-CRITICAL-REVIEW.md. It is explicitly **not independent** and must be treated as a hypothesis list, not as the answer.

For a genuinely independent review, first produce a blind assessment of the project charter, platform target, ADRs and roadmap without reading Reports A/B/C/E/F. Commit that initial assessment. Only then read the research reports and write a second section identifying agreement, disagreement, overlooked risks and factual corrections. Do not merely reproduce the current risk table.

The independent reviewer must specifically test the L4Re SSK certification interpretation, single-socket side-channel constraints, seL4 proof scope, PCI ACS/IOMMU assumptions, driver dependency closures, and the feasibility of the reduced native prototype. It must distinguish a framework's general features from actual Target 001 validation.


## Post-selection review requirements — 2026-12-20

ADR-0001 now ACCEPTS standalone seL4 as the HIOS kernel foundation. The independent review must:
- examine release 17.0.0 sources and matching l4v proofs, not rely on summary statements;
- resolve the `KernelFastpath=ON` setting in `X64_verified.cmake` versus the documented "no fast path" proof scope;
- analyse that the proof-oriented X64 config has `KernelMaxNumNodes=1`, while SMP is supported but unverified;
- address the release caveat that SMP is not expected to provide strong intransitive non-interference for information flow;
- assess trusted-driver/device-untyped authority and the unverified x86 IOMMU path;
- propose a small credible single-core baseline and identify what must change to reach a secure four-core laptop;
- state explicit, testable conditions that would justify reopening ADR-0001;
- use [SEL4-QUALIFICATION-PLAN.md](../SEL4-QUALIFICATION-PLAN.md) as the active baseline, but independently verify its claims.

Do not simply restate the same-session Report F. Commit the blind assessment first, then compare it against the existing reports.
