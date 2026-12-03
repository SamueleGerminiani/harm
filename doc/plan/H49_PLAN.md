# H49-docker-test-paths plan: the hint-level tests pass when HARM sits at /harm (Docker image)

## Why
- The Docker image samger/harm:v4.1.3 failed to build (2026-12-03, jupiter): its build-time `ctest -LE slow` stops
  on `h46_unit`, whose T2 (`test_t2_same_as_the_wrapper`, 8 cases) fails. T2 replaces the repository path with
  `<HARM>` in the configuration files before comparing them with the reference; in the image the repository is
  `/harm`, so the closing tag `</harm>` also becomes `<<HARM>>`. HARM, harm-coi and the study's scripts are correct;
  254 of 255 tests pass in the image. On macOS and in the Linux runs the path was longer and never matched.
- The user, 2026-12-03: fix the test, release v4.1.4, build the image from that.

## What changes (`eval/hint-levels/tests/test_hint_levels.py` only; no code, data or result changes)
1. T2's path clean-up moves to a module function `_norm(s, work, root, harm, python)` and replaces a path only where
   it stands as a path: not preceded by a letter, digit, `_` or `<`, and followed by `/`, a quote, a space or the
   end. The other replacements and their order stay as they are, so `adapter_reference.json` is unchanged.

## Tests (written first, committed failing)
| # | Test |
|---|---|
| T10 | `_norm` with root `/harm`: `</harm>` and `<harm>` stay as they are, `/harm/tests/x.vcd` becomes `<HARM>/tests/x.vcd`, `'/harm'` becomes `'<HARM>'`; with root `/home/u/harm` the same text gives the same result as before |

T10 runs under `h46_unit`; ctest stays at 290 tests.

## Closing
- T2 and T10 pass on macOS; `h46_unit` passes; VALIDATION entry, PLAN.md row, H49 in the report's milestone table
  (PDF rebuilt).
- After the user's sign-off: `--no-ff` merge into `dev`, `dev` into `main`, tag `v4.1.4`, GitHub release with
  neutral notes.
- Docker: `docker/build.sh v4.1.4` on jupiter (trivergence told first), its in-image ctest must pass; push
  `samger/harm:v4.1.4` (`:latest` stays at v4.1 unless the user says otherwise). The paper's harm-repo reference
  moves to v4.1.4.
