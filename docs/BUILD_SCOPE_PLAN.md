# LFC Rebirth — Build and Scope Plan
Status: draft for owner approval | Version 0.0.0 | Transaction 000

## Governing directives
Rule 1: If LFC can own it, we own it.
Rule 1.1: If it has not been built, then we adapt an existing outside item UNTIL one can be built to serve its purpose by us.
Use LFC-owned application frameworks and payment platform; document transitional dependencies, licensing, interfaces and replacement criteria. Use established safe cryptographic implementations and required platform APIs. Permitted technologies include Java, HTML, Python, C, C+, C++, JS, EJS, CSS, Node and others as appropriate; C+ remains pending clarification. Final network configuration TBD as needs arise; self-hosted services, direct encrypted connections and proxy avoidance where practical. Clean-room rebuild, no legacy code dependencies.
## Integration and security
Registration owns attendee profiles, tickets, orders, payments, badges and admission. Staff owns events, personnel, permissions and operations. Website is one browser interface with attendee and staff sides. Native clients consume versioned authenticated APIs, never access backend databases directly. API and identity standards remain provisional; agree contracts before integration. Backend enforces event-scoped permissions; use secure OS credential storage, short-lived sessions, staff MFA, revocation and audit. No production secrets or real personal data in public repositories, fixtures or logs. No direct card handling; use LFC payment service, with live settlement gated on compliance and network arrangements. Offline datasets must be minimal, encrypted, expiring and device-scoped; queued writes use idempotency, conflict resolution and audit. No unrestricted offline privileged operations.
## Development governance
Transaction 000 approves scope, stack, interfaces and threat model. Each subsequent transaction delivers working code, tests, documentation and rollback notes. No placeholders counted as complete. Independent semantic releases, reproducible builds, pinned dependencies, CI, synthetic fixtures, linked cross-repo PRs and compatible rollout. No production deployment without owner approval. Release gates: clean build, unit/integration/contract tests, authorization and event isolation, dependency/secret scans, accessibility, offline recovery, device loss/revocation, signed distribution and rollback verification.

## Mission
Owner-confirmed: exclusively staff and authorized convention personnel. No attendee-facing Windows mode. Native Windows EXE for executive, department and on-site operations, including hardware and offline workflows. Staff roles determine access; registration desk functions operate on behalf of attendees, not as attendee accounts.
## Build roadmap
| Transaction | Deliverable and acceptance |
|---|---|
| 001 | Native application scaffold, reproducible EXE build, configuration and diagnostics; clean Windows installation smoke test. |
| 002 | LFC-owned desktop framework, navigation, accessibility, window lifecycle and reusable controls; keyboard and scaling tests. |
| 003 | Staff authentication, MFA, secure credentials, session expiry, event/role selection and device enrollment; unauthorized access denied. |
| 004 | Typed API clients, compatibility checks, retries, error handling and audit correlation; contract tests against Staff and Registration. |
| 005 | Executive and department dashboards, staff assignments, shifts and operational tasks; event isolation tests. |
| 006 | Registration desk lookup, ticket adjustments and check-in through Registration APIs; duplicate and unauthorized action tests. |
| 007 | Badge layout, printer integration, QR/barcode scanners, print queue and reprint audit; physical-device acceptance tests. |
| 008 | Program, room, vendor and inventory operations; conflict and permission tests. |
| 009 | Finance and reconciliation dashboards, authorized refunds and exports via owning service; no local authoritative ledger. |
| 010 | Restricted incident management, escalation and command-center announcements; privacy and role tests. |
| 011 | Offline venue mode, encrypted cache, durable scan/operation queue, conflict resolution and recovery; outage and lost-device drills. |
| 012 | Signed EXE/installer, update and rollback mechanism, diagnostics, accessibility, load/security testing and deployment runbooks. |
## Exclusions and open decisions
No attendee portal, direct card handling, standalone authoritative database or independent staff identity store. Windows versions/architectures, native language/toolchain, printer/scanner models, installer format, signing arrangements, offline permissions and hardware procurement TBD. C++/C#/Java and other suitable languages are candidates, not approved selections.
