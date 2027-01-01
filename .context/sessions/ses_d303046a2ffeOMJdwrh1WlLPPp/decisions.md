# Decisions

<!-- Laconic append, format: - YYYY-MM-DD: decision — why -->

- 2027-01-01: Seeded `.opencode/PROJECT-PROFILE.md`, `plan/` board dirs, `.context/DESIGN-RULES.md` draft, and `.context/repo-map.md` — orchestrator kit bootstrap before any code changes.
- 2027-01-01: Left `.context/DESIGN-RULES.md` as an unvalidated draft (nine canonical headings) — requires `oracle` validation and explicit user approval before use.
- 2027-01-01: Did not create `plan/README.md` — write was permission-denied by the harness; reported instead of retrying another path.
- 2027-01-01: Scope: winget PR #504443 moderator requires PrivacyUrl -> add PRIVACY.md + publish; user also asked to create a development command, fix all workflows, improve/fix program, push everything, delete branches, remove legacy code.
- 2027-01-01: Built-in `general` subagent is the only agent with working shell (kit agents: permission denied); use it for builds/git/Actions; developer-fixer edits source.
- 2027-01-01: Legacy code = pre-2.0 `v1/` settings clean-slate lifecycle (hasLegacyData/clearLegacyData/checkLegacySettings + test + docs) and legacy stopBits-3 comment; remove per user instruction.
- 2027-01-01: Branch topology: origin/master=346d45e is ancestor of HEAD c2bbe4a; local master/deslop=948662d has 8 superseded deslop commits; plan to fast-forward origin/master to final HEAD then delete non-master branches.
- 2027-01-01: `gh` token scopes lack `workflow`; push of workflow-file edits may be rejected — verify at push time.
- 2027-01-01: Task complete — masters pushed (d9e384d, 09e9d59), branches/worktrees cleaned, winget PR updated (fork 0a0ef98); re-review APPROVE; comprehension DEEP PASS (8/8).
