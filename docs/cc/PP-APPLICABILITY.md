# HIOS Common Criteria — Protection Profile applicability report

- Status: **RESEARCH COMPLETE FOR INITIAL SCREENING; NO PP SELECTED**
- Date checked: 2026-12-24
- Product: whole HIOS operating system; initial OE Target 001.
- Important: PP applicability is scheme-specific. A profile is not selected merely because its title says “Operating System”.

## 1. Executive finding

The strongest thematic match found is the **Protection Profile for General Purpose Operating Systems (PP_OS)**. It is designed around an OS managing hardware/software resources and providing common services; its stated TOE boundary includes the OS kernel, drivers, shared libraries and selected essential security applications. This conceptually aligns with the owner's whole-OS TOE decision.

However, the available versions have materially different status and normative bases:

- **PP_OS v5.0 (2026-03-20)**: the current linkable document on the Common Criteria operating-system project site states conformance to CC:2022 Revision 1. It is a project-hosted release/draft artefact in the repository's “Draft Version” area, not shown in the CC Portal catalogue as a certified PP. It cannot presently be treated as a certified PP or as accepted by a chosen certification scheme without written confirmation from that scheme and the evaluator.
- **PP_OS v4.3 (2022-09-27)**: listed in the CC Portal as a certified US-scheme Protection Profile, EAL1, CC v3.1. NIAP lists it as a US Government Approved Protection Profile. It is an established profile, but its US scheme status does not automatically make it acceptable under another national scheme or for a non-US applicant. The NIAP profile record also shows a transition date of 2023-03-27; therefore it must not be assumed to remain available for starting a new NIAP evaluation in 2026. The CC Portal's historical certification listing and NIAP's current transition policy are distinct facts; obtain written confirmation before planning around v4.3.
- **Older German Operating System PP v2.0**: appears in the CC Portal catalogue as EAL4+ with ALC_FLR.3, issued 2010. Its age, technical assumptions and product-category fit require review; no evidence yet establishes that it is appropriate for a modern native microkernel desktop OS.
- **General-purpose computing platform PP (GPCP)**: NIAP material exists for the hardware platform category (servers, PC clients, laptops and tablets). This is a platform/hardware PP, not a substitute for the HIOS OS PP. Target 001 hardware is outside the proposed HIOS software TOE unless the boundary is changed; this profile is not a reason to claim laptop firmware/hardware evaluated.

## 2. Profile comparison

| Candidate | Scope/status found | CC basis / assurance | HIOS fit | Disposition |
|---|---|---|---|---|
| PP_OS v5.0 | General-purpose OS; project-hosted current release-linkable document; not listed as certified in CC Portal during this check | CC:2022 Rev.1; PP text says Part 2 and Part 3 extended; no assurance package claim | Best conceptual match to whole HIOS TOE, subject to checking every SFR/EA and HIOS capability | **Primary candidate for technical gap analysis only; not yet a conformance claim** |
| PP_OS v4.3 | Certified PP, US scheme / NIAP approved | CC v3.1 Rev.5; EAL1 | OS category matches, but old CC generation, US scheme constraints and technical profile requirements may not fit HIOS | **Fallback / transition analysis only; scheme must confirm acceptance** |
| Operating System PP v2.0 (DE) | CC Portal catalogue; historical certified profile | EAL4+ ALC_FLR.3; older profile | Potentially higher assurance baseline but likely age/technology mismatch; detailed PP text and scheme acceptance not yet assessed | **Do not select without evaluator-led suitability review** |
| General-Purpose Computing Platforms PP | Hardware platform category; NIAP source | Platform-focused | Not the software TOE; Target 001 remains OE | **Not the HIOS OS PP** |

## 3. Relevant PP_OS v5.0 scope observations

The published text describes a general-purpose OS and places kernel, drivers, shared libraries and selected security applications within the TOE. It explicitly treats the physical/virtual platform as outside the TOE boundary but relied upon by it. This supports the preliminary HIOS software TOE / hardware OE separation.

The v5.0 text says it conforms to CC:2022 Revision 1, Part 2 extended and Part 3 extended, and does not claim conformance to another PP. It references permitted PP configurations/modules including TLS and X.509 packages. Its own assurance text states that the PP does not claim an assurance package and that the OS PP's ALC evaluation activities are limited to end-user-visible lifecycle aspects rather than a full examination of the developer's configuration-management process. HIOS's owner-directed source-build, provenance, isolated-build and whole-repository audit requirements therefore need explicit additional assurance rationale/evidence; they are not automatically satisfied by PP_OS conformance.

