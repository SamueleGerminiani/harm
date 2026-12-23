# H50-check-mode plan: HARM checks existing assertions on many traces, with verdicts that match a trace checker

## Why
- trivergence (B11-4, the lead's request, 2026-12-23) wants HARM's check mode to replace its own trace checker
  (OpenFPV trace mode + Verilator replay, ~130 s per mutant) for mutant kills of mined suites. Its test: PIT's B7
  suites, 827 distinct statements, all formally proven on the golden design; 6 golden VCDs of 10,001 cycles each.
  Reproducer on jupiter: /home/sam/triad/runs/b11-4/harmcheck/ (trivergence's data; not committed here).
- What it found with `<template check="1">` (the HARM in its image triad-toolchain:t9; see below):
  1. 102 of 827 statements, written from HARM's own printout, do not parse: 101 contain `?:` (from harm-coi's RTL
     predicates) or `$past(...)` with `::` inside; 1 gives "Calling top() on empty Stack".
  2. 140 of the 725 that parse fail on the golden traces; its checker sees 7.
  3. The output is a printed table; one run per trace set; `--max-threads 8` gives no speedup (59 s vs 63 s).
- Diagnosis of 2 (2026-12-23, jupiter ~/h50diag): the 6 VCDs are merged into one trace and the check path evaluates
  windows across the file boundaries (every failing window is at a boundary, e.g. [10000,10001], [20001,20002]).
  With one VCD per run, the union is 7 failing assertions, exactly the 7 of trivergence's expected result; all 7 fail
  only at cycle 0 of a trace, during reset. Mining cuts the trace at each file's end (CR1), so the bug is in the
  check path; T2 also checks that mining and checking agree.
- Found after approval (2026-12-23, jupiter ~/h50diag): trivergence's image runs `HARM v3-222-g55bc66a` (a pre-v4
  build), not 41d5e96. Released HARM v4.1.4 (samger/harm:v4.1.4), on the same command with the 6 VCDs merged:
  all 827 statements parse, exactly the expected 7 fail, 820 hold. The parse failures and the file-boundary
  failures were fixed in HARM before v4.1.4; items 1 and 2's boundary part need no code change and stay as
  regression tests (T1, T2).
- trivergence's checker rule (OpenFPV trace mode, told 2026-12-23), the reference for parity: per VCD file, never
  joined; sampled values at every active clock edge; every edge may start an attempt, cycle 0 and reset cycles
  included (no reset rule); an attempt that reads x/z is unknown, never a violation, unless already violated;
  attempts still pending at the end of a file hold (weak) and are counted as pending; verdict per (property, file):
  violated at the first violating step, else unknown, else holds. Its Verilator replay stays on its side.

## What changes
1. **Parser accepts what the printer prints.** Every assertion HARM prints (the text in its output and in its
   assertion dump) parses back with `<template check="1" exp="...">` and gives the same evaluation: `?:` in
   propositions (numeric and Boolean operands), `$past(...)` with hierarchical names (`a::b` and `a.b` both), and
   the case behind "top() on empty Stack" (found from the reproducer's statement).
2. **Check verdicts follow the reference rule.** Each VCD file is checked on its own: a window that crosses the end
   of a file (or a `--reset` cut) is pending, not failing, as in mining; pending attempts at the end of a file hold
   (weak) and are counted. x/z: the trace reader keeps, per variable and cycle, whether the sampled value had an x or
   z bit (today it reads them as 0); an attempt that would fail, and that reads an x/z value of one of the
   assertion's variables at or before its failing cycle, is `unknown`, not a failure. Verdict per (assertion, file):
   `fails` at the first failing attempt, else `unknown` if any attempt was unknown, else `vacuous` (no antecedent
   hit) or `holds`. Every cycle may start an attempt, cycle 0 and reset cycles included; no reset rule.
3. **Check-only mode, JSON, threads.** `--check-only` skips mining and qualification: the traces are read once,
   the `check="1"` templates (or a file of assertions, `--check-file <txt>`, one HARM-native assertion per line)
   are evaluated on every trace, threads over assertions (`--max-threads`). `--check-json <file>` writes, per
   assertion and per trace file: `holds` / `fails` / `unknown` / `vacuous`, the first failing cycle (in that
   file's cycles), the numbers of failing, unknown and pending attempts, and the antecedent hits; plus the assertion's text as parsed and its
   index in the input. The printed table stays for runs without `--check-json`.
4. **Kill matrix (`--fd`).** With `--check-only --fd <dir>`, the JSON also has, per assertion, its verdict on each
   faulty trace and `kills` (fails on that faulty trace and holds or is vacuous on every golden trace); an
   assertion that fails on golden kills nothing. Faulty traces are read one at a time (as H48's `--fd`).

Out of scope: a `harm_check` field in the portfolio's candidate provenance (a portfolio change; with item 1 the
printed text is already check-ready); x/z in mining (mining reads them as today); `disable iff` (no PIT candidate
has one); a reset-release option (trivergence does not need it).

## Tests (written first, committed failing)
| # | Test |
|---|---|
| T1 | Round trip: on the fixture designs, every assertion HARM mines (including harm-coi predicates with `?:` and templates with `$past`) parses back as a check template and has the same contingency table as when mined |
| T2 | Boundaries: two VCDs where an assertion with `##1` would fail only across the file boundary: the check verdict is `holds`; the same with `--reset` cuts; mining on the same traces keeps the assertion |
| T3 | x/z and the end of a file: a violation that reads an x value is `unknown`; a violation before the first x is still `fails`; an attempt pending at the end of a file leaves the verdict `holds` and is counted as pending; a violation at cycle 0 (reset active) is `fails` |
| T4 | JSON: schema (version, per-assertion and per-trace fields), first failing cycle in file-local cycles, vacuous vs holds, on a hand-built 3-trace case with known answers |
| T5 | Threads: `--max-threads 1` and `8` give identical JSON; `--check-file` and `check="1"` templates give identical JSON |
| T6 | Kill matrix: 2 golden + 3 faulty traces with known kills, including an assertion that fails on golden (kills nothing) |
| T7 | `--check-only` reads no mining configuration beyond the check templates and prints no mined assertions |

## Validation (not in ctest; trivergence's data stays on jupiter)
- The reproducer with `--check-only --check-json`: all 827 statements parse; on golden6 exactly the 7 statements
  of golden6-expected.json fail (the golden traces have no x/z: checked); time and speedup for 1 vs 8 threads, compared with 6
  single-file runs (35 s each, measured 2026-12-23 under load ~22).
- The lead's 20-mutant check (approval, 2026-12-23): on 20 B11-4 PIT mutants from jupiter's shards (fixed seed,
  among the mutants with at least one violation) plus golden, HARM `--check-only`'s failing assertions equal
  trivergence's violated statements (confirmed or unconfirmed) per mutant; report per mutant |ours|, |HARM|, the
  symmetric difference with the statements, and whether x/z was involved. Every difference is listed before HARM is
  used for anything scored.
- Mac and Linux ctest as in earlier milestones.

## Closing
- VALIDATION entry, PLAN.md row, H50 in the report's milestone table (PDF rebuilt).
- Plan approved by the lead through trivergence, 2026-12-23 ("approve H50 with the 20-mutant check"); sign-off the
  same way (the user's rule of 2026-10-24); the user told.
- `--no-ff` merges into `dev` and `main`, tag `v4.2.0` (new options), GitHub release with neutral notes. Docker
  image and the portfolio pin are separate decisions; trivergence rebuilds its own image when it chooses.
