# CI failure ledger

One row per red CI run, appended automatically by the `ledger` jobs in the ci,
analyze, and integration workflows. They push a single row to `development`
with the run's own token - pushes made with GITHUB_TOKEN trigger no further
workflows, so this cannot recurse, and no issue tracker is involved. The
commit that repairs a failure updates its row in the same change.

## Classes

- `code` - a real defect; the analyzer verdict stands.
- `substrate` - runner/toolchain drift; the verdict describes the environment,
  not the code (docs/adr/0012-analysis-toolchain.md).
- `triage` - new checks firing on acceptable code; the response is a config
  triage, recorded here.
- `infra` - Store 403, CDN 5xx, image-level outages.
- `triage: not yet labelled` - fresh row awaiting classification.

## Stability queries

- Instance-fix only: a row re-reddens after its repairing commit.
- Class-fix: no row of a class re-reddens after its repairing commit.
- Withdrawn: a red streak ended with no repairing commit - the environment
  changed back on its own; re-examine the class on the next drift.

## Occurrences

| when (UTC) | workflow on ref | class | evidence | status |
| --- | --- | --- | --- | --- |
| 2026-11-19 10:24 | ci on development | code | cpp-lint: clang-tidy member-initializer finding, fault tests | repaired @cab26e4 |
| 2026-11-20 to 2026-11-29 | analyze on main | substrate | 9+ consecutive nightly failures; pinned clang-tidy 20 vs image MSVC 14.52 STL (STL1000); ADR-0012 | repaired @bb94056 (2026-11-23); delivered to main 2026-11-29 via PR #59 |
| 2026-11-23 14:57, 15:07 | ci on faults/adr-0011 | triage | clang 22.1.3 new checks during the repair sequence (241 diagnostics, 6 checks triaged per ADR-0012) | repaired in-sequence @6c5c198..bb94056 |