A microkernel architecture is not automatically excluded by the general OS definition. But HIOS must demonstrate that its kernel, service graph, drivers, libraries and essential security services implement the PP's required security functionality and Evaluation Activities. A capability system or formal proof of one kernel configuration cannot be substituted for PP requirements.

## 4. Scheme and edition constraints

### Common Criteria / CCRA

CC recognition is not a universal promise that every PP, assurance level or national use case is accepted everywhere. The applicant must select a national scheme/certification body and accredited evaluation facility, then confirm the applicable CC/CEM edition, transition policy, accepted PP, assurance package, attack-potential methodology, target product category and certificate recognition scope.

### EUCC — conditional example, not selected

The EUCC scheme applies CC and CEM. The current consolidated EU regulation permits CC:2022 / ISO/IEC 15408:2022 and ISO/IEC 18045:2022 as the current basis. It also retains a transition allowance until **31 December 2027** for older CC v3.1 Rev.5 / ISO 2009 and CEM 3.1 Rev.5 / ISO 18045:2008; the transition provision also permits use of older-vintage PPs in specified circumstances until that date. The published CC transition policy separately says an ST based on CC:2022 may claim a v3.1 PP only up to 31 December 2027.

Given the current date (24 December 2026), an EUCC route based on PP_OS v4.3 would have a short remaining transition window. It should not be chosen without immediate written confirmation from the intended EUCC certification body and ITSEF that the product/PP combination can be accepted and completed within the applicable dates. A CC:2022 custom ST or future certified CC:2022 PP may be more sustainable, but exact eligibility and technical-domain requirements must be confirmed. EUCC is not assumed to be the user's jurisdiction.

### NIAP / US

PP_OS v4.3 is shown by NIAP as US Government Approved and tied to CC v3.1. This is a US scheme route, not a generic international shortcut. HIOS must not claim NIAP conformance unless the applicant, product, lab, configuration and scheme requirements meet NIAP policy.

## 5. Recommended provisional route

1. Keep PP_OS v5.0 as the primary technical comparison baseline, **not** as a certified or selected PP.
2. In parallel, create a delta analysis against certified PP_OS v4.3 to identify legacy requirements and possible transition compatibility, without making a v4.3 conformance claim.
3. Prefer a CC:2022-based Security Target unless the chosen scheme/lab provides a documented reason to use another basis.
4. Do not select EAL1, EAL4 or an augmented package by intuition. Derive the assurance package from threat/risk, scheme rules, intended deployment, PP/PP-module requirements, developer evidence and laboratory capability.
5. Obtain a written scheme/lab ruling on whether PP_OS v5.0 is usable, whether a custom ST is preferred, which CC/CEM edition applies, and what recognition/transition rules govern the certificate.
6. Treat any claim of full-OS certification as applying only to the exact TOE version, evaluated configuration, hardware OE assumptions and certificate scope.

## 6. Open decisions / stop gates

- National certification scheme / jurisdiction: **NOT SELECTED**.
- Certification body and ITSEF: **NOT SELECTED**.
- Applicable CC/CEM edition for that scheme: **NOT CONFIRMED**.
- PP_OS v5.0 status/acceptance: **NOT CONFIRMED**.
- PP or PP-Configuration: **NOT SELECTED**.
- EAL / assurance package: **NOT SELECTED**.
- Target 001 exact hardware revision/firmware/configuration freeze: **NOT DONE**.
- Full TOE implementation and product version: **NOT AVAILABLE**.

No submission or certification claim should be made until these gates are resolved.

## 7. Primary sources

- PP_OS v5.0 current project-hosted text: https://commoncriteria.github.io/operatingsystem/main/operatingsystem-release-linkable.html
- PP_OS project repository, which labels v5.0 as Draft Version and v4.3 as Release Version: https://github.com/commoncriteria/operatingsystem
- NIAP PP_OS v4.3 record: https://www.niap-ccevs.org/protectionprofiles/469
- CC Portal certified PP catalogue: https://www.commoncriteriaportal.org/pps/index.cfm
- EUCC consolidated regulation (EU) 2024/482: https://eur-lex.europa.eu/eli/reg_impl/2024/482
- EUCC scheme information / Dec 2025 amendment: https://certification.enisa.europa.eu/certification-library/eucc-certification-scheme_en
- CC:2022 transition policy: https://commoncriteriaportal.org/files/ccfiles/CC2022CEM2022TransitionPolicy.pdf
- NIAP General-Purpose Computing Platforms PP (hardware/platform category): https://www.niap-ccevs.org/api/file/get_public_file?file_id=38030
