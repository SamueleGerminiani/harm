# Validation log

One entry per completed milestone: commands, results, date, and anything checked by hand.

## H0: baseline and safety net (2026-10-05, macOS arm64, g++-13)

### Step 0: toolchain (D-010)
- Before: `build/harm --help` and `install/harm/bin/harm --help` aborted (`malloc: pointer being freed was not allocated`). Spot was linked to gcc-12 `libstdc++`, ANTLR and HARM to gcc-13 `libstdc++`, and Boost to `libc++`.
- `CC=gcc-13 CXX=g++-13 bash third_party/install_*.sh`. `otool -L` confirms Spot, Boost and ANTLR all link `/opt/homebrew/opt/gcc@13/lib/gcc/13/libstdc++.6.dylib`. `.harm_toolchain` records `g++-13 (Homebrew GCC 13.3.0) 13.3.0` for all three. CMake reports no toolchain warning.
- The old libraries were moved to the session scratchpad, not deleted; they can be discarded.
- **A5:** after a clean rebuild, the 35 pre-existing ctests pass, and `harm` actually runs. Note: on the old toolchain ctest had reported 35/35 passing while the example tests were aborting at load time (a re-run of `ex3` showed it), so those earlier results were not reliable.

### Step 1: set-mode baseline (commit `0a13dbd`)
- `tests/regression/update_baseline.sh build set` captures 17 cases from `examples/` with `--max-threads 1`.
- **Hand check against direct HARM runs (assertion tables printed to stdout):**
  - `ex3`: 1 assertion; matches.
  - `vendingMachine`: 2 assertions; matches.
  - `bl_master1k`: 4 assertions; matches. All four have score 1.00, so their order is decided by ties.
  - `csvCheck`: 0 assertions. This is a checking example and mines nothing, so its baseline is correctly empty. It only guards "still mines nothing".
- **Determinism before the fix:** 8 of 17 non-slow determinism tests failed: `fsm`, `paperRE`, `sub_platform1k`, `bl_master1h`, `bl_master1k`, `process`, `svaFunctions`, `bl_master1k_cut10`.

### Step 2: determinism fixes (D-001)
- **First round** (TLMiner collection, deduplication order, ranking tie-break): 17/17 non-slow tests pass. Two full runs including the slow cases gave 18/19: `sobel` failed, but only in `axc_faultCov.txt` (the `--find-min-subset` covering subset).
- **Investigation:** `sobel` varied even with `--max-threads 1`, so it was not a thread race. A temporary debug print (removed before commit) showed the faulty-trace list in a different order on each run: `main.cc` shuffled `--fd` VCD traces with `std::random_device`. The id-keyed fault-coverage maps were a second source.
- **Second round:**
  - sorted plus fixed-seed shuffle of `--fd` traces;
  - the fault loop follows the order of `selected`;
  - set-cover candidates sorted by assertion text, falling back to the id.

  The first attempt at the last item read `_originalAssertions` only. That broke `SetConvTest`, which fills `_aidToF` directly, and paal segfaulted on an empty problem. It was fixed with the fallback to the id, and the test passes.
- **Final results:**
  - `ctest -L determinism` (19 cases, including slow and the `--max-ass 10` cut cases): 19/19, twice after the second round of fixes, and once more after the set-cover fallback fix (19/19, 418 s).
  - `ctest -LE determinism`: 52/52 (unit, example and ordered-regression tests).

### Step 3: ordered baseline
- **Set comparison** against the step 1 baseline: identical for 16 of 17 cases.
  - `sobel`: `axc_ass.txt` has the identical set. `axc_faultCov.txt` has a different but equally minimal covering subset: 2 assertions, 38/38 faults covered in both.
  - The pre-fix subset was one random pick among equally minimal covers. The new subset had already appeared among the pre-fix random runs.
- **Ordered capture:** `tests/regression/update_baseline.sh build ordered`. Afterwards `ctest -L regression` passes 17/17.
- **Ordering rule checked by hand on `bl_master1k`:** four ties at 1.00 come out in ascending text order.

### Pending
- Linux run of `ctest -L regression` and `ctest -L determinism` on the Linux machine.

## H1: proposition and SVA language fixes (2026-10-05, macOS arm64, g++-13)

### Acceptance tests
They were written first and committed failing in `182b492`: 7 of 7 new tests failed before the implementation.

| Test | Result |
|---|---|
| A1 `PropositionLanguageTest` (literals, fill, concat/replication, ternary, `===`, print/parse round trip) | 9/9 pass |
| A2 `PropositionOracleTest` (iverilog oracle) | pass: 700 new-feature expressions × 32 rows, 0 parse errors, 0 mismatches; 300 existing-syntax expressions, 0 mismatches |
| A3 `.` alias and identifier boundaries (in `PropositionLanguageTest`) | pass |
| A4 `h1_invariant_needs_implication_for_dt` + invariants in A5 | pass |
| A5 `regression_h1_newops` | pass. The output matches the hand-derived expectation written before the implementation, byte for byte (7 assertions) |
| A6 `SvaOutputTest` (trivergence's M0 cases) | pass: 12/12 |
| A7 `h1_skip_invalid_props` | pass |
| A8 H0 regression | pass. Only `process` changed: re-captured, equal to the old output with the D-002 rewrites applied (checked as sets, 138 assertions). `edit` unchanged |

### Independent validation
- **Proposition semantics, iverilog oracle (A2).** iverilog 12.0 computes two columns:
  - the SV value;
  - HARM's documented model: comparisons are false with x/z operands (D-011).

  HARM matches the model everywhere. SV and the model differ on 337/700 new and 255/300 existing expressions (at least one row), which is the documented x/z gap. **Finding D-011, open.**
- **SVA printing, Verilator 5.034 replay** (`tests/oracle/verilator_replay.py`, ctest label `verilator`):

  | Case | Assertions | Checked as printed | Checked via `$past` encoding | Unsupported by Verilator | Lint errors | Failures | Controls fired |
  |---|---|---|---|---|---|---|---|
  | newops | 7 | 7 | 0 | 0 | 0 | 0 | all |
  | temporal2v | 653 | 64 | 194 | 395 (`until`, `s_eventually`) | 0 | 0 | all |
  | edit (example) | 3 | 0 | 3 | 0 | 0 | 0 | all |
  | ex3 (example) | 1 | 1 | 0 | 0 | 0 | 0 | all |

  - **What the replay does:** HARM's mined assertions are replayed on the same trace in Verilator. Each must never fail, and each negated control must fail at least once.
  - **The `$past` encoding:** Verilator 5.034 rejects any `##` in a property ("Unsupported: ## () cycle delay range expression"), so `b0 ##1 … |-> ##n q` is checked as the equivalent `cyc >= d && $past(b0, d) && … |-> q`. The encoding is written independently of HARM's printer.
  - **Sensitivity:** a hand mutation (`cnt >= 4'b110` → `4'b111`) was reported as failing at the expected cycle.

### Found and fixed during H1
- **F9:** variable substitution ignored identifier boundaries. Variables `x`, `a`, `b` corrupted literals such as `'b1x0` and `0xa`.
- **F10:** copying a bit selection swapped its bounds. Mined assertions with `r[7:4]` printed and evaluated `r[4:7]`. **This affects `main`.**
- **Grammar:** the semantic predicates dereferenced `LT(-1)`, which is null at the start of the input. They are now null-safe.
- **Edit rules and `--sva-assert`:** edit rules failed with `--sva-assert` on CSV traces, because the clock was not a trace variable. Edit rules now match the property without the `assert` wrapper.
- **Edit rules and D-002:** edit rules are matched against the pre-D-002 printing, so existing rules keep working.

### Determinism
`ctest -L determinism` after the last H1 change: 20/20 pass (416 s), including `h1_newops`, slow cases and the `--max-ass` cuts.

### Pending
- The Linux run of the regression, determinism and Verilator suites.

## H2: Z3 back end and proposition canonicalisation (2026-10-05, macOS arm64, g++-13)

### Build
- Z3 4.13.4 is built by `third_party/install_z3.sh` with g++-13. `otool -L` shows gcc-13 `libstdc++` only, and the `.harm_toolchain` record matches. CMake reports `Z3 4.13.4.0 found`.

### Acceptance tests
They were written first and committed failing in `e8237a9`, with the hand labels fixed from the evaluator's source code before any result existed.

| Test | Result |
|---|---|
| A2 hand-labelled pairs (56) | pass: every EQ proved, every NEQ not reported equivalent |
| A3 small variables (v1, v2, v3 = 6 bits; all 4^6 = 4,096 four-valued assignments; 960 pairs) | 765 equivalent by evaluation, **765 proved (none missed)**, **0 unsound**. All 195 "not equivalent" answers come with a counterexample that HARM's evaluator confirms |
| A3 wide variables (q4, r8, t13, u32; 20,000 random rows; 640 pairs) | **0 unsound.** 502 proved equivalent. 138 "not equivalent" answers, every counterexample confirmed by HARM's evaluator. These include 11 pairs that the random rows did not separate |
| A4 a timeout or unknown result is never "equivalent" | pass |
| A5 `h2_reduce_syntactic` / `h2_reduce_equiv` | pass. Both outputs match the hand-derived expectations (6 → 4 assertions; `!=` and `!==` kept apart) |
| A6 determinism with `--reduce equiv` | pass |
| All suites | `ctest -LE determinism`: 65/65 (including the Verilator replays). `ctest -L determinism`: 22/22 |

### Independent validation
- **HARM's evaluator as the oracle (A3), in both directions:**
  - no "equivalent" answer is refuted on any assignment;
  - every "not equivalent" answer has a counterexample that the evaluator confirms (333 in total);
  - for the 6-bit variables, every equivalent pair is proved, which shows the 4-valued encoding is exact there.
- **The USM-T cross-check** in the plan was **not run**. USM-T builds only on Linux. It is pending for the Linux machine, and it would only cover the bool/int subset, which A2 also covers.

### Semantics found while implementing (encoded exactly)
- HARM's `Logic` keeps hidden value bits above a value's width: the carry of `+`, the ones of `~`. Every operator masks or sign-extends at its own width.
- `~` turns z into x.
- A logic value used as a boolean tests only the value bits (x/z count as 0).
- Arithmetic with an x/z operand gives a 1-bit x.
- **Opaque atoms** (sound, incomplete): `/` and shifts (bad operands abort HARM); `$past`, `$stable`, `$rose`, `$fell`; strings; int types narrower than 64 bits; numeric conversions other than int→logic; consumers that depend on the run-time width of an arithmetic result.

### Pending
- The Linux run of all suites, and the USM-T cross-check.

## H4: COI contract and RTL fixture corpus (2026-10-05, macOS arm64, Verilator 5.034)

### Contract
- The schema `doc/schemas/coi.v1.json` (JSON Schema 2020-12) plus `tests/coi/check_coi.py`.
- **Change from the plan:** `depths` may be empty when `saturated` is true, for a source that reaches the target only through paths deeper than `max_depth`. Without this, such a source could not be listed and would look out of the cone.
- **A2:** 13 documents checked, 1 valid and 12 invalid. Each invalid one is rejected for its expected reason.

### Fixtures
`counter`, `arbiter`, `fsm`, `hier`, `structs`, `multipath`.
- The direct edges are written by hand from the RTL (`edges.txt`); the closure is mechanical (`closure.py`).
- **A1:** all 6 `expected_coi.json` are valid. Their names are exactly the signals HARM sees in the committed `trace.vcd` at the recorded `--vcd-ss` and `--vcd-r`, as reported by HARM itself through `--generate-config`.
- **A3:** fresh builds reproduce all 6 traces.

### Independent validation by simulation
- **HARM's sampling convention** (confirmed by measurement: HARM mines `G(a -> X q)` for `q <= a`). HARM takes the values in effect just before each rising edge. The reason: simulators dump VCD values from the end of the time step, after nonblocking assignments, while SVA concurrent assertions sample their values in the Preponed region, i.e. before the edge's updates. Sampling before the edge makes HARM see what an assertion would see in simulation. `perturb.py` samples the same way. A first version sampled just *after* the edge; every input-to-register depth then looked one cycle too short. The sampler was fixed and checked on that trace.
- **A4, non-influence:** 120 (source, excluded target) pairs checked across the 6 designs, **0 violations**. Only the parameters `N` and `W` can't be forced.
  - **Sensitivity:** in a copy of `multipath`, deleting the edge `z <- rb` (or the whole `z` entry) is caught: forcing `b` or `rb` changes `z`.
  - The script also checks visible signals that `coi.json` omits.
- **A5, depth evidence:** **102 of 105** claimed (source, target, depth) observed with one-cycle pulses (5 seeds × 4 pulse cycles × 2 values). The 3 not observed are structural paths whose effect can't, or rarely can, be excited, which a structural cone allows:
  - `fsm`, `finished <- go @1`: `go` only switches IDLE/RUN, and `finished` is 0 in both. The effect is impossible.
  - `counter`, `wrap <- cnt @3` and `wrap <- rst @3`: not excited by these pulses.

### Suites
- `ctest -L coi`: 25/25.
- `ctest -LE "determinism|coi"`: 65/65.

## H6: COI rank mode (2026-10-05, macOS arm64, g++-13)

### Acceptance tests
They were written first and committed failing in `c8abf51`.

| Test | Result |
|---|---|
| A1 leaf offsets, 16 formula shapes | pass |
| A2 COI metrics, 19 assertions on `multipath` + 5 on `counter` (saturated depths) + the trace-name check | pass. All expected values computed by hand from D-014, on cones validated by simulation in H4 |
| A3 configuration errors (no `<coi>`, `mode="filter"`, missing file, `version` ≠ 1) | pass |
| A4 end to end on `multipath` with `<sort exp="coiDepthFit"/>` | pass. HARM mines exactly the 7 hand-derived assertions, with the hand-computed `coiFrac`/`coiDepthFit`/`coiUnknown` in `--dump-assertion-info`. **One correction after implementation:** the hand-written ordered baseline had two equal-score lines in the wrong order (`XXr2` sorts before `Xr1`, since `X` < `r` in ASCII: the D-001 tie-break). Values and set unchanged |
| A5 no change without `<coi>` | pass: all H0–H4 regression and determinism tests unchanged |

### Suites
- `ctest -L determinism`: 23/23, including `h6_multipath_rank`.
- `ctest -L coi`: 25/25 (H4, unchanged).
- `ctest -LE "determinism|coi|verilator"`: 68/68 in 6 of 8 parallel runs (`-j6`); see below.

### Open finding: intermittent crash under parallel load (not yet explained)
- **What happens:** in 2 of 8 parallel runs (`ctest -j6`) after H6 was built, one test binary crashed with a segmentation fault. Once it was `PropositionOracleTest` (H1), once `Z3EquivalenceTest` (H2).
- **What has been ruled out:**
  - **Not reproducible in isolation:** 0 crashes in about 40 isolated runs, 25 of them under lldb, and 0 in 12 runs under lldb with the rest of the suite in parallel.
  - **No heap errors under Guard Malloc** (`libgmalloc`): page-guarded allocations, scribbled frees. Clean for `PropositionOracleTest`, `PropositionLanguageTest` and `Z3EquivalenceTest` (without the wide random test, for time).
  - **Not memory exhaustion:** peak resident memory is 112 MB and 181 MB on a 34 GB machine.
- **Not yet determined:** whether it predates H6. The binaries that crashed don't use H6 code, and earlier milestones ran parallel suites about 8 times without a crash, which is not enough to conclude either way.
- **Next step:** an AddressSanitizer and UndefinedBehaviorSanitizer build on the Linux machine. Homebrew g++-13 has no ASan on macOS. Until then, it's recorded here and in the H6 report, not hidden.

## H3: semantic redundancy reduction (2026-10-05, macOS arm64, g++-13)

### Acceptance tests
They were written first and committed failing in `60be5aa`.

| Test | Result |
|---|---|
| A1 hand-labelled pairs (`pairs.txt`, 37) | pass. **One pair changed after the first run:** `G(a -> b U c)` doesn't parse, because HARM's temporal grammar has no strong until. It was replaced by `G(a -> F b)` vs `G(a -> b)`, same label `SKIPPED` (not safety). Its label and the 36 others are unchanged |
| A2 bounded oracle, 310 generated pairs, every boolean trace of 3 atoms up to length 6, judged by **HARM's own evaluator** | pass: 239 implications claimed, 10 skipped (liveness), **0 unsound**. The first implementation (Spot over infinite words only, as D-004 was approved) had **1 unsound claim**: `G({b ##2 !a} \|-> X (b && !b))` ⇒ `G({b ##2 !a} \|-> (b && !b))`, refuted on a 3-cycle trace. That led to the D-004 amendment (see DECISIONS, H3_PLAN F5) |
| A2, second set: 200 pairs in mined shapes (`gen_mined_pairs.py`: SERE `&&`/`&` antecedents, `##1`/`##2` sequences, `\|=>`, `W`, `R`) | pass: 152 claimed, 1 skipped, **0 unsound**; 75 pairs contain SERE conjunction nodes. **Added after implementation:** A3 showed that mined antecedents (`{a && b}`) are SERE conjunctions, which the first set never produced and the first model rejected. The test is answer-agnostic (it checks claims against HARM's evaluator), but its thresholds were set after a first run: "> 100 pairs with SERE conjunctions" was lowered to "> 50", because `{a && b}` often parses as one boolean leaf |
| A3 `--reduce implies` on `reduce.csv`/`reduce.xml`: hand-derived output and `--dump-implications` | pass: the three conjunction variants are dropped, with exactly the hand-derived kept assertions |
| A4 determinism of A3 | pass |
| A5 without `--reduce implies`, baselines byte-identical | pass: all regression and determinism tests unchanged |

### Not part of the acceptance tests, also checked
- **`--keep weaker` and `--keep ranked` on A3:** checked by hand.
  - `weaker` keeps the three conjunctions and drops `G(a -> c)` and `G(d -> c)`.
  - `ranked` keeps the two frequency-0.5 assertions.
- **Error paths:** `--keep` or `--dump-implications` without `--reduce implies` is an error.
- **Synthetic ground truth** (`s6 = X(s0 || s1)`, `s7 = s2 && s3 || s4`, 8 signals, 400 cycles, 6 templates): 116 mined assertions, of which 112 are dropped. The 4 kept are exactly the planted relations:
  - `G(s0 -> X s6)`;
  - `G(s1 -> X s6)`;
  - `G(s4 -> s7)`;
  - `G({s2 && s3} -> s7)`.

  12 sampled records of the dump were checked by hand.

### Performance (acceptance item 5)

| Case | Assertions | Pairs checked | Reduction time | Total, `implies` / `syntactic` |
|---|---|---|---|---|
| `bl_master1k` (no `--min-frank`) | 31 | 332 | 0.04 s | 14.96 s / 15.05 s (×1.0; mining dominates) |
| `camellia` | 3 | 0 | 0 s | 0.11 s / 0.10 s |
| synthetic (above) | 116 | 5,439 | 0.06 s | 0.23 s / 0.16 s (×1.4, including Z3 canonicalisation) |

- **`camellia` found two problems:**
  - **The example's `camellia.xml` is not valid XML** (raw `&`), so rapidxml mangles the templates, and its propositions lack the `camallia_u::` scope that `--vcd-r 1` gives. This happens before any H3 code runs; the measurement used a fixed copy. Not fixed in the repository (out of scope); to be raised separately.
  - **A real H3 performance bug.** Its assertions span 25 cycles (`X[23]`). Spot's infinite-word automaton for `G(a -> X^k b)` needs about 2^k states, and the first finite-trace model tracked all pending instances of both assertions, which is exponential as well. `--reduce implies` ran for over 10 minutes before being stopped. The fixes:
    - assertions spanning more than `maxImplicationDepth` = 10 cycles are never reduced;
    - the finite-trace search follows one chosen instance of the dropped assertion, not all of them;
    - the search gives up after 20,000 states, which means "not proved", so both assertions are kept.

    All three only remove claims. A1 and both A2 sets were rerun after these changes and are unchanged: 239 and 152 claims, 0 unsound.

### Suites
- `ctest -j6 -LE slow`: 100/100, both before and after the performance fixes (2 runs; no intermittent crash this time).
- Regression test for the `camellia` bug: `ImplicationTest.deepAssertionsAreSkippedQuickly`. A 24-cycle pair is `SKIPPED` in 0.14 s, and a 10-cycle pair is still decided.

### Still pending
- Cross-check with USM-T's `semantic_equivalence`: needs Linux.

## H1c: end-of-trace semantics, `--trace-end sva` (2026-10-05, macOS arm64, g++-13)

### Acceptance tests
They were written first and committed failing in `e11f05c`. The SVA printer fix that A2 needed is in `2427893`.

| Test | Result |
|---|---|
| A1 hand-derived verdicts: 33 cases × 2 modes (`F`, `X`, `!X`, `W`, `!(W)`, nesting, `\|=>`, sequences) | pass. Before the implementation, every `harm`-mode verdict already matched, and exactly the 11 expected `sva` cases failed |
| A2 **independent oracle** (`tests/oracle/sva_finite_semantics.py`): written from IEEE 1800 Annex F / the truncated-path semantics, it parses HARM's printed SVA with the standard's precedence. 297 generated assertions × 4,680 traces (3 atoms, lengths 1–4) × 2 modes | pass, **0 disagreements** in both modes. 3 of the 300 generated formulas cannot be evaluated by HARM at all (see the open finding below) |
| A3 `process` with `--trace-end sva`: expected output = the baseline filtered by the oracle (not by HARM), 138 → 76 assertions | pass, identical. Two of the 62 drops were checked by hand on the CSV traces: `case9` ends with `Assess_Loan_Risk`, so `not nexttime …` and `s_eventually Assess_Eligibility` fail there |
| A4 H3 oracles with `--trace-end sva`, both sets | pass, 0 unsound (239 and 152 claims) |
| A4, added after its first run: 150 strong/weak twin pairs (`!X p` vs `X !p`, `!(p W q)` vs its weak form) in both modes, plus 4 hand labels | pass, 0 unsound in both modes (96 claims in `sva` mode). **Why added:** in the original sets, the only strong operator was `F`, which D-004 skips, so the claims were identical in both modes and didn't test the new model. **One hand label corrected after the run:** `!(b W c)` is a strong until, not syntactic safety, so D-004 skips it in both modes (I had labelled it `A_IMPLIES_B` in `sva` mode). The `!X` labels were right: equivalent in `harm` mode, `A_IMPLIES_B` in `sva` mode |
| A5 without the option: all baselines byte-identical | pass |

### Findings while writing the tests
- **F-a. SVA printer precedence bug, fixed.** HARM printed SVA with its own LTL precedence. So `(b W c) && X X F b` came out as `b until c and nexttime nexttime s_eventually b`, which SystemVerilog parses as `b until (c and …)`.
  - The fix adds brackets only, and only in SVA output. Every existing baseline is unchanged.
  - Regression test: `EndOfTraceTest.svaPrecedence`, 6 cases.
  - H1's Verilator replay could not see it, because its templates never combine `and`/`or` with `until` or `s_eventually`.
  - **One existing unit expectation was wrong and is corrected.** `svaParserPrinterTests.parse_print7`, written in H1 for D-002, expected `G(b_0 -> Fb_1 W b_2)` to print as `b_0 |-> s_eventually b_1 until b_2`. In SystemVerilog that means `s_eventually (b_1 until b_2)`, so it encoded the bug. It now expects `(s_eventually b_1) until b_2`.
- **F-b.** Spot 2.9.7's `from_ltlf` reads `X` as **weak** (`X b` becomes `X(!alive | b)`). My earlier note, which assumed strong, was wrong. A first implementation built on it failed A1 on every `nexttime` case and was corrected.
- **Open finding (predates H1c, not fixed):** HARM cannot evaluate some formulas that its grammar accepts.
  - Spot gives a non-deterministic automaton for `F X X (a W c)`.
  - Spot gives transition-based acceptance for some `W` nested in `W` (e.g. `(F a W b) W a`), and `buildAutomatonFromSpot` throws on it (`state_is_accepting()`).

  None of HARM's shipped templates have these shapes. To be raised as a separate issue.

### Not available here
- A commercial simulator check (Questa/VCS) of `s_eventually` and `not nexttime` at the end of a simulation. Verilator 5.034 rejects `s_eventually` as unsupported, and Icarus has no concurrent assertions. A2 relies on the standard's semantics instead.

### Suites
- `ctest -j6 -LE slow`: 104 tests. 103 passed on the first run; the one failure was `parse_print7` (above), and it passes after the correction.

### Performance
`--trace-end sva` costs one linear pass over the instances still pending at the end of each trace. `process`: 0.09 s in both modes. `bl_master1k`: 14.84 s vs 14.90 s.

## H7: COI filter mode (2026-10-05, macOS arm64, g++-13)

### Acceptance tests
They were written first and committed failing in `2838651`, after the permutation fix `9678656` (see the findings below).

| Test | Result |
|---|---|
| A1 per-consequent oracle (H7_PLAN F3) on 5 fixtures: the union of rank runs on configurations restricted by `tests/coi/restrict_config.py` (cones read from `coi.json` in Python) equals filter output | pass, exactly: counter 11 = 11, arbiter 45 = 45, fsm 46 = 46, multipath 28 = 28, structs 19 = 19 |
| A2 no out-of-cone antecedent; `coiFrac` = 1 | pass, 0 violations |
| A3 plain templates: filter = rank post-filtered with `coiFrac == 1` | pass on all 5, e.g. multipath 12 of 87 |
| A4 `CoiInfo::inCone`, 12 hand cases | pass |
| A5 determinism (`h7_multipath_filter`); the warning printed exactly once; baselines unchanged | pass |

### Mutation test of the oracle (not in the plan, done to check that A1–A3 can fail)
| Planted bug | Caught by |
|---|---|
| M1: decision-tree candidates not pruned | 4 of 5 fixtures, by A1 and A2 (`structs` doesn't separate it) |
| M2: "any variable in the cone" instead of "every variable" | **at first, no fixture.** All configuration propositions had one variable, so the two rules agreed. After adding two multi-variable propositions per configuration: 4 of 5, by A1 and A2. A3 cannot catch it, because both of its sides use HARM's rule; A1's independent rule does |

The multi-variable propositions were added to the test inputs after the first run, for this reason. Each configuration's comment says so.

### Search-space reduction (A6)
| Fixture | Permutations | Decision-tree candidates (summed over consequents) | Assertions, filter / rank | Mining time, filter / rank |
|---|---|---|---|---|
| counter | 259 → 84 | 98 → 40 | 11 / 61 | 0.007 s / 0.022 s |
| arbiter | 368 → 192 | 128 → 64 | 45 / 74 | 0.017 s / 0.031 s |
| fsm | 504 → 138 | 162 → 60 | 46 / 126 | 0.015 s / 0.043 s |
| multipath | 504 → 50 | 162 → 24 | 28 / 129 | 0.005 s / 0.041 s |
| structs | 504 → 53 | 162 → 20 | 19 / 82 | 0.005 s / 0.039 s |

The fixtures are small, so the times only show the trend. There is no `coi.json` for larger designs until H5.

### Findings
- **F-a (bug that predates H7, fixed in `9678656`): HARM hung when a template had more placeholders of one kind than propositions in the domain**, e.g. `G(P0 && P1 -> X P2)` with one antecedent proposition.
  - `computeBinomialCoefficient(n, k)` with `k > n` recursed in exponential time, and then an empty permutation list crashed `genPermutations`.
  - Now such a template has no permutations. Regression case: `h7_small_domain`, with its output derived by hand.
- **F-b (predates H7, not fixed):** HARM cannot load the `hier` fixture's trace, because it contains a signal named `W`, which is reserved (weak until). So `hier` is not in H7's tests. H4 and H6 only ever checked it in Python. To be raised with the other grammar issues.
- **Test change (H6):** `h6_error_coi_filter` expected "not supported before H7". It became `h6_error_coi_mode` (an unknown mode is rejected).

### Suites
- `ctest -j6 -LE slow`: 113/113 on the final code.

## H5: `harm-coi` generator (2026-10-06, macOS arm64, Python 3.12, pyslang 12.0.0)

### H5a spike and D-006
Results in `H5_PLAN.md`, section "H5a results"; code in `doc/plan/h5a_spike/`.
- **pyslang:** the throwaway extractor reproduced all 6 fixtures exactly.
- **yosys + yosys-slang:**
  - yosys-slang is now "sv-elab", and Homebrew's yosys 0.51 is too old for it;
  - with the OSS CAD Suite's yosys 0.69 it works, but it loses struct fields and parameters.
- **D-006 = pyslang**, decided by the user.

### Acceptance tests
Written first and committed failing in `e43c091`, against a stub that raised `NotImplementedError`. Implemented in `c3f11eb`.

| Test | Result |
|---|---|
| A1 `coi.json` = hand-written `expected_coi.json` (order-insensitive, `meta.generator` aside), and `check_coi.py` accepts it against the trace with HARM | pass, 6/6 exact (`hier` included: `check_coi.py` reads its names from the VCD) |
| A2 direct edges (`--edges`) = hand-written `edges.txt` | pass, 6/6 exact |
| A3 `perturb.py influence` on the generator's output | pass, 6/6 fixtures (for these it equals the H4 check, since the output is identical) and the new `constructs` design: 606 pairs |
| A4 constructs, hand-written edges (pytest) | pass, 22/22. 16 were committed failing with the other tests: the planned constructs plus async reset, `for` loop, struct/trace naming and error cases. One of their expectations was changed (F2). 6 were added during implementation: `case` completeness, falling-edge register, another clock, interface through a modport port (F3), several clocks, process-local temporary |
| A5 Linux | **pending**, like the other Linux checks |

### Independent validation
- **yosys cross-check** (`tests/coi/xcheck_yosys.py`, yosys 0.69 from OSS CAD Suite):
  - bit-level reachability after `proc; flatten; techmap`, aliases resolved;
  - **0 unsound on all 7 designs**. One over-approximation is reported: `constructs` `rp <- rp`, the hold of a partially written register (`rp[0] <= a` keeps bits that are in fact never driven).
  - **Its own mutation test:** removing one true edge from harm-coi's output was caught in 3 of 4 cases. The miss, counter `wrap <- en @0`, keeps the signal-level reachability through `cnt`, and only depths can show it (A1/A2).
- **Simulation on the new design `tests/input/h5/constructs/`** (testbench, trace; the A4 constructs in one design):
  - `perturb.py reproduce` and `influence` pass;
  - `perturb.py depths` (report only): 50 of 53 claimed (source, target, depth) observed. Not observed: `rp <- a @2`, `rp <- a @3`, both through the over-approximate hold above, and `r <- c @3`.

### Mutation test of the oracles (bugs planted in harm-coi, each oracle run on its own)
| Planted bug | A4 | A1/A2 (6 fixtures) | A3 simulation (7) | yosys (7) |
|---|---|---|---|---|
| M1: no control dependencies | caught | counter, arbiter, fsm, structs | counter, arbiter, fsm, structs, constructs | counter, arbiter, fsm, structs, constructs |
| M2: a register not assigned on every path does not hold | caught | arbiter, structs | — | — |
| M3: no `y <- t @0` for a once-assigned visible signal | caught | — | constructs | constructs |
| M4: register delay 0 instead of 1 | caught | all 6 | — | — |
| M5: output port connections ignored | caught | hier | hier, constructs (\*) | — (\*\*) |
| M6: asynchronous reset without depth 0 | caught | — | — | — |

- **What only one family can see:**
  - the simulation and yosys checks cannot see self-dependencies (M2) or depths (M4, M6): they are signal-level checks of non-influence;
  - A1/A2 cannot see constructs that are not in the fixtures (M3).
  - A4 caught all six.
- \* run before the oracle change in F4c, which counted unknown signals as having an empty cone.
- \*\* **The safety net worked:** with M5, slang still reports drivers for the signals the walk missed. They became `unknown`, so harm-coi claimed nothing wrong, and yosys had nothing to refute.

### Findings
- **F1 (spike):** the front-end comparison is in `H5_PLAN.md`. Practical consequences:
  - pyslang needs Python ≥ 3.11 (macOS' system Python 3.9 has no wheel);
  - Homebrew's yosys 0.51 cannot run the cross-check; it is skipped with a message.
- **F2, test change after the first implementation: A4 "blocking temporary".**
  - **The case:** `logic t; always_comb begin t = a & b; y = t | k; end`, where `t` is a module-level signal.
  - **First expectation:** `y <- a, b, k`, "not t".
  - **Found by:** the yosys cross-check on `constructs` (`y_tmp` reaches `t`). The simulation oracle agrees: forcing `t` changes `y`.
  - **Why the old expectation was wrong:** filter mode would have pruned the genuine assertion `G(t -> y)`.
  - **Expectation now:** `y <- a, b, k, t`, with `t` at depth 0. A new test keeps the old expectation for a process-local `t`, which is substituted.
  - **What changes:** only harm-coi's direct edges. The cones are the same, because the closure through `t` gives `a` and `b` at depth 0 anyway. HARM is not changed.
- **F3, test change: A4 "interface through modport port"**, added during implementation. It gained `target u::clk` after the decision that a visible alias of the clock is a target with no sources (D-019). `check_coi.py` requires every visible name to be a target or unknown.
- **F4, oracle changes in `tests/coi/perturb.py`** (H4's simulation check):
  - (a) `--coi <file>`, so that it can check generator output. The default is unchanged.
  - (b) a pair whose two names share a VCD identifier (one net in the simulator) is not checked, and the clock's net is never forced. Both are printed. **On the H4 fixtures this drops 2 pairs** (`hier` dout/g[2]::w, `multipath` z/rb), which passed before.
  - (c) unknown signals are still forced as sources, but are not checked as targets: `unknown` makes no claim. This has no effect on the H4 fixtures, which have no unknowns.
- **F5, conservative choices recorded in D-019:**
  - a `unique`/`priority` `case` is not trusted to be complete;
  - registers on another clock, latches, `inout`, tasks and the like are `unknown`;
  - a target that reaches an unknown is unknown.
- **F6:** `check_coi.py` needs `jsonschema`, so the harm-coi test extras include it.

### Suites
- `ctest -j6` (all labels, slow included), on the final code: **162/162**, 31 min.
  - The regression baselines are unchanged; H5 does not touch HARM's C++.
  - The suite includes the 23 H5 tests: `h5_unit`, `h5_generator_*` ×7, `h5_influence_*` ×7, `h5_xcheck_yosys_*` ×7 and `h5_reproduce_constructs`.
- **The yosys cross-check ran with OSS CAD Suite's yosys** (`-DHARM_COI_YOSYS=…`). Without a yosys that has `read_slang`, those 7 tests are skipped with a message.
- **Linux: pending** (A5).

## H8: depth-aware COI filter (2026-10-06, macOS arm64, g++-13)

### Acceptance tests
Written first and committed failing in `7b52d80`, against stubs. Implemented in `a23ec43`; tests strengthened after the mutation test in `22f7edf` (see "Test changes").

| Test | Result |
|---|---|
| A1 `CoiDepthTest`: D-007 table (12 template shapes), `insertionIndex`, D-020 `fits` (13 hand cases × 3 modes on `multipath`, 7 checks on `counter`), `->` offsets (F6) | pass. The expectations were written before the implementation; none changed |
| A2 plain templates: filter (`exact`/`bounded`) = rank post-filtered by the Python D-020 rule on the printed text; for `exact`, HARM's `coiDepthFit == 1` selects the same set | pass, 6 designs × 2 modes |
| A3 single-index decision trees: filter = union of per-(consequent, template) restricted rank runs | pass, 6 × 2 (e.g. multipath `exact` 9 = 9 from 8 runs) |
| A4 soundness on every template, multi-index trees included, offsets parsed from the text | pass, 0 violations on 6 × 2 |
| A5 errors (`depth` with rank mode, unknown value); `determinism_h8_multipath_exact`; H7 tests and all baselines unchanged | pass |
| A6 report | below |

### A6: search space and output (filter mode)
| Design | Assertions: `any` / `bounded` / `exact` | Permutations, `exact` (`any`) | (candidate, index) pairs, `exact` |
|---|---|---|---|
| counter | 24 / 21 / 13 | 721 → 214 (225) | 332 → 277 |
| arbiter | 76 / 72 / 51 | 1032 → 513 (536) | 544 → 401 |
| fsm | 83 / 75 / 58 | 1422 → 353 (375) | 495 → 385 |
| multipath | 55 / 41 / 37 | 1422 → 63 (129) | 120 → 59 |
| structs | 34 / 30 / 25 | 1422 → 85 (140) | 118 → 65 |
| constructs (H5) | 16 / 12 / 11 | 3156 → 96 (182) | 191 → 111 |

- **Output:** `exact` removes 26–46% of filter mode's output, `bounded` 5–25%.
- **Mining times** are about 0.12 s everywhere: the fixtures are too small to show a difference.
- **No `bl_master`:** it has no RTL (F5 of the plan).
- **Why `bounded` changes less on `counter`, `arbiter` and `fsm`:** their cones are saturated (register feedback), so what `bounded` prunes there is mostly items after the consequent (`d < 0`, `->` templates).

### D-007, checked by hand
On mined `counter` assertions, one or more per operator and implication, the distance of each tree item was counted by hand from the printed formula and compared with the table. All agree; the cases are listed in D-007.

### Mutation test of the oracles (bugs planted in HARM, after `22f7edf`)
| Planted bug | Caught by |
|---|---|
| M1: distance off by one in `fits` | A1, H6's `CoiMetricsTest` and `h6_assertion_info`, all 12 H8 checks |
| M2: `\|=>` treated as `\|->` in `leafOffsets` | A1, `CoiMetricsTest`, 7 H8 checks |
| M3: `->` anchored at the end of the antecedent (F6 reverted) | A1, 11 H8 checks |
| M4: `bounded` and `exact` swapped | A1, `CoiMetricsTest`, 11 H8 checks |
| M5: saturation dropped from `exact` | A1, `CoiMetricsTest`, `h8_depth_fsm_exact` |
| M6: the tree's index ignored (every index checked as index 0) | 11 H8 checks (not A1: it does not run the tree) |

- **The first run, before `22f7edf`, showed gaps:**
  - M2 and M5 were caught only by the gtests;
  - no fixture had a plain `|=>` template or a distance beyond `max_depth`;
  - A2 `exact` compared with HARM's own `coiDepthFit`, which shares the mutated code.
- **The fix:** two templates in every configuration, and A2 against the Python rule as well. M2 is then caught by 7 fixture checks and M5 by one.

### Findings
- **F6 (fixed): `leafOffsets` anchored the consequent of `->` at the end of a multi-cycle antecedent.**
  - **Effect before the fix:** `coiDepthFit` (H6) was wrong for those templates. HARM evaluates them from the start: mining `G({a ##1 b} -> X c)` finds `c` one cycle after `a`.
  - **The fix** changes rank-mode `coiDepthFit` only for `->` with a multi-cycle antecedent. No baseline or H6 test has such a template, and none changed. H3's depth cutoff uses the same offsets; H3's tests are unchanged.
- **F7 (fixed in H1d, D-021): `--sva` printed `G({s} -> X c)` as `s |=> c`.**
  - The printed SVA anchors `c` at the end of `s`, which is not what HARM mined. A start-anchored translation is `(s) implies nexttime c`.
  - It affects only `->` templates with multi-cycle antecedents. No example or trivergence template uses them, but the trivergence hand-off mentions it.
- **F8 (fixed in H1d, D-021): HARM's Spot-LTL printer wrote `X(en && wrap)` as `Xen && wrap`,** which Spot reads as `(X en) && wrap` (`ltlfilt -p` gives `(wrap) & (X(en))`). The bug is in HARM's printer, not in Spot.
  - It affects only the Spot-LTL text: the default output and the dump.
  - The SVA output is correct (`|=> en && wrap`), and so is H3's reducer, which writes every Boolean connective in parentheses (`skeleton`).
- **Spot's own check of F6 and F7** (`third_party/spot/bin/ltlfilt --equivalent-to`, added after review questions):

  | Formula | Compared with | Spot |
  |---|---|---|
  | `G({a;b} -> X c)` | `G(a && X b -> X c)` | equivalent: `->` starts the consequent with the antecedent (F6) |
  | `G({a;b} []=> c)` (`\|=>`) | `G(a && X b -> X X c)` | equivalent: `\|=>` starts it after the end |
  | `G({a;b} -> X c)` | `G({a;b} []=> c)` | **not equivalent** (F7) |
  | `G({a} -> X c)` | `G({a} []=> c)` | equivalent: F7 needs an antecedent longer than one cycle |
- **F7 on a trace:** `a` at `t`; `b` and `c1` at `t+1`; `c2` at `t+2`.
  - HARM mines `G({a ##1 b} -> X c1)` and `G({a ##1 b} |-> X c2)`.
  - `--sva` prints them as `a ##1 b |=> c1` and `a ##1 b |=> c2`. `c1` and `c2` are never true together, so these cannot both hold; in SVA the first is false.
  - Verilator's replay (H1) reports both as unsupported (multi-cycle sequences), so it could not catch this.
- **Test changes after the first implementation run:**
  - **A4 parses the Spot-LTL text instead of the SVA** (F7). With SVA it flagged `r1 ##1 !a |=> y`, which HARM had mined as `{r1 ##1 !a} -> X y`, a correct `exact` result.
  - **The A4 parser fixes:**
    - a leading `X` applies to the rest of the operand (F8);
    - `:` (fusion) no longer matches inside `bus::valid`. Before the fix, scoped names were split into unknown "signals", so `structs` and `constructs` were checked too leniently. The strengthened A2 exposed it.
  - **After the mutation test:** the two templates and the A2 change described above.
  - No expected value of A1 changed. A2/A3 compare HARM runs, so they have no hand-written expected values.

### Suites
- `ctest -j6` (all labels): **178/178**, 31 min. Baselines byte-identical.
- **After merging `dev` (H1d) into the H8 branch:** `ctest -j6` gives **180/180**. H8's depth checks pass with H1d's Spot printing (`X(...)`), which the A4 parser reads with the same rule.
- **Linux: pending.**

## H1d: printing fixes F7 and F8 (2026-10-06, macOS arm64, g++-13)
Requested by the user after H8's findings. Tests written first and committed failing in `447807d`.

| Test | Result |
|---|---|
| A1 `PrintingTest`, hand-written texts | pass: 8 F7 cases, 3 F8 cases, 9 unchanged cases. Before the fix, all 11 F7/F8 cases failed with the old texts and all unchanged ones passed |
| A2 `h1d_spot_equivalence` (Spot `ltlfilt`) | pass: 6 F7 meanings equivalent to HARM's formulas; 3 F8 texts parse as intended. Every control fails as it should: the old SVA meanings are not equivalent, and the old Spot texts parse differently |
| A3 baselines | 1 changed, `sub_platform1k` (see below); all others byte-identical |

- **The baseline change:**
  - 46 of 91 assertions change, from `|-> X<a && b>` to `|-> X(<a && b>)`.
  - Rewriting the old baseline that way gives the new one exactly: same assertions, same order. So nothing else changed.
  - Recaptured with `HARM_REGRESSION_CAPTURE=ordered`, as part of the requested fix.
- **Edit rules:** they match against the legacy SVA printing (D-002). The F7 change does not apply to it, and F8 only touches Spot text, so existing `<edit>` rules are unaffected. `EditTest` and the `edit` example pass.
- **Also found:** before the fix, a property antecedent printed invalid SVA: `G(a && X b -> X c)` gave `a and nexttime b |=> c`, and `|=>` needs a sequence on its left. It is now `(a and nexttime b) implies nexttime c`.
- **Suites:** `ctest -j6`: **164/164**, 31 min. Linux: pending.

## H9: out-of-cone report (2026-10-06, macOS arm64, g++-13)
Tests written first and committed failing in `e574590` (all 12 failed: the option did not exist). Implemented in `ddddff6`.

| Test | Result |
|---|---|
| A1 hand-written reports, `multipath` (9 propositions, 2 origins) and `structs` (scoped names, a numeric with origin) | pass: 60 and 70 out-of-cone pairs, equal on texts, origins, `numeric`, `outside`, `coneUnknown` |
| A2 unknown signals, `constructs` with a `coi.json` lacking the target `t` (and `unnamedblk1::i` listed unknown) | pass: 6 out-of-cone pairs; the unknown entries and the three `coneUnknown` consequents as written by hand; `t && a` against `k` is out (its known `a` settles it) |
| A3 cross-check with the rule recomputed in Python, on H7's 5 configurations and H8's `constructs` | pass: 24–117 pairs per configuration |
| A4 mining output with and without the option (`multipath` rank, H7 `multipath` filter); a context without `<coi>` | pass: identical outputs; `"coi": null` and the note printed |

- **Hand values vs. the Python rule:** before any implementation, the hand-written expected reports were compared with `check_coi_report.py`'s own computation. They agreed on all three designs.
- **Mutation test** (bugs planted in HARM's report):

  | Planted bug | Caught by |
  |---|---|
  | "any variable in the cone" instead of "every variable" | 6 tests (A1 ×2, A3 ×4) |
  | unknown variables counted as out | A2 (`h9_expected_constructs`) |
  | a proposition paired with itself | 9 tests |
  | origins dropped | A1 ×2 |

  A3's configurations have no origins and no unknown propositions, so only A1/A2 catch those two bugs.
- **Test change:** `structs.xml` declared its numeric with `loc="dt"`, which HARM expands into propositions at load. It was corrected to `loc="[dt]"` (a numeric candidate, as intended) before the first implementation run. The expected report did not change.
- **Suites:** `ctest -j6` gives **192/192**, 31 min. Baselines byte-identical. Linux: pending.

## H10: RTL predicate harvesting (2026-10-06, macOS arm64, Python 3.12, pyslang 12.0.0)
Tests written first and committed failing in `60f3f10` (15 of 15 failed: `--predicates` did not exist). Implemented in `7c54f99`.

| Test | Result |
|---|---|
| A1 hand-labelled predicates (`expr` → `targets`), 6 H4 fixtures + `constructs` | pass, all equal on the first full run: counter 4, arbiter 6, fsm 6, structs 1, constructs 9, multipath 0, hier 0 (its `generate if` is not harvested) |
| A2 HARM loads the emitted configuration on each fixture's trace and mines, without `--skip-invalid-props` | pass on the 5 fixtures with predicates; `multipath` and `hier` have nothing to load |
| A3 translation unit tests (pytest) | pass, 13: enum, parameter, constant on the left, `'0`, `!=`/`<`, 1-bit comparisons, bit select, async reset value, compound condition and atoms, case labels, struct field and interface, invisible signal dropped, elaboration-time `if` and loop variable, the reset rule on a non-reset condition |
| A4 `coi.json` with predicates passes `check_coi.py` | pass on all 7 |

- **Z3 duplicates** (`CoiPredicateTest`, HARM's H2 canonicaliser on the labelled predicates): every label parses as a HARM proposition, with 0 duplicates (counter 4/4 classes, arbiter 6/6, fsm 6/6, structs 1/1, constructs 9/9).
- **Trace sanity** (report): no harvested predicate is constant on its fixture's trace (0 of 26). A planted constant, `cnt == 4'd15` on `counter`, is flagged, so the check works.
- **Mutation test** (bugs planted in `predicates.py`):

  | Planted bug | Caught by |
  |---|---|
  | enum value off by one | A1 `fsm`, A3 |
  | an invisible signal kept (named by its path) | A3 only: no fixture has a condition on an invisible signal |
  | literal width + 1 | A1 counter, arbiter, fsm, constructs; A3 |
  | reset-value rule removed | A1 counter, arbiter, constructs; A3 |

  A2 catches none of these, as expected: wrong values still parse.
- **Test adjustments before the first implementation run:**
  - two A3 tests switched to non-constant assignments, and one test added for the reset rule's side effect;
  - A2 skips HARM when nothing is harvested.
- **Suites:** `ctest -j6` gives **207/207**, 32 min. Baselines byte-identical. Linux: pending.

## H1b: x/z semantics, documented (D-011 option a, 2026-10-06)
- **The user's decision:** document the difference with SystemVerilog instead of adding an SV-semantics option. In HARM a proposition is true or false and complementary to its negation, which SV's three-valued evaluation would break. The plan for the option (D-024) is withdrawn.
- **`h1b_x_semantics`** (regression): 23 propositions on a 2-row trace with x values (`tests/input/h1b`).
  - HARM's value of each is pinned; pass.
  - The documented SystemVerilog value of each was checked with iverilog 12.0 (`!(!(e))` on the same values): 23/23 agree. HARM differs from SV on 9 of them, in both directions, as the README table says.
- **Sources for the SV values:** IEEE 1800-2017 §11.4.4, §11.4.5, §11.4.7, §16.6 (the user's copy), and §12.4 for values used as conditions ("tested for being zero"); iverilog agrees (`if`/`assert` on `4'b01x0` pass, on `4'b00x0` fail).
- **Correction:** D-011 and TRIVERGENCE_IMPACT had called x/z "the likely root cause" of trivergence M0 #33. M0 attributes #33 to inout sampling (#24); the text now says "may explain".
- **No change to HARM's code;** the default and every baseline are unchanged.

## H3b: atom-implication premises (2026-10-06, macOS arm64, g++-13)
Tests written first and committed failing in `e87b42b` (API stubs). Implemented in `6217c07`, sped up in `e9e311f`.

| Test | Result |
|---|---|
| A1 H3's 49 hand-labelled pairs (37 evaluated) with `--atom-premises`: only `G(cnt > 9 -> b)` / `G(cnt > 8 -> b)` changes, to `B_IMPLIES_A` | pass |
| A2 20 new hand-labelled pairs (`tests/input/h3b/pairs.txt`): ranges, FSM exclusions, `X`/`\|=>`/`##2`/decision-tree shapes, x/z-sensitive pairs, pairs facts do not help | pass, 20/20; 14 of them are labelled differently without premises (the other 6: one H2 equivalence and five `NONE`) |
| A2 oracle: every claim checked on 2,000 random traces per pair, in which `cnt` and `st` take x/z bits, with HARM's evaluator | pass, 0 unsound |
| A3 facts between atoms (Z3), hand-labelled: ranges, bit selects, `!=` vs `!(==)` under x/z, exclusion, signed, a factoring query with a 1 ms timeout (no fact) | pass, 13 |
| A4 without the option: H3's tests, dumps and all baselines unchanged; `--atom-premises` without `--reduce implies` is an error | pass |
| A5 the cap: with no queries allowed, every claim is H3's own; at the command line `--atom-premises-max 0` keeps all 3 and prints the message | pass |

- **Validation by enumeration** (`factsMatchEnumerationWithHarmsEvaluator`): the facts over `cnt`/`st` were re-checked with HARM's evaluator on all 4-valued values (4,096 rows). All 10 agree with Z3.
- **Mutation test** (bugs planted in HARM):

  | Planted bug | Caught by |
  |---|---|
  | M1 facts proved without x/z (2-valued encoding) | A3 |
  | M2 premises given to Spot but not to the finite-trace model | A2, the CLI test |
  | M3 `p → q` stored as `q → p` | A2 (6 unsound claims caught by the trace oracle), the CLI test |
  | M4 the cap ignored | A5 (gtest and CLI) |
- **F2 (from M1): why the x/z-sensitive pairs of A2 pass even with 2-valued facts.**
  - The facts relate atoms: in `!(cnt == 1)`, the atom is `cnt == 1` and the `!` is structure.
  - Only `p → q` and `p → ¬q` are asked. With a comparison `p`, which is false on x, those are vacuous on x cycles, so a 2-valued proof usually carries over.
  - The direction a 2-valued encoding would add wrongly, `¬p → q` (covering), is never asked; it is almost never valid for 4-valued signals.
  - A3 is the test that checks the encoding itself.
- **Effect and cost** (`--reduce implies` with / without `--atom-premises`, 8 threads):

  | Case | Dropped by the reduction | Final output | Reduction time |
  |---|---|---|---|
  | `sub_platform1k` (camellia design, numeric ranges) | 4 → **215** of 497 | 89 → **69** | 0.94 s → 5.3 s (first version: 33.8 s) |
  | `bl_master1k` without `--min-frank` | 0 → 0 of 31 | 31 → 31 | 0.04 s → 0.12 s |

  - The final `sub_platform1k` output loses exactly the 20 assertions the measurement's lower bound predicted.
  - Checked by hand: `G({state ∈ [0,4] ##1 true} |-> X RSTn)` is dropped for `G({!(state ∈ [5,12]) ##1 true} |-> X RSTn)`.
  - `camellia`'s own example is still the invalid XML noted in H3, so `sub_platform1k`, the same design, stands in for it.
- **Test corrections after the first run:**
  - A2's count of pairs that need premises: 14, not "at least 15" (miscounted when written);
  - A3: `i` is a 64-bit int (the Z3 encoding is exact only at 64 bits; with 32 bits the "no" case is "unknown", soundly);
  - A3: the timeout query `w64 * v64 == N ⇒ w64 != 1` was false (`w64 = 1`), so Z3 answered "no" at once; it was replaced by a true implication that needs factoring.
- **Suites:** `ctest -j6`: **211/211**, 31 min. Baselines byte-identical. Linux: pending.

## H11: evaluation, documentation, `--version`, Docker (2026-10-06, macOS arm64, g++-13; Linux 2026-10-07, Ubuntu 22.04, g++ 11.4.0, after H11b)
Tests written first and committed failing in `917e103` (`h11_version`, `h11_readme_commands`). `--version` implemented in `7c36fa3`.

| Test | Result |
|---|---|
| A1 `eval/run_eval.py` reproduces its own table: the fixtures re-run on HEAD (40 runs: all but C2, whose two runs take 20 and 30+ minutes) and the examples (51 runs), with `--check` against `eval/results/macos-*` | pass: every count is equal (assertions, dropped, permutations, DT pairs, mean `coiFrac`/`coiDepthFit`, coverage). Runs over 1 s differ by at most 2% in time; shorter ones vary more |
| A2 the macOS full suite on `d90e39d` (`v3-138-gd90e39d`), all labels | pass, 213 of 213 (1,931 s) |
| A1 Linux: the fixtures and examples with `--check` against `eval/results/macos-*` | first run: **not run**, HARM did not build (F-L1). After H11b: pass. All 97 runs (46 fixtures, 51 examples) have the Mac's counts in every column, `constructs` C2's timeout included (`eval/results/linux-*`) **Final (2026-10-08, after H11b–H11f, `v3-196-g29a0343`):** the examples (51 runs) still have the Mac's counts. The fixtures, on the new traces (H11e), equal H11e's Linux run in all 46 runs. Against the Mac's re-run: 40 of 46 equal; `structs` and `constructs` C0/C1/C3 differ (F-M2, H11e's "macOS checks") |
| A2 Linux `ctest` and harm-coi pytest | first run: **fail**, HARM did not build (F-L1). After H11b, on `v3-154-gc1735ca`: 206 of 213 pass (2,263 s, `ctest -j32`, Verilator 5.031). The 7 failures are the yosys cross-check (F-L3 below) **Final (2026-10-08, `v3-196-g29a0343`): pass, 226 of 226** (2,282 s), with Verilator 5.052, Icarus 13.0 and yosys 0.69 from `third_party`, including the 7 yosys cross-checks |
| A3 the Docker image | pass (after H11b): `docker/build.sh dev` builds HARM, Z3, harm-coi, Verilator and Icarus from `dev` @ `3b0a9ee`. Its fast tests pass, 172 of 172 (`ctest -LE slow`, 1,677 s) **Final (2026-10-08): pass.** `docker/build.sh ms/H11-linux` builds HARM with Verilator 5.052, Icarus 13.0 and yosys 0.69 from `third_party` (H11d), and its fast tests pass, 192 of 192 |
| A4 every `./harm` command in the README runs on a shipped example (`h11_readme_commands`) | pass |
| A5 `--version` prints `HARM <git describe>` (`h11_version`) | pass |

- **The tables:** `eval/results/macos-fixtures` (6 designs × C0–C7) and `eval/results/macos-examples` (17 examples × C0–C2).
  - The fixtures ran on `v3-131-g917e103 (dirty)`. The uncommitted part was the `--version` code (`7c36fa3`), the only source change since; A1's re-run on HEAD gives the same counts.
  - Assertions per configuration, fixtures:

    | Design | C0 | C1 | C2 | C3 | C4 | C5 | C6 | C7 |
    |---|---|---|---|---|---|---|---|---|
    | counter | 80 | 80 | 72 | 80 | 65 | 51 | 9 | 5 |
    | arbiter | 75 | 68 | 53 | 75 | 31 | 32 | 36 | 23 |
    | fsm | 96 | 85 | 71 | 96 | 73 | 61 | 46 | 27 |
    | multipath | 94 | 94 | 94 | 94 | 8 | 9 | — | — |
    | structs | 1,526 | 1,522 | 1,491 | 1,526 | 730 | 322 | 0 | 0 |
    | constructs | 4,438 | 4,388 | timeout | 4,438 | 2,135 | 1,862 | 101 | 2 |

  - **Examples, C0 → C1 → C2:** most are unchanged. The changes:
    - `sub_platform1k` 91 → 89 → 69;
    - `sobel` 30 → 17 → 9, fault coverage 100% in all three;
    - `process` 138 → 135 → 135;
    - `process_trace_end_sva` 76 → 73 → 73.
- **Cross-check with earlier milestones:**
  - **H3b:** `sub_platform1k` 89 → 69 with `--atom-premises`, as measured there.
  - **The regression baselines:** the examples' C0 counts equal them. Examples: `process` 138, `svaFunctions` 112, `sub_platform1k` 91, `sobel` 30 (plus its coverage section), `csvCheck` 0 (a check-mode example whose template fails).
  - **H10's predicate counts** explain C6:
    - `multipath` has no predicates, so it has no C6/C7 rows;
    - `structs` has one (`bus::valid`), so its only candidate is `G(x -> x)`, discarded as trivial: 0 assertions.
  - **H7/H8's search-space numbers** came from the fixtures' own configurations, with fixed-placeholder templates such as `G(P0 -> X P1)`.
    - The evaluation starts from `--generate-config`, which has decision-tree templates only. A permutation there is just the choice of a consequent, and a consequent is always in its own cone. So the permutation counts never drop (e.g. 34 → 34), and the filter acts on the decision-tree pairs instead (`structs` 11,965 → 7,411; `constructs` 65,858 → 56,892).
    - The direction matches H7/H8: the filter shrinks the search in every design.
- **Findings, checked by hand:**
  - **C5 (`exact`) gives more assertions than C4 on `arbiter` (32 vs 31) and `multipath` (9 vs 8).** On `multipath`, C4's two antecedents for `y` are 5 cycles long (`r2 ##1 !r2 ##1 r2 ##1 !a ##1 a`). C5 removes the candidates at the wrong distance, so the greedy tree finds three short ones (`!r2 && a`, `!r1 ##1 a`, `!a ##2 a`). This is not a bug: fewer candidates change which tree HARM builds.
  - **`constructs` C6's mean `coiFrac` is 0.022.** This is correct, not a bug:
    - the RTL's predicates are its conditions, and nearly all are on inputs (`sel` case labels, `a`, `b`, `s`, `rst`);
    - an input's cone is empty, and `q`'s cone is `{d, rst}`;
    - so 98 of the 101 assertions have no antecedent leaf in their consequent's cone (inputs predicting inputs, or `sel` predicting `q`): stimulus correlations, which rank mode scores 0;
    - C7's filter keeps the 2 structural ones (`rst |-> !q`).
    - For Paper A: on a small design, the RTL's predicates alone (C6) mostly give stimulus correlations; C7 is the intended combination.
  - **Cost of the reductions on large outputs:**
    - `structs`: mining 43 s, C1 148 s, C2 1,214 s;
    - `constructs`: C1 305 s, C2 over 1,800 s.
    - `--reduce implies` and `--atom-premises` grow with the square of the number of assertions. Recorded in `eval/LINUX.md` and for trivergence; making them faster is for after the release.
- **Fix during the run: the examples manifest.** It had trace paths in `args`, relative to the repository, while HARM runs in a temporary directory, so every example failed on a missing trace. The trace arguments were moved to the `trace` field, which is resolved from the repository root, and `faults` was added for `faultCov` and `sobel`. This changes no HARM behaviour, only the evaluation's input.

### Linux evaluation (2026-10-06, Ubuntu 22.04 x86_64, g++ 11.4.0, branch `ms/H11-linux` from `dev` at `1dc0609`)
- **Environment:**
  - The default `c++` is g++ 11.4.0, used for `third_party/install_all.sh` (Z3 4.13.4) and HARM (D-010). CMake 3.31.10.
  - There is no system `python3.12`. The venv was made with `uv venv --python 3.12` (CPython 3.12.6) instead of `python3.12 -m venv`. pyslang 12.0.0, pytest and jsonschema are installed.
  - The yosys cross-check is skipped: the only yosys here is 0.47, older than 0.67.
  - Verilator 4.210 is first on `PATH`. The AssertLLM2 traces were made with trivergence's image (Verilator 5.053).
- **`build/harm --version`:** none, because the build fails. HEAD is `v3-144-g1dc0609`.
- **After H11b (merged into this branch from `dev`):**
  - `build/harm --version`: `HARM v3-154-gc1735ca`.
  - The simulation oracles need Verilator ≥ 5. The checks above were run with OSS CAD Suite's Verilator 5.031, first on `PATH` and set with `-DVERILATOR_FOUND`.
- **`ctest` (A2) in detail:**
  ```
  97% tests passed, 7 tests failed out of 213
  Total Test time (real) = 2263.35 sec
  The following tests FAILED:
    h5_xcheck_yosys_{counter,arbiter,fsm,hier,structs,multipath,constructs} (Failed)  coi xcheck
  ```
  - Every Verilator oracle, `h5_unit` and the `h5_*` tests pass.
  - `ImplicationTest` passes in 1,688 s, under its 3,600 s timeout (F-L2, H11b).
- **The local designs (§4a, A1):** the counts are equal to the Mac's.
  - **Times:** Linux is slower on the runs over 5 s, by 1.2–1.4× (`structs` C2 1,505 s against 1,214 s), and 2.3× on `sub_platform1k` C2 (21.6 s against 9.4 s).
  - **Totals:** fixtures 4,146 s against 3,662 s; examples 139 s against 87 s.
- **Finding F-L3: the yosys probe accepts any yosys.** `tests/regression/CMakeLists.txt` (H5) registers the cross-check when `yosys -p "help read_slang"` exits with 0.
  - yosys exits with 0 even for an unknown command: it prints "No such command or cell type: read_slang".
  - With OSS CAD Suite's yosys 0.47 first on `PATH`, the 7 `h5_xcheck_yosys_*` tests are registered and fail:
    ```
    ERROR: No such command: read_slang (type 'help' for a command overview)
    yosys failed on counter
    ```
  - The cross-check is optional, and no yosys ≥ 0.67 is installed here.
  - **Fixed in H11c:** the probe runs `read_slang` on a one-line module (`cmake/HarmYosysProbe.cmake`).
- **Finding F-L1: HARM does not build on Linux (g++ 11, x86_64).** This blocks A1, A2, A3 and the evaluation.
  - The line is `src/exp/include/visitors/ExpToZ3Visitor.hh:73`, from H2 (`059d7de`), and it is the only compile error (`make -k`):
    ```
    ExpToZ3Visitor.hh:73:61: error: call of overloaded 'bv_val(long long unsigned int&, unsigned int&)' is ambiguous
       73 |   z3::expr bv(unsigned long long value) { return _ctx.bv_val(value, _U); }
    z3++.h:3806: candidate: z3::expr z3::context::bv_val(int, unsigned int)
    z3++.h:3807: candidate: z3::expr z3::context::bv_val(unsigned int, unsigned int)
    z3++.h:3808: candidate: z3::expr z3::context::bv_val(int64_t, unsigned int)
    z3++.h:3809: candidate: z3::expr z3::context::bv_val(uint64_t, unsigned int)
    ```
  - **Cause:** on LP64 Linux, `uint64_t` is `unsigned long`, so `unsigned long long` matches no overload exactly. On macOS, `uint64_t` is `unsigned long long`, which is why the Mac builds.
  - **Fix:** not applied here (`eval/LINUX.md`); it is a new milestone. A plausible fix is `bv(uint64_t)`, or a cast to `uint64_t` at the call.
  - **Status of the rest:**
    - `ctest`, the Docker image and the evaluation (§4a, §4b) did not run.
    - The `build/harm` in the checkout is a stale binary from 2026-09-07; it was not used.
- **AssertLLM2 (§4b): the designs are chosen and the manifest is written (`eval/manifests/assertllm2.json`); the run is blocked by F-L1.**
  - **Source:** AssertLLM2 at `f66fd20` (trivergence's pin), from `~/triad/data/assertllm2`.
  - **Traces, made with trivergence's flow without changing it.** trivergence was mounted read-only in `triad-toolchain:t3`.
    - The design was loaded with `triad_bench.m0_loader.load_design`, from loader YAMLs written outside trivergence.
    - The traces come from `triad_sim.verilator.VerilatorSimulator.run`: random stimulus, seed 1, 2,000 cycles, reset held for 2 cycles, scope `triad_tb::dut`.
    - Faults are the AssertLLM2 single-bug mutants (`buggy_artifacts/single_bug_mutants`), simulated with the same testbench and seed: 5 per design.
    - The traces are in `build/assertllm2/traces` (not committed), and the RTL paths in the manifest are absolute (`~/triad/data`).
  - **Screening:**
    - harm-coi (pyslang) elaborates 35 of the 83 designs with one inferred clock. The others have elaboration errors, several clocks or a timeout over 180 s.
    - From the small and medium ones, 15 were simulated, and 13 simulate with the golden RTL and all 5 mutants.
  - **Chosen (10):** `aes_cipher`, `uart`, `uart_to_bus`, `ethernet_smii_txrx`, `srdy-drdy-library` (`sd_scoreboard`), `ima_adpcm_encoder`, `ima_adpcm_decoder`, `sha3` (`keccak`), `gaussian_noise_generator` (`gng`), `video_stream_scaler`.
    - harm-coi runs on each with its trace.
    - Signals marked `unknown`: `sha3` 300, `gng` 62, `video_stream_scaler` 32. The rest have none.
  - **Excluded, and why:**
    - `rs_5_3_gf256`: Verilator rejects the RTL ("Duplicate declaration of signal: 'y'").
    - `spi_core`: the golden RTL fails its `full_case parallel_case` check under random stimulus (`simple_spi_top.v:235`).
    - `versatile_counter`: harm-coi needs `--include` for `` `include "versatile_counter_defines.v" ``, and the manifest format (`run_eval.py`) has no include directories.
    - `gost28147-89` and `present_cipher_encryption_core` simulate but were left out to keep 10. Both are crypto datapaths with 256/512-bit or 80-bit random inputs.
    - `i2c_slave`: its file set does not elaborate in pyslang (3 errors).
  - **AssertLLM2 table (after H11b and H11c; `eval/results/assertllm2`), 10 designs:**
    - `ethernet_smii_txrx` was removed from the manifest after F-L4 (an evaluation-input correction), then restored after H11c fixed it.
    - Its rows and `sha3`'s C6/C7 were re-run on `v3-168-g73b214f` (H11c merged).
    - The other rows cannot change with H11c: no other design has a vector not declared `[n:0]` or a signal over 511 bits.
    - **C0 (`--generate-config`) times out on every design tried,** even under the user's 10-minute cap (`--timeout 600`): `aes_cipher` C0–C4, and C0 of `uart`, `sha3` and `video_stream_scaler`.
      - The generated configuration has one template, `G({..#1&..} |-> P0)`, with `dtLimits="5D,3W,15A"`, over every Boolean signal (26 for `uart`). On random-stimulus traces the decision tree explores its whole space.
      - Checked by hand: `uart` C0 without `--fd` does not finish in 300 s, so the cost is mining, not fault coverage.
    - **So, by the user's choice, only C6/C7 (the RTL predicates) ran on every design.** The C0–C5 rows in the table are the measured timeouts, taken from the logs of the stopped runs.
    - For speed (the user's choice), the C6/C7 runs were split into 4 parallel `run_eval.py` processes of 8 threads each on the 32 cores. The times are therefore under load.

    | Design | C6 assertions | C6 s | C6 coverage | C7 assertions | C7 s | C7 coverage |
    |---|---|---|---|---|---|---|
    | `aes_cipher` | timeout | 600 | | timeout | 600 | |
    | `uart` | 1,209 | 12 | 60% | 410 | 6 | 60% |
    | `uart_to_bus` | 34,466 | 278 | 60% | timeout | 600 | |
    | `srdy-drdy-library` | 507 | 6 | 60% | 277 | 7 | 60% |
    | `ima_adpcm_encoder` | 3,259 | 57 | 80% | 809 | 169 | 80% |
    | `ima_adpcm_decoder` | 2,670 | 71 | 60% | 790 | 132 | 60% |
    | `ethernet_smii_txrx` (after H11c) | 344 | 10 | 60% | 84 | 4 | 40% |
    | `sha3` (after H11c) | 1,547 | 24 | 60% | 398 | 13 | 60% |
    | `gaussian_noise_generator` | 17,096 | 273 | 60% | 902 | 86 | 40% |
    | `video_stream_scaler` | 13,392 | 157 | 20% | 3,327 | 154 | 20% |

    - Coverage is the share of the 5 single-bug mutants that the mined assertions detect (`--fd`).
    - C7 reduces C6's output by 1.8–19× (filter `exact` plus the reductions), and its mean `coiFrac` and `coiDepthFit` are 1.0. Coverage is unchanged except on `gaussian_noise_generator` (60% → 40%).
  - **Finding F-L4: HARM rejects ascending vector ranges in a VCD.** `ethernet_smii_txrx` declares `input [1:10] state`, and HARM stops on it: "Reverse bit direction not supported, vectors must be defined like this: [MSB:LSB] with MSB > LSB". **Fixed in H11c (D-028)**, together with SystemVerilog vector indexing.
  - **Finding F-L5: harm-coi emits predicates that HARM cannot parse.** On `sha3`, the H10 predicates include `f_permutation_::out == 1600'd0`, and HARM rejects the configuration: "Constant ''d0' is wider than 511 bits". **Fixed in H11c:** harm-coi drops predicates wider than 511 bits, with the reason.
  - **Differences from the Mac:** the counts are equal on every local design (A1). Linux is 1.2–1.4× slower on the longer runs.
    - F-L1 (fixed in H11b).
    - F-L2 (`ImplicationTest` timeout, fixed in H11b).
    - F-L3, F-L4 and F-L5 (fixed in H11c).
    - The environment needs Verilator ≥ 5 first on `PATH`.
- **GoldMine (§4c):** not run (optional).

### Final Linux checks (2026-10-08, `ms/H11-linux` with `dev` merged at `29a0343`, after H11b–H11f)
- **Full `ctest`:** 226 of 226 (2,282 s). The tools are from `third_party` and the user's plain `PATH` (no borrowed Verilator).
- **Docker:** the image builds with the three tools, and its fast tests pass, 192 of 192.
- **Local designs (§4a):**
  - the fixtures (46 runs, new traces) give the same counts as H11e's Linux run;
  - the examples (51 runs) give the same counts as the Mac.
- **The Mac part (`eval/MACOS.md`), done on `ms/H11-macos`** (H11e's "macOS checks"):
  - the Mac `ctest` with the H11d tools: 226 of 226;
  - the Mac fixture table on the new traces, and the Mac/Linux `--check`: 40 of 46 runs equal; `structs` and `constructs` C0/C1/C3 differ (F-M2, deferred by the user);
  - `install_verilator.sh` failed on macOS (F-M1), fixed in H11g.
- **Findings F-L1 to F-L10 found on Linux, all fixed:**
  - F-L1, F-L2: H11b;
  - F-L3, F-L4, F-L5: H11c;
  - F-L6, F-L7, F-L8, F-L10: H11e (D-029);
  - F-L9: H11f.

## H11b: HARM builds on Linux (F-L1) (2026-10-07, Ubuntu 22.04 x86_64, g++ 11.4.0, Z3 4.13.4)
The fix: `ExpToZ3Visitor::bv` takes `uint64_t` instead of `unsigned long long` (plus `#include <cstdint>`). On macOS the two are the same type. Before the fix, the failing evidence is the Linux build log in H11's "Linux evaluation" (F-L1).

| Test | Result |
|---|---|
| A1 `make` on Linux, all targets | pass. No other compile error appeared behind F-L1. `build/harm --version`: `HARM v3-145-g4c5bc7c (dirty)` (dirty = this fix, uncommitted at the time) |
| A2 `Z3EquivalenceTest` on Linux | pass (39.5 s) |
| A3 Linux `ctest`, all labels | 205 of 206 pass. The exception, `ImplicationTest`, passes but exceeds ctest's timeout (F-L2 below). Details below |
| A4 macOS build and `ctest` | **pending**: to be run by the user on the Mac (the type is identical there) |
| A5 H0 regression baselines on Linux | pass: all 25 `regression_*` tests and the `determinism` label (29 tests) |

- **A3 in detail (`ctest -j32`; 2,067 s):**
  - **First full run: 175 of 206 pass.**
    - 30 failures are the Verilator oracles (`verilator_replay_*`, `coi_{reproduce,influence,depths}_*`, `h5_{influence,reproduce}_*`).
    - The Verilator first on `PATH` here is 4.210, which has no `--binary` ("%Error: Invalid option: --binary").
  - **Verilator re-run: all 37 Verilator-dependent tests pass.** This is the 30 plus 7 that already passed, with Verilator 5.031 (OSS CAD Suite, `-DVERILATOR_FOUND` and `PATH`). This was an environment problem, not HARM.
  - **`ImplicationTest`:** see F-L2.
  - **The yosys cross-check (7 tests) is not registered:** the yosys here is 0.47, without `read_slang`, which is optional (`eval/LINUX.md`). This makes 206 tests, against 213 on the Mac.
  - **`h5_*` (16 tests) and `h5_unit` (harm-coi's pytest) run:** the Python is 3.12.6 from `uv`, with pyslang 12.0.0.
- **Finding F-L2: `ImplicationTest` exceeds ctest's default 1,500 s timeout on Linux.**
  - Alone (`ctest -R ImplicationTest --timeout 7200`), it passes in 1,598 s. Inside the full parallel run it hit the timeout.
  - `generatedPairsAreSoundOnAllShortTraces` alone takes 369 s.
  - On the Mac, the whole suite passed in 1,931 s, so the test runs well under the limit there. Linux (g++ 11, this machine) is slower.
  - **Resolved, by the user's choice (2026-10-07):** `ImplicationTest` gets a `TIMEOUT` of 3,600 s (`tests/CMakeLists.txt`). The test itself is unchanged.
    - The `slow` label was considered: it only lets `ctest -LE slow` skip the test, and does not change the timeout.
- **Environment note for `eval/LINUX.md`:** the simulation oracles need Verilator ≥ 5 (`--binary --timing`). On this machine the default `verilator` is 4.210, so Verilator 5 must be first on `PATH` and set with `-DVERILATOR_FOUND`.

## H11c: the Linux findings F-L3, F-L4 (D-028), F-L5 (2026-10-07, Ubuntu 22.04 x86_64, g++ 11.4.0, Verilator 5.031)
Tests written first and committed failing in `a3260aa`. F-L3 and F-L5 were fixed in `d20dfdd`, F-L4/D-028 in `1885f94`, and `--split-logic` in `02ac25b`.

| Test | Result |
|---|---|
| A1 `h11c_yosys_probe` (F-L3): a fake yosys that exits 0 for `help` but cannot run `read_slang` is refused; one that can is accepted | pass. With the real yosys 0.47 here, the 7 `h5_xcheck_yosys_*` tests are no longer registered ("has no read_slang: … skipped") |
| A2 `h11c_vcd_ranges` (F-L4): `[1:10]` and the same values declared `[9:0]` mine the same assertions (2,436 each); `--split-logic` writes `asc[1]`…`asc[10]`, `off[3]`…`off[10]`, and HARM loads it | pass |
| A3/A3b/A3c `VectorIndexTest` (D-028) | pass, 4 of 4 |
| A5 harm-coi pytest (F-L5): a 1600-bit and a 512-bit comparison are dropped with the reason, while a 511-bit one and an 8-bit one are kept | pass (36 of 36) |
| A6 `h11c_emit_config_wide` (F-L5): HARM accepts the configuration emitted next to a 1600-bit register | pass |
| A7 Linux `ctest`, all labels | 209 of 210 on `1885f94` (2,184 s). The one failure was `h11c_vcd_ranges`, extended mid-run for `--split-logic` (see below). After `02ac25b`, all 31 affected tests pass (`h11c_*`, `VectorIndexTest`, the 25 `regression_*`, `h11_readme_commands`, `h11_version`) |
| H0 regression baselines | pass, byte-identical: D-028 changes nothing for `[n:0]` vectors and for variables without a declared range |

- **A3b is the independent check.**
  - A Verilator testbench (`tests/input/h11c/tb.sv`, `gen.sh`) declares `asc [1:10]`, `off [10:3]`, `d [7:0]` and `one [0:0]`, and drives random values.
  - Every cycle, it prints 14 selects: single bits, part-selects and whole-range selects.
  - HARM evaluates the same selects on the dumped VCD, and all 41 × 14 values are equal.
  - The fixture records the Verilator version (`generated_with.txt`).
- **A3:** out-of-range indices (`asc[0]`, `asc[11]`, `off[2]`, `off[11]`) and selects against the declared direction (`asc[6:3]`, `off[3:6]`, `d[2:5]`) are errors.
- **A3c:** printing and copying keep the source indices (`asc[3:6]`, `off[6:3]`, …).
- **Found during the implementation: `--generate-config --split-logic`** wrote `x[0]`…`x[size−1]`, out of range under D-028 for `[1:10]` or `[10:3]`. It now writes the declared indices (`main.cc`, `declaredIndex`). A2 was extended first and failed: "misses asc[10], off[8], off[9], off[10]".
- **The VCD parser was regenerated with bison 3.8.2,** the version that made the committed `VCDParser.cpp`. Its diff is the edited action plus `#line` numbers. The scanner, unchanged, was not regenerated: this machine's flex gives a different output.
- **Real designs (AssertLLM2, the H11 Linux traces, C6/C7, 10-minute cap, 8 threads, two runs in parallel):**

  | Design | Finding | C6 assertions | C6 s | C6 coverage | C7 assertions | C7 s | C7 coverage |
  |---|---|---|---|---|---|---|---|
  | `ethernet_smii_txrx` (`input [1:10] state`) | F-L4 | 344 | 10 | 60% | 84 | 4 | 40% |
  | `sha3` (1600-bit `f_permutation_::out`) | F-L5 | 1,547 | 25 | 60% | 398 | 13 | 60% |

  Both failed before H11c: HARM rejected the trace, or rejected the emitted configuration. Added to the H11 AssertLLM2 table on `ms/H11-linux` after the merge, and `ethernet_smii_txrx` restored to its manifest. Re-run there on `v3-168-g73b214f`, with the same counts.

## H11d: Verilator, Icarus and yosys in `third_party` (2026-10-07, Ubuntu 22.04 x86_64, g++ 11.4.0; macOS in H11e's "macOS checks")
A2 was written first and committed failing in `62dfed3`.

| Test | Result |
|---|---|
| A1 the scripts install the pinned releases into `third_party` (Linux) | pass: `Verilator 5.052 2026-09-05`, `Icarus Verilog version 13.0 (stable)`, `Yosys 0.69+post`, and `read_slang` works. **macOS: Icarus and yosys pass; Verilator only with `CPATH` (F-M1, H11e's "macOS checks")** |
| A2 `h11d_tool_lookup`: `third_party` is preferred over `PATH`; Verilator < 5 and yosys without `read_slang` are treated as missing; only `third_party` directories go first on the tests' `PATH` | pass |
| A3 full `ctest` with the `third_party` tools and the user's plain `PATH` (no OSS CAD Suite) | 208 of 218 pass (2,361 s). The 7 `h5_xcheck_yosys_*` tests run on Linux for the first time and pass (`constructs`: 26 signals, 0 unsound, 1 over-approximated). The 10 failures are findings F-L6, F-L7, F-L8 below, all Verilator 5.052 against fixtures and oracles made with older versions. **macOS: 226 of 226 (H11e's "macOS checks")** |
| A4 the Docker image | **pending**: the first build failed on a network error while cloning antlr4 (see below) |
| H0 regression baselines | pass, byte-identical (all `regression_*`, `determinism`) |

- **Fixed while running the scripts:**
  - **`install_yosys.sh`:** the environment's `PYTHON=python3.10` (a bare name) was ignored by CMake, whose own search found `/usr/local/bin/python3.6`, too old for slang's generators (`str.removesuffix`). The script now passes an absolute Python ≥ 3.9.
  - **`install_iverilog.sh`:** the version step (`iverilog -V | head -1`) died of SIGPIPE under `pipefail`, after a good install.
  - **`docker/build.sh`:** used the git ref as image tag, which fails for a branch with `/`.
  - **`install_antlr.sh`:** a network error during its clone ("Connection reset by peer") let the script go on and install a wrong tree (headers in `/antlr4-runtime`). HARM's CMake then failed with "Could NOT find ANTLR4". The script now stops at the first failure (`set -euo pipefail`), and re-runs still work.
- **Only `third_party` directories are prepended** to the tests' `PATH`. A first version also prepended `/usr/bin` (the system `iverilog`), which would shadow the user's other tools. A2 checks it.
- **Finding F-L6: the replay oracle's control assertions are invalid SystemVerilog** (`verilator_replay_temporal2v`, `verilator_replay_edit`).
  - `tests/oracle/verilator_replay.py:203` builds each control by negating the consequent with `!`. For a property consequent (`##3 v2`, `s_eventually …`, `… until …`), IEEE 1800 requires `not`:
    ```
    %Error: ctl.sv:11:49: syntax error, unexpected ##, expecting IDENTIFIER-for-type
       11 |   a0: assert property (@(posedge clk) (v1 |-> !(##3 v2))) else $display("FAIL a0 %0t", $time);
    ```
  - Verilator 5.031 accepted it; 5.052 does not. HARM's own SVA (the `sim` build) is not affected.
- **Finding F-L7: the H4/H5 fixture traces are not reproducible with another Verilator** (`coi_reproduce_{counter,arbiter,fsm,hier,structs,multipath}`, `h5_reproduce_constructs`).
  - The testbenches draw their stimulus from seeded `$urandom`, and Verilator 5.052's generator gives a different sequence for the same seed. `clk` is identical, while the inputs (`rst`, `en`, …) and everything downstream differ.
  - 5.052 also drops the empty `$rootio` scope and renumbers the VCD identifiers (form only).
- **Finding F-L8: `perturb.py influence` assumes both traces have the same signals** (`h5_influence_constructs`).
  - It stops with `KeyError: 'unnamedblk1::i'`. The loop variable of an unnamed block is in the committed trace (Verilator 5.031) and not in 5.052's.

## H11e: fixtures and oracles independent of the Verilator version (2026-10-07, Ubuntu 22.04, Verilator 5.052, Icarus 13.0, yosys 0.69 from `third_party`; D-029)
A2 was written first and committed failing in `9cdf233`. A1, A3 and A4 were existing tests failing with Verilator 5.052 (H11d's findings).

| Test | Result |
|---|---|
| A1 the 7 `*_reproduce_*` tests with Verilator 5.052 | pass |
| A2 `h11e_stim_{counter,arbiter,fsm,hier,structs,multipath}`: the same stimulus under Verilator and Icarus | pass; it failed before (Verilator's and Icarus' `$urandom` differ from the 4th edge). `h5/constructs` is not included, because Icarus 13 does not parse its RTL ("Errors in port declarations") |
| A3 `verilator_replay_{newops,temporal2v,edit,ex3}` | pass. `temporal2v`: 635 assertions, all checked as printed; 45 controls by monitor |
| A3b `verilator_replay_monitor_selftest`: the `s_eventually` control monitor on 6 hand-labelled traces (`\|->`, `\|=>`, same cycle, a `##1` antecedent) | pass |
| A4 `h5_influence_constructs` | pass |
| A5 full Linux `ctest`, 225 tests | 224 pass (2,275 s). The one failure is `Z3EquivalenceTest` (SIGSEGV), finding F-L9, fixed in H11f (not on this branch) |
| A6 the fixture evaluation re-run on the new traces (`eval/results/linux-fixtures`, HARM on `ms/H11e-fixtures`) | done, 46 runs. The Mac table re-run on 2026-10-08: `--check` differs for `structs` and `constructs` C0/C1/C3 (F-M2, "macOS checks" below) |

- **Findings handled (D-029):**
  - **F-L6:** the replay controls use `not`.
  - **F-L7:** stimulus from `tests/input/stim.svh`, traces regenerated.
  - **F-L8:** `perturb.py` compares only shared signals.
  - **F-L10 (option (a)):** the oracle mines with `--trace-end sva`. With HARM's default, the mined assertions with an `s_eventually` still pending at the end failed in Verilator at `$finish` (IEEE 1800). With `sva` they are not mined (`temporal2v`: 653 assertions before, 635 after).
- **The `s_eventually` controls:** Verilator 5.052 compiles `a |-> not (s_eventually p)` and `a |-> always (!p)` but never fails them, with no warning. The minimal repro:
  - `a` at cycle 1 and `p` at cycle 4 must fail at 45 ps;
  - a plain `assert property (!p)` in the same testbench does fail at 45.

  These controls are checked by a monitor instead (option (a), by the user), validated by A3b.
- **Expectations that changed with the traces, and why:**
  - `h8/constructs_coi.json` and `h9/constructs_partial_coi.json`: `unnamedblk1::i` removed from `unknown`. Verilator 5.052 does not dump this loop variable, and harm-coi on the new trace gives the same file (checked).
  - **H9 A2 (option (b), by the user):** `y_loop` (an output no cone uses) is the signal listed as unknown. The proposition is `y_loop != 1'b0`. HARM's report equals the hand-written `expected_constructs.json` with the name changed and nothing else.
- **No other expectation changed:**
  - The H4–H10 regressions on the new traces pass as they are: they check properties (soundness, filter invariants, simulation non-influence), not stored values.
  - `h6/multipath_rank_expected.txt` passes unchanged.
- **A6, assertions per configuration on the new traces** (old traces in brackets, from `macos-fixtures`; equal values shown once):

  | Design | C0 | C1 | C2 | C3 | C4 | C5 | C6 | C7 |
  |---|---|---|---|---|---|---|---|---|
  | counter | 135 (80) | 135 (80) | 113 (72) | 135 (80) | 110 (65) | 79 (51) | 14 (9) | 5 |
  | arbiter | 95 (75) | 89 (68) | 57 (53) | 95 (75) | 56 (31) | 74 (32) | 49 (36) | 32 (23) |
  | fsm | 75 (96) | 65 (85) | 60 (71) | 75 (96) | 58 (73) | 48 (61) | 47 (46) | 24 (27) |
  | multipath | 104 (94) | 104 (94) | 104 (94) | 104 (94) | 6 (8) | 9 | — | — |
  | structs | 1,839 (1,526) | 1,833 (1,522) | timeout (1,491) | 1,839 (1,526) | 751 (730) | 271 (322) | 0 | 0 |
  | constructs | 4,215 (4,438) | 4,195 (4,388) | timeout | 4,215 (4,438) | 1,675 (2,135) | 1,484 (1,862) | 145 (101) | 2 |

  - The counts change because the stimulus changed (F-L7), not HARM.
  - **`structs` C2 now times out at 1,800 s:** it has 1,839 assertions instead of 1,526, and `--reduce implies` and `--atom-premises` grow with the square of that number (H11's note).
  - **Same patterns as before:** C5 (`exact`) can still exceed C4 (`arbiter` 74 against 56, `multipath` 9 against 6): fewer candidates change the tree HARM builds (H11's analysis). C7 stays the smallest everywhere.

### macOS checks (2026-10-08, branch `ms/H11-macos` from `dev` @ `746e191`)
macOS 15.3.2 (Darwin 24.3.0) arm64, Homebrew g++-13 13.3.0, HARM `v3-187-g746e191`. Tools from `third_party`: `Verilator 5.052 2026-09-05`, `Icarus Verilog version 13.0 (stable)`, `Yosys 0.69+post` (`read_slang: ok`). harm-coi: Python 3.12.9, pyslang 12.0.0.

| Check | Result |
|---|---|
| H11d A1, the three scripts | Icarus and yosys: pass. **Verilator: fails, finding F-M1** (below); it builds with `CPATH=/opt/homebrew/opt/flex/include` and nothing else changed |
| H11b/H11c A4, H11d A3, H11e A5: full `ctest` in a fresh `build-mac/`, the three tools found in `third_party` | pass, **226 of 226** (1,902 s), the same count as Linux. `ImplicationTest` 1,480 s. The 7 `h5_xcheck_yosys_*` run (`constructs`: 26 signals, 0 unsound, 1 over-approximated, as on Linux) |
| H11e A6, the fixtures on the new traces, `--check` against `linux-fixtures` (`eval/results/macos-fixtures`, 76 min) | **fails, finding F-M2** (below). 40 of 46 runs equal Linux; `structs` and `constructs` C2 time out at 1,800 s as on Linux |

- **Finding F-M1: `install_verilator.sh` does not build on macOS.**
  - `tools_common.sh` puts Homebrew's `flex` first on `PATH`, but Homebrew's flex is keg-only and its `FlexLexer.h` is on no include path (the SDK has none). Verilator's build stops at:
    ```
    In file included from ../V3ParseLex.cpp:30:
    V3Lexer_pregen.yy.cpp:368:10: fatal error: FlexLexer.h: No such file or directory
    make[2]: *** [V3ParseLex.o] Error 1
    ```
  - Linux is not affected: the distribution's flex installs the header in `/usr/include`.
  - All checks above use the Verilator built with `CPATH=/opt/homebrew/opt/flex/include CC=gcc-13 CXX=g++-13 bash install_verilator.sh`.
  - **Fixed in H11g** (`ms/H11g-flex-header`, awaiting review): `tools_setup` puts the Homebrew formulas' `include/` on `CPATH`.
- **Finding F-M2: the assertion counts of `structs` and `constructs` differ between macOS and Linux** in the configurations without a COI filter:

  | Design | C0 | C1 | C3 |
  |---|---|---|---|
  | structs | 1,800 (Linux 1,839) | 1,794 (1,833) | 1,800 (1,839) |
  | constructs | 4,220 (4,215) | 4,200 (4,195) | 4,220 (4,215) |

  - C3's `coi_frac`/`coi_depth_fit` move with it (`structs` 0.465/0.345 against 0.466/0.349; `constructs` 0.422/0.374 against 0.424/0.376). C4–C7 and the other four designs are equal.
  - **Not a nondeterminism on the Mac:** `structs` C0 run again by hand gives 1,800 three times (`--max-threads 8` twice, `--max-threads 1` once), from the same generated config (`--generate-config`, SHA-1 `820b2a29ab651bc8dd4f6391c8744c387102030d`: 2 `<prop>`, 5 `<numeric>` with K-means clustering `K,10Max,0.01WCSS`).
  - C0 has no COI and no reduction, so the difference is already in the mining (or in the generated config) on these traces. The H0 baselines, byte-identical on both systems, do not cover it.
  - **Deferred by the user (2026-10-08):** it does not block the release.
  - **A platform difference, not a stale table:** Linux's final re-run on `ms/H11-linux` (`v3-196-g29a0343`, whose HARM sources equal `dev`'s) gives the same 1,839/1,833/4,215/4,195 as H11e's Linux run. The same sources give different counts on macOS and Linux.
  - **Linux data (2026-10-08, the hand-off's step 3; HARM `v3-190-g4590037` on `ms/H11g-flex-header`, whose HARM sources equal `dev`'s; g++ 11.4.0):**
    - `--generate-config` on `structs` gives a `gen.xml` with SHA-1 `820b2a29ab651bc8dd4f6391c8744c387102030d`, **the same as the Mac's**.
    - From that config, C0 mines 1,839 assertions with `--max-threads 8` and with `--max-threads 1`.
    - So the difference is in the mining (and its qualification), not in `--generate-config`. It is deterministic on each system and independent of the thread count. The K-means lead (`<numeric>` clustering) is still open: the clustering runs at mining time, not in `--generate-config`.
    - **Not the compiler:** the Linux Docker image (`samger/harm:ms-H11-linux`: Ubuntu 24.04, x86_64, g++ 13.3, the Mac's compiler version) gives the same `gen.xml` SHA-1 and 1,839 assertions (`--max-threads 8`).
      - The difference follows the platform: macOS's libraries, or the architecture (arm64 against x86_64).
      - **Lead:** on arm64, GCC contracts multiply-adds into FMA by default (`-ffp-contract=fast`). This changes floating-point rounding, e.g. in K-means clustering at mining time.
      - The next experiments are in `eval/HANDOFF_FM2.md`.
  - **The Mac experiments (2026-10-08, `ms/H12-fm2` from `dev` @ `ecf9ac2`; HARM sources equal to `746e191`'s; macOS 15.3.2 arm64, g++-13 13.3.0). The cause is found: FMA contraction in the decision-tree score.**
    - **FMA off, whole HARM** (`-DCMAKE_CXX_FLAGS=-ffp-contract=off`, `build-nofma/`): `structs` C0 **1,839** and `constructs` C0 **4,215**, Linux's counts. Same `gen.xml` as the default build (`structs` `820b2a29…`, `constructs` `aff9a6a6…`). The default build on the same Mac: 1,800 and 4,220.
    - **Bisection by build target** (`-ffp-contract=off` added to chosen targets' `flags.make` in a scratch build, `build-cls/`; `structs` C0):

      | Contraction off in | Count |
      |---|---|
      | `clustering` only (the K-means lead) | 1,800 |
      | the `harm` executable and all of `src/miner` | 1,839 |
      | `src/miner/utils`, or the `miner` library | 1,800 |
      | all of `src/miner/modules` | 1,839 |
      | `propertyQualification` only | 1,800 |
      | **`propertyMiner` only** | **1,839** |

    - **In `propertyMiner`, only two functions are fused** (`objdump`, default build): `getConditionalEntropy` and `getCovScore` (`TLMiner/supportMethods.cc`), one `fmsub` each. The FMA-off build has none.
    - **The one used here is `getCovScore`:** the fixtures' template sets no heuristic, and the default is `COVERAGE` (`DTLimits.hh:99`). Its score `1 - (ATCT/CT) * (1 - ATCF/CF)` becomes a fused multiply-subtract, so the product is not rounded before the subtraction.
    - **Why it changes the assertions:** `AntecedentGenerator` sorts the candidates by gain and, with `-0.1E` (the generated template's effort), keeps only the best (`AntecedentGenerator.cc:518–527`). Candidates whose scores are equal or nearly equal are then ordered by their last bits, which FMA changes, so a different antecedent is kept and the decision tree grows differently.
    - **The same fragility without FMA:** a stand-alone copy of the entropy formula gives `H(p) != H(1-p)` in 7,266 of 19,900 mirrored pairs with contraction off, and in 9,626 with it on. HARM's choice among near-ties depends on rounding on every platform; x86_64 and arm64 agree only when neither contracts.
    - **Not the cause:** the K-means clustering (its `dkm` seed is fixed at 1, `dkm.hpp:293`), the thread count, `--generate-config`, and the compiler version.
  - **The fix:** H12 (`doc/plan/H12_PLAN.md`), awaiting the user's approval.

## H11f: the log files under concurrent writers (2026-10-07, Ubuntu 22.04, g++ 11.4.0; finding F-L9)
Tests written first and committed failing in `56a6d1a`; the fix is `6072328`.

| Test | Result |
|---|---|
| A1 `LogTest.deleteLastLineOnAnEmptyFile` | pass; before the fix it crashed with SIGSEGV, deterministically |
| A2 `LogTest.concurrentProcessesKeepOneValidLog`: 8 processes × 200 warnings in one directory | pass: all writers exit normally, and `warning.log` is one JSON array of 1,600 records. Before the fix, writers died with signal 11 |
| A3 `LogTest.concurrentThreadsKeepOneValidLog`: 8 threads × 200 warnings | pass, with the same checks; before the fix it crashed with SIGSEGV |
| A4 Linux `ctest`, all labels (Verilator 5.031, as for `dev`) | pass, 211 of 211 (2,314 s) |
| A4 the Docker image's fast tests on repeated `ctest -j` runs (the H11d symptom) | pass: the image built from `ms/H11f-log-race` (Ubuntu 24.04, g++ 13) passed its fast tests 4 times in parallel (`ctest -j -LE slow`), 177 of 177 each, with no crash. Before the fix, every parallel run crashed (3 of 3). A fifth run printed no result (the check did not record its exit status), so it is not counted; the run that replaced it recorded `ctest exit=0` |

- **The bug:** `deleteLastLine` (`misc.hh`) computed `lines.size() - 1` on a `size_t`, which underflows on an empty file.
  - A concurrent writer's truncation can empty the file between another writer's `isFileEmpty` and its read.
  - The gtests share `build/` as their working directory, so `ctest -j` (seen in the Docker image: `PropositionOracleTest` once, `Z3EquivalenceTest` twice, and `Z3EquivalenceTest` on Linux on H11e's branch) and HARM's own threads could crash.
- **The fix:**
  - `deleteLastLine` returns on an empty file.
  - `dumpWarningToFile`/`dumpErrorToFile` hold `flock(LOCK_EX)` on the log file and a mutex for the whole read-modify-write.
  - A nested log write from inside a failing log write is skipped (the message is still printed), so it cannot wait for its own lock.
- **Cost:** A2/A3 take 6–8 s for 1,600 warnings. Every record re-reads the whole file, which was already so before; the lock orders the writers but does not add work.

## H11g: `install_verilator.sh` on macOS, finding F-M1 (2026-10-08, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0)
A1 was written first and committed failing in `0f5875e`; the fix is `972b22e`. F-M1 was found by the macOS checks on `ms/H11-macos` (H11e's "macOS checks" there).

| Test | Result |
|---|---|
| A1 `h11g_tools_common_flex`: `tools_setup` with macOS and Homebrew faked; the compiler must find the fake flex's `FlexLexer.h` | pass with `c++`, `g++-13` and `clang++`. Before the fix it fails with `g++-13` and `clang++` (checked again with the fix stashed) |
| A2 `install_verilator.sh` on the Mac with no `CPATH` (`env -u CPATH CC=gcc-13 CXX=g++-13`) | pass: `Verilator 5.052 2026-09-05`, no `FlexLexer.h` error |
| A3 `h11d_tool_lookup`, and the `verilator` label (5 tests) with the rebuilt Verilator | pass, 2 of 2 and 5 of 5. Linux unchanged by construction: the change is inside the `darwin` branch of `tools_setup` |
| A1 on Linux (Ubuntu 22.04, `c++` = g++ 11.4.0, 2026-10-08) | pass: `check_tools_common.sh` prints "ok: the compiler finds Homebrew flex's FlexLexer.h"; `h11g_tools_common_flex` and `h11d_tool_lookup` pass, 2 of 2 |

- **The fix:** on macOS, `tools_setup` prepends the `include/` of each Homebrew formula it already puts on `PATH` (bison, flex, gperf) to `CPATH`, keeping a user's `CPATH` after it.
- **Note on A1:** it first set `SDKROOT` to a fake path, which made Apple's `clang++` shim fail and ask to install the command-line tools. It now uses the real SDK on a Mac (`xcrun`), and any value elsewhere, where it is unused.

## H12: the same assertions on macOS arm64 and Linux x86_64, finding F-M2 (2026-10-08, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0; the Linux part is pending)
A1 and A2 were written first and committed failing in `cd4baa0`; the fix is `f06d03a`. The cause is in H11e's "macOS checks", F-M2. The Mac's binary reports `v3-213-gcd4baa0 (dirty)`: it was built with the fix before the fix was committed, so its sources are exactly `f06d03a`'s.

| Test | Result |
|---|---|
| A1 `h12_structs_count`: `structs`, generated config, `--max-threads 1`, gives Linux's 1,839 | Mac: pass (153 s). Before the fix: `FAIL: 1800 assertions, expected 1839` |
| A2 `ScoreTest`: `getCovScore` and `getConditionalEntropy` equal, bit for bit, a reference that rounds every operation | Mac: pass. Before the fix: 2,644 of 19,182 coverage scores and 9,436 of 44,850 entropies differed (first: `ATCT=3 ATCF=1 CT=7 CF=3`, `3fe6db6db6db6db7` instead of `…6db6`). `supportMethods.cc.o` has no fused instruction any more (`objdump`) |
| A3 the Mac fixture table, `--check` against `eval/results/linux-fixtures` | Mac: **pass, 46 of 46 equal in every column but the time** (`eval/results/macos-fixtures`), the six F-M2 runs included. `structs` and `constructs` C2 time out at 1,800 s, as on Linux |
| A4 full `ctest` | Mac: pass, **229 of 229** (1,935 s): the 226 before, A1, and A2's 2 gtests. The H0 baselines (`regression_*`, `determinism`) pass unchanged. **Linux: pass, 229 of 229** (2,278 s; Ubuntu 22.04, g++ 11.4.0, HARM `v3-215-gf0b2a8b` in a fresh build directory, `-ffp-contract=off` in the targets' flags), with `ScoreTest` and `h12_structs_count` (1,839, 249 s). The H0 baselines pass unchanged. **Linux fixtures:** `run_eval.py` with `--check` against `eval/results/linux-fixtures` gives 46 of 46 equal (no "differs"): Linux is unchanged by H12, and with the Mac's 46 of 46, the two systems agree |

- **The fix:** `add_compile_options("-ffp-contract=off")` in the top-level `CMakeLists.txt`, for GCC and Clang.
  - It applies to everything HARM's CMake builds: HARM's own targets, the tests, and the sources vendored under `src/` (SQLiteCpp, csv-parser, googletest). The plan said "HARM's own targets"; the vendored sources do no floating-point work that HARM's results depend on.
  - The libraries in `third_party` (antlr4, Spot, Boost, Z3) are built by their own scripts and are not affected.
- **Linux is expected to be unchanged:** x86_64 without `-mfma` has no fused instruction to contract into, so the flag changes no Linux code generation for these scores. A1 and A2 should pass on Linux before and after.
- **Still fragile, by design of the plan (option (b) not taken):** the choice among near-equal candidates depends on the last bit. Platforms now agree because they round the same operations the same way, and `log2` (used with `ENT` only) agreed on these inputs.

## H13: profiling is opt-in (2026-10-08, Ubuntu 22.04, g++ 11.4.0)
The test was written first and committed failing; then the fix. The full `ctest` was not re-run, by the user's choice: only a link flag changed.

| Test | Result |
|---|---|
| `h13_no_gmon`: a default build, run in an empty directory, writes no `gmon.out` | pass. Before the fix: "FAIL: gmon.out written by a default build" |
| `regression_ex3`, `h11_version` | pass |
| `-DHARM_PROFILE=ON`: build `harm`, mine `counter` (H7 configuration), run `gprof` | `gmon.out` written; `gprof` gives a flat profile with call counts (e.g. `AutomataBasedEvaluator::runLinearEval`, 70 calls). Before, it gave "no time accumulated" |

## H14: documentation and the v4 report (2026-10-08, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0, MacTeX latexmk, poppler pdftotext)
The checks were written first and committed failing in `d4c3f14` (182 coverage failures, 4 example failures, no report). The documents are in `42116ef` and the report's commit.

| Test | Result |
|---|---|
| A1 `h14_report_builds`: `doc/report/check.sh` builds a clean copy with `latexmk -pdf`; no LaTeX error, undefined reference or citation, no `??` in the PDF text | pass: `harm_v4.pdf`, 25 pages |
| A2 `h14_doc_coverage`, developer guide: every top-level directory, every module under `src/`, `src/miner/`, `src/miner/modules/src/` and `tests/`, every harm-coi module and every file in `eval/` is described (51 items); every repository path cited in the guides, the release notes and the report (`\file{}`) exists (308 cited) | pass |
| A3 `h14_doc_examples`: the runnable examples of the README (1), the migration guide (1), the developer guide (1), the harm-coi README (1) and the report (9) run in a scratch directory and print what they show | pass, 13 of 13, none skipped (harm-coi from `HARM_COI_PYTHON`'s venv) |
| A4 `h14_doc_coverage`: the 10 options, 5 XML names and 3 metric variables that v3 did not have (sources against `doc/report/inventory/v3_*.txt`, taken from `git show v3:`) are in the release notes, the README and the report; D-001, D-002, D-021, D-028 (default-output decisions) are in the release notes, the migration guide and the report | pass |
| A5 `h14_doc_coverage`: the 24 milestones of PLAN's status board (H0–H13), the findings F-L1–F-L10 and F-M1–F-M2 are cited in the report and the release notes; every decision D-001–D-029 named in `doc/plan` is cited in the report | pass |
| A6 no code change: `ctest -L doc` and `ctest -L regression -LE slow` on the Mac | pass, 3 of 3 and 70 of 70. (The plan said `ctest -L fast`; there is no such label, so the fast regression label was run.) HARM's and harm-coi's code are unchanged, so the full suite was not re-run |

- **Mutation test of the checks** (faults planted in a copy of the repository, one at a time):

  | Planted fault | Caught by |
  |---|---|
  | `--trace-end` renamed `--trace-endX` in the report | A4, **after a fix**: the first run passed, because the pattern's lookahead `(?![a-z0-9-])` let `--trace-endX` match `--trace-end`. The lookahead now excludes letters of either case and `_` |
  | a wrong expected value in a report example (`G(z -> rb) 1.0 0.0`) | A3 |
  | `\cref{sec:nowhere}` | A1 (`??` in the PDF) |
  | a new directory `src/newmodule/` | A2 |
  | a cited path that does not exist (`eval/run_evalX.py`) | A2 |
- **v3 against v4 on the same inputs:** the migration guide's and the report's v3 lines are real output. `v3` was built in a scratch worktree (g++-13, the same `third_party` libraries) and run with v4 on `process`, `fsmSVT`, `vendingMachine` and `sub_platform1k`:
  - `vendingMachine` is identical;
  - `process` (138 assertions both) and `fsmSVT` (10 both): with D-002's rewrites applied to v3's lines, the two sets are equal; the order differs (D-001);
  - `sub_platform1k` (91 both) by F8 (D-021).
- **Found while documenting** (all documentation, fixed in H14):
  - README: `--version` was not documented, nor were `--dont-print-ass` and `--dump-trace-as-csv`; the metric variable is `pRepetitions`, not `pRepetition`; the grammar path read `src/antl4`; "Run default tests" said `ctest -V -R`; `--keep-vac-ass` was documented with a `<FILE>` it does not take.
  - harm-coi README: it named a CMake option `HARM_COI_YOSYS` that H11d removed (the yosys is now found by `cmake/HarmTools.cmake`); it did not say that predicates wider than 511 bits are dropped (F-L5).
  - Release notes: they stopped at D-027 and did not cover D-028 or H11b–H13.
- **Not changed, recorded as known limitations** in the release notes and the report: the `camellia` example's invalid XML, the reserved name `W`, and the formulas HARM cannot evaluate (all predate v4, H3 and H7 findings).
- **The report's figures** are TikZ in the `.tex` files; there is no `figures/` directory (the plan listed one).

## H16: `--check-dump-eval` file names (2026-10-08, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0)
The test was written first and committed failing in `92de07f` (5 files for 12 assertions, exit code 1 on the long name, no index).

| Test | Result |
|---|---|
| A1 `h16_check_dump_eval`: `x != y`/`x <= y`, `a && b`/`a & b`/signal `ab`, `!a`/`a`, and `a -> c` in two contexts give distinct files | pass: 12 assertions, 12 files, 12 index entries (before: 5 files) |
| A2 the same test: a 20-conjunct antecedent (an 854-byte assertion) followed by another assertion | pass: exit code 0, both dumped (before: exit code 1 at the long name) |
| A3 the same test: `index.json` names every `.csv` in the directory exactly once; each entry's `file`, `context`, `spot` and `sva` equal hand-written expected texts | pass |
| A4 the same test: every row of every file, recomputed in Python from the CSV trace (`->`, `|->`, `|=>`), equals the file the index maps the assertion to; five fields per row | pass, 12 × 8 rows (before: rows of shift-free assertions had two fields) |
| A5 full `ctest` on the Mac | 233 of 234; the exception, `h14_doc_coverage`, ran before the documents cited H16 and D-030 (it already failed on the branch's first commit, which added H16 to the status board). Re-run after the documents: `h14_doc_*` and the 24 `regression_*` baselines, 27 of 27. The H0 baselines are byte-identical |

- **Independence of the oracle (A4):** the checker evaluates the propositions itself and shares no code with HARM. Before the fix, its `|=>` rows were compared with HARM's existing `|=>` dump (whose rows were already well-formed): equal on all 8 rows.
- **Not tested:** the `"file": null` path (a file that cannot be opened). Nothing in the test can make the open fail once HARM has created the directory; the code path is a warning and an index entry.
- **Found while testing, not fixed:** Boolean `^` (`G(a ^ b -> c)`) is a temporal parse error; `x ^ y == 1` on integers works. `a ^ b`, listed in PLAN §H16 as a collision, does not collide: Spot prints it with parentheses.
- **Linux:** pending, as for the earlier milestones.

## H15: the proposition table, `--dump-prop-table` (2026-10-09, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0)
The tests were written first and committed failing in `359ba5c` (the option did not exist).

| Test | Result |
|---|---|
| A1 `h15_prop_table_xz`: the 23 propositions of `tests/input/h1b` (x/z values): every cell equals `--check-dump-eval`'s `Ant` column for `G(p -> k)` (generated from the table's texts, mapped back through H16's `index.json`) and the HARM values written by hand in `check_x_semantics.py` | pass, 23 × 2 cells |
| A2 `h15_prop_table_vcd`: the counter VCD twice (`--vcd-dir`), `--vcd-ss tb --clk clk --reset rst`, two contexts: every cell equals `--check-dump-eval`, and a VCD reader written in the test (its own parser; the values before each rising edge of `clk`; Python evaluation of the printed text) | pass: 46 propositions × 404 cycles; among them 10 `cnt ==` expansions and 30 `stim_state` range expansions (`>=`, `<=`, `&&`, 32-bit constants) |
| A3 the same test: `format`, `version`, `harm`, `sampling`, `length`; `traces` (both files, 202 cycles each); `segments` equal the reset intervals the test's reader finds (18 segments); the hand-written propositions (texts, domains `a`/`c`/`ac`/`dt`, sources, origin `rtl`); `en` given twice is one entry with domains `a, c, dt`; the `[dt]` numeric only in `unexpanded_numerics` | pass |
| A4 the same test: HARM's stdout with and without the option (timings masked: clock in messages, "Time to mine", the progress bar's seconds; the first comparison differed only in a progress bar's `0.002s`/`0.001s`) | pass, identical |
| A5 full `ctest` on the Mac | 236 of 236, including `h14_doc_coverage` with the new option in the README, the release notes and the report; the H0 baselines byte-identical |

- **Independence of the oracles:** check mode evaluates assertions through the template evaluator, not the table's code; the test's VCD reader and evaluator share no code with HARM. Before the tests were committed, the reader was compared with check mode on `en`, `rst`, `cnt == 4'b1111`, `cnt >= 3 && cnt <= 7`, `!en`: equal on all 202 cycles.
- **Mutation test:** values written one cycle late (`evaluate(t + 1)`): `h15_prop_table_vcd` fails on every changing proposition, against both oracles. `h15_prop_table_xz` passes, as expected: its trace has two identical rows, so it cannot see a shift (it pins the x/z values, the VCD test pins the timing).
- **Cost** (`bl_master10k`, its configuration without templates, 10,000 cycles, 20 propositions of which 9 from numerics): 2.20 s with the table, 2.14 s without; 203 KB.
- **Observed:** `--vcd-dir` concatenated `t1.vcd` before `t0.vcd` (the directory's order, recorded in PLAN §H15 "not in scope"); the table's `traces` records it.
- **Linux:** pending, as for the earlier milestones.

## H17: findings left open by H15 and H16 (2026-10-09, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0, ANTLR tool 4.13.2)
The tests were written first and committed in `807aed3`: `BitwiseBoolTest`, `h17_exclusion`, `h17_order` failing; `CheckDumpTest` passing (it covers a code path that already existed; F3 was a test gap).

| Test | Result |
|---|---|
| A1 `BitwiseBoolTest.valuesEqualTheReference`: 14 propositions (`a ^ b`, `a & b`, `a \| b`, `~a`, `~a ^ b`, `a ^ b ^ c`, `a & b \| c`, `a \| b & c`, `a ^ b & c`, `a ^ p`, `p & a`, `a ^ v`, `a & v`, `v \| b`) on 144 rows (all `a, b, c`; `p` 0/1/x; six 4-bit `v`, two with x), against a SystemVerilog reference written in the test (1-bit operands, zero-extension, true on a known 1 bit) | pass, 14 × 144 |
| A2 `BitwiseBoolTest`: each prints back as written and re-parses to the same values; `G(a ^ b -> c)`, `G(~a ^ b -> c)`, `G(a ^ v -> c)` print `always (... \|-> c)` and give the reference verdict; `(a && b) ^ c`, `!a ^ b`, `(a) ^ b` are errors; ten forms that parsed before (`(a)`, `!(a)`, `(a) == b`, `c && !(a)`, …) parse and print as before; `G(a & b -> c)` is still `G({a & b} -> c)`; Z3 against enumeration on 7 pairs (`a ^ b` ≡ `a != b`, `a & b` ≡ `a && b`, `~a` ≡ `!a`, `a ^ b` ≢ `a \| b`, …) | pass |
| A3 `h17_exclusion`: float `f` and int `i`: with `2E`, no `f == 2`; `2.0E` the same; `5E` (cycle 5 holds 7.25) excludes nothing; `2E,9.5E` with `5E` on `i` | pass (before: `f == 2` kept, the value at the excluded cycle index dropped) |
| A4 `CheckDumpTest`: the dump directory is a regular file; two assertions: no exit, a warning each, two `"file": null` records with context and texts | pass |
| A5 `h17_order`: `traces` in path order for `examples/multiTrace/csv` (6 files), `examples/process/traces` (20), and a VCD directory written `t1, t0, t2` | pass (before: `counter5, counter4, counter1, …`; `t2, t1, t0`); `regression_multiTrace`, `regression_process`, `regression_process_trace_end_sva` byte-identical |
| A6 full `ctest` on the Mac | 240 of 240, `h14_doc_coverage` included; the H0 baselines byte-identical |

- **Found by the full suite, fixed:** the first implementation of F1 was a semantic predicate in `proposition.g4` that looked at the neighbouring tokens. `Z3EquivalenceTest` failed (55 of 56 hand-labelled pairs parsed): `!(flag)` with a `bool` `flag` was a parse error. ANTLR ignores a predicate during prediction once a decision has consumed a token, so in `(a)` the "numeric in parentheses" alternative looked viable, won the ambiguity (lower alternative number), and then failed when the predicate was evaluated; `(a) == b` and `c && !(a)` failed the same way. F1 now marks the operand when the variables are typed (`«a,bit»`, a lexer token read only as a `logicAtom`; D-032), which adds no ambiguity. The forms that broke are now in `BitwiseBoolTest`.
- **ANTLR tool:** 4.13.2 from Maven Central (SHA-1 `7df86c341abb175a0f4b76a7845074cc45f82ff8`, equal to Maven's). Regenerating the unchanged grammars first reproduced the committed parsers byte for byte.
- **Recorded, not changed:** HARM's `!` binds looser than `^` and the comparisons: `!p ^ q` with `logic` operands reads `!(p ^ q)` (printed with the brackets), where SystemVerilog reads `(!p) ^ q`. It predates v4. For `bool` operands, `!a ^ b` is an error instead.
- **Linux:** pending, as the user decided.

## H18: operators bind, convert and print as in C and SystemVerilog (2026-10-09, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0, ANTLR tool 4.13.2, Icarus Verilog 12.0)
The audit (`doc/plan/h18_audit/`, 1,154 expressions against Icarus Verilog on `dev` @ `b05dcc7`: 387 differed or were rejected) was cross-checked with IEEE Std 1800-2017 and C11 (N1570); Icarus agreed with the standard on every case used. The tests were written first and committed failing in `290c1c3`.

| Test | Result |
|---|---|
| A1 `h18_operators_fixture`: 1,212 expressions (every pair of 17 binary operators; `! ~ - +` before each; every operator on 7 operand types; Boolean/number comparisons; chains; `x-1`; `inside`; widths; ternaries) against Icarus Verilog on 40 rows | pass: the 861 marked `ok` agree on every row (before: 241 failed or were rejected). 351 cases are marked H19 by written rules (shifts: E1/E2/E4; signed with unsigned: E3); 162 of them still differ, 189 already agree |
| A3 the same test, and `h18_operators_examples`: every printed proposition re-parses to the same values and prints the same text (the 1,212, and 449 propositions of the 29 example configurations) | pass (before: 5 fixture cases, e.g. `(!x) == y` printed `!x == y`, and `inside` sets re-ordering on every print) |
| A2 the H1 oracle (`PropositionOracleTest`, 1,000 4-valued expressions) unchanged | pass |
| A4 `OperatorPrecedenceTest`: 33 hand cases on 6 rows (the expected strings recomputed by a script that spells out each grouping: it corrected 7 of my hand-written strings); printing of 13 forms (value and text re-parse); functions in both positions | pass |
| A5 the same test: 9 pairs, Z3 against an enumeration of every 4-valued assignment of two 2-bit `logic` variables and a `bool` (512 rows) | pass: Z3 decides 8 (all agreeing with the enumeration, 4 equivalent, 4 not), `-p` on `logic` is Unknown (opaque by design) |
| A6 full `ctest` | 243 of 243; the H0 baselines byte-identical; `h14_doc_coverage` with H18, H19, H20, D-034 |

- **Trees unchanged:** comparisons and `!` are numeric operators now, but every expression that parsed before keeps its tree (a Boolean made a number and used as a Boolean is given back; a numeric ternary of two Booleans is the Boolean ternary): the H0 baselines, the H1 oracle and `--reduce equiv` tests are unchanged.
- **Found by the full suite, fixed** (first full run: 241 of 243):
  - `OpeTest`: `$past(v2,1) == $past(v2,2)` stopped the parser ("Calling top() on empty Stack"). A function's result follows its argument's kind ($past of a number is a number), and the new alternative order put it in a Boolean position. The handler now converts a function's result to its position's kind; `OperatorPrecedenceTest.functionsInBothPositions` covers `$past`, `$stable`, `$rose` in both positions.
  - `ClsTest` expected `v1 inside {[1:3]} ` with a trailing blank, which H18 removes on purpose (D-034); its four expected strings were updated.
- **Found while implementing, fixed:** H1's oracle failed twice when the bracketed Boolean ternary came before `numeric` in the `boolean` rule: `(c ? ~w8 : w8) == w8` was read as a Boolean ternary compared as a Boolean. The order is now `numeric` first (commented in the grammar).
- **Test fixes before the tests were committed:** the generator gave a float divisor the value 0 (division by zero is H19's E5); the E3 rule missed a narrow signed operand with an unsigned one in arithmetic (`u - s`). Both were corrected in the generator, and the fixture regenerated, before `290c1c3`.
- **Mutation test:** the old precedence of `!` (the Boolean `!` before `numeric` in the grammar) makes `h18_operators_fixture` fail 23 cases (21 prefix, 1 `inside`, 1 round trip).
- **The `parser` label** (`ctest -L parser`, 41 tests, 4 min 15 s on the Mac) runs the language's tests while iterating; the full suite runs before review (developer guide).
- **Linux:** pending, as the user decided.

## H19: evaluation and conversions as in SystemVerilog (2026-10-09, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0, Icarus Verilog 12.0)
The tests were written first and committed failing in `4634c49`.

| Test | Result |
|---|---|
| A1 `h18_operators_fixture` with H18's 351 `H19:` exemptions removed (1,212 expressions) | pass (before: 162 failed) |
| A2 `h19_evaluation_fixture`: 2,337 expressions (signedness on 12 operand types × 13 operators; shifts by 0 … width + 3, by variable and negative amounts, `<< >> <<< >>>` on 11 types; divisions with zero divisors; x/z in arithmetic; literals) on 48 rows with x/z in the 4-state variables, against Icarus Verilog under HARM's x/z rule (D-011) for top-level comparisons | pass (before: every case, the trace's `int unsigned` column could not be loaded) |
| A3 the same tests: every printed proposition re-parses to the same values and text | pass |
| A4 `ConversionH19Test`: casts keep the sign; a 40-bit signed logic; CSV `int unsigned`, 4-state `integer`/`time`; no exit on `int`/`logic` division by zero, shifts by 100 and by -1; context width of a shift; `>>` logical, `>>>` arithmetic | pass |
| A5 full `ctest` | 245 tests: 243 passed at first; `ConvTest` and `TraceTest` failed, both because they encoded the replaced behaviour (below); after updating their expectations, both pass. No HARM code changed after the full run. The H0 baselines are byte-identical |

- **Context-determined widths** (IEEE 1800-2017 §11.6, §11.8.2) were needed and are not in the plan's text: with operands extended from their own width, `q << am == 0` and `q + r == 5'd16` need the comparison's width carried down to its operands. Comparisons, conditions, `?:`, `inside` and `===` give their width and signedness to context-determined operands (`PropositionParserHandler::toContext`). Before, HARM got `+` right by keeping carry bits until a comparison truncated them.
- **Decimal literals are 32 bits** (§5.7.1; before, 64): with context widths, a 64-bit `0` made `ig + ig < 0` and `it << 31 < 0` 64-bit operations.
- **Z3 (H2's encoding)** updated with the evaluator: operand extension from the own width, whole-x arithmetic, and every integer width up to 64 encoded exactly. Without the last change, 32-bit literals made most integer comparisons opaque: `Z3EquivalenceTest`'s pair `!(flag)` ≡ `flag == 0` became "Unknown" (caught by the test).
- **Tests whose expectations changed, by the approved decisions:**
  - `ConvTest` used C's usual arithmetic conversions as its oracle; Q1 replaced them for every operation. Its expected values are now computed by a SystemVerilog model in the test (§11.8.1–11.8.2: signed only if both are, the wider width, extension from the own width, "sign-extended only if the propagated type is signed"). The three failing cases (`uint32 0 > int64 -2`, `int32 MIN + uint64 -2`, `uint64 + int32 -2`) were checked with Icarus Verilog: SystemVerilog gives HARM's new values.
  - `TraceTest` read a VCD `integer` as a 2-valued `int`; Q4 makes it a 4-state signed 32-bit `logic`.
  - `ConstantsTest` and `h17_exclusion` expected the old literal printing (`0xff` as `255`, `2.0` as `2`); Q5.
- **Icarus Verilog pitfalls found** (the generator avoids them): `(e) ? 1 : 0` with an x condition gives x, not 0 (an `if` is used); `$isunknown(ch + ch)` returns 1 for a 2-state `byte ch = -111` (an Icarus bug; `(^(e)) === 1'bx` is used).
- **A test bug fixed before the commit:** the generator gave a float divisor the value 0, and bitwise cases `a & b < 0` read as `a & (b < 0)` (D-034); both corrected before `4634c49`.
- **Performance** (`--max-threads 1`, median of 3, `dev` @ `d1be73b` built in a worktree against H19): `bl_master10k` 130.8 s → 131.5 s (+0.6%); `sobel1k` 79.7 s → 82.1 s (+2.9%); `process` 0.015 s → 0.015 s; `nonBoolDT` 0.076 s → 0.082 s. A first version was 61% slower on `bl_master10k`: every logic comparison built extended copies of its operands (the profile: 512-bit masks and shifts in `operandAt`); comparisons and arithmetic now convert each operand once (`valueAt`), bitwise operators extend fully only with x/z. `Z3EquivalenceTest`'s soundness cases: 11.0 s and 16.9 s on `dev`, 15.0 s and 20.0 s now (exact integers of every width).
- **Found, not fixed** (release notes, known limitations): `warning.log`/`error.log` are JSON arrays rewritten at their end on every message; in `build-mac` the warning log had grown to 21,636 lines and slowed `Z3EquivalenceTest` 15-fold (it emits about 10,000 warnings per run).
- **Linux:** in Docker on the Mac (below); the real Linux machine is still pending.

### H15–H19 on Linux x86_64, in Docker on the Mac (2026-10-09)
- **Environment:** a `linux/amd64` container (Ubuntu 22.04.5, g++ 11.4.0, CMake 3.31.1) run by Docker Desktop with Rosetta on the Mac (about 80% of native speed on a CPU-bound check). The libraries and test tools (ANTLR, Spot, Boost, Z3, Verilator, Icarus, yosys) were built by HARM's own `third_party` scripts inside the container; HARM is built from a clone of the local repository (tracked files and tags only, no macOS build). The scripts are kept outside the repository (scratch), not committed.
- **Result at `a7146b5` (H19, which contains H15–H18):** 244 of 245 tests pass, 1 skipped (`h14_report_builds`: no LaTeX in the image). Total ctest time 2,613 s; `ImplicationTest` 1,941 s (under its 3,600 s timeout); `h12_structs_count` passes (1,839 assertions: macOS arm64 and Linux x86_64 still agree after H18 and H19); `h18_operators_fixture`, `h19_evaluation_fixture`, the H1 oracle and `Z3EquivalenceTest` pass.
- **Environment issues met and fixed** (none in HARM):
  - a transient DNS failure in the container during the library build (resumed);
  - harm-coi pins `pyslang==12.0.0`, whose wheels need Python 3.11 or newer; Ubuntu 22.04's `python3` is 3.10, so the harm-coi venv uses Ubuntu's `python3.11` package (3.11.0rc1). **The Linux machine (also Ubuntu 22.04) needs a Python ≥ 3.11 for harm-coi's environment too;**
  - `tests/coi/check_coi.py` needs `jsonschema` in the system Python (`python3-jsonschema`);
  - `h11_version` needs a git checkout (a `git archive` export printed `HARM unknown`).

  After the last two fixes, the 8 tests they affected pass (`coi_valid_*`, `coi_invalid_documents`, `h11_version`).
- **Not the Linux machine:** an emulated CPU and another kernel, and none of trivergence's data or tools.

### H19 on AssertLLM2, on the Mac (2026-10-10)
- **Setup:** `eval/run_eval.py` with the committed manifest (its RTL paths pointed at the Mac's copy of the data), trivergence's AssertLLM2 data at `f66fd20` and the traces copied from the Linux machine; configurations C6 and C7, timeout 600 s. Three runs: the committed Linux results (`eval/results/assertllm2/results.csv`, HARM `v3-154-gc1735ca`), `dev` before H18 (`b05dcc7`, built in a worktree) and H19 (`a7146b5`; the binary prints `v3-255-g4634c49 (dirty)`, built from the working tree before the commit).
- **Result:** the three runs agree on every design and configuration: the same number of assertions, the same coverage, the same three timeouts (`aes_cipher` C6 and C7, `uart_to_bus` C7). H13–H19 change nothing on these designs, which use unsigned logic, comparisons and Boolean operators. Only the counts were compared (`run_eval.py` keeps no assertion text).
- **Times** differ (H19 faster on most runs) but are not comparable: the two Mac builds were configured differently and ran one after the other; the benchmark above is the measurement.

## H21: leftovers from H19 (2026-10-10, macOS 15.3.2 arm64, Homebrew g++-13 13.3.0)
The tests were written first and committed in `8c69628`: `LogTest.appendCostDoesNotGrowWithTheFile` failing; `sameBytesAsBefore` and `unterminatedFileKeepsTheOldBehaviour` passing (they pin the bytes the old code writes).

| Test | Result |
|---|---|
| A1 `LogTest.appendCostDoesNotGrowWithTheFile`: 2,000 warnings on a `warning.log` of 50,000 records, under 2 s, one valid array of 52,000 records | pass, 0.07 s (before: 602.5 s, failing) |
| A2 `LogTest.sameBytesAsBefore`: three warnings and two errors (one with `errno`) give the old code's bytes, times aside | pass, before and after |
| A3 `LogTest.unterminatedFileKeepsTheOldBehaviour`: a file cut after a record's first line, one ending `x]`, one ending `]` without a newline: the last line replaced, as before | pass, before and after |
| A4 the earlier `LogTest` tests; full `ctest` on the Mac | pass (the concurrency tests: 8.0 s each before, 0.25 s and 0.04 s now); 245 of 245 in 1,910 s, `h14_doc_coverage` included; the H0 baselines byte-identical |

- **L2:** the Z3 comment on division now gives the reason it stays opaque (Z3's division by zero gives all ones or ±1; HARM gives 0 or x, D-035). No code change.
- **L3:** `.gitignore` ignores `build-*/`; no tracked path matches it.
- **Linux:** not scheduled (the user, 2026-10-10).

## H22: hints from the RTL, `harm-coi --hints` (2026-10-11, macOS 15.3.2 arm64, Python 3.12, pyslang 12.0.0)
The tests were written first and committed failing in `cfeed68`: `tools/harm-coi/tests/test_hints.py` (B1–B4: 30 failing, the 36 earlier tests passing), `tests/coi/check_hints_mine.py` (B5), the hand-written `expected_hints.txt` of the 7 fixtures, the schema and the independent oracle. The default output of `dev` @ `0663902` was stored in `tools/harm-coi/tests/data/h22_default` before any change.

| Test | Result |
|---|---|
| B1 roles and `control` on the 7 fixtures (counter, arbiter, fsm, hier, multipath, structs, constructs), equal to the hand-written expectations | pass |
| B2 placement and classes on the same; `--reset`; the emitted configuration (`all` and `placement`) | pass |
| B3 `hints.json` valid against `hints.v1.json`; `coi.json` and `--emit-config` without `--hints` byte-identical to `dev` | pass, 7 of 7 |
| B4 the independent oracle (`tests/coi/hints_oracle.py`, from `coi.json` alone) on the 7 fixtures, and on all 21 designs of the miner portfolio's corpus (its `scripts/h22_oracle_corpus.py`, the portfolio's harm-coi arguments) | pass; 21 of 21 agree |
| B5 `h22_mine_*` (`ctest -L coi`): HARM mines with the `all` and `placement` configurations; every consequent reads a comb, state or unknown signal; with `all`, `|=>` consequents read a state signal and `|->` ones a comb or unknown signal | pass, 7 of 7 (counter 6 and 8 assertions, arbiter 47 and 42, fsm 49 and 38, constructs 24 and 13, structs 0 and 0) |
| B6 the portfolio's `refine --miner harm --hints none|placement|all` (its `tests/test_h22_hints.py`): `none` is today's configuration byte for byte; hints in the record and provenance; other miners refuse it | pass, 5 of 5 |
| `ctest -L "coi|regression"` | 157 of 157 (the H0 baselines byte-identical; HARM's C++ is unchanged) |

- **Deviations** (D-036): an input's depth-0 copies are `comb`, not `input`; a consequent predicate keeps `c` besides its domains; `--reset` must name a visible top input.
- **Findings, not caused by H22** (the configuration of `dev` fails the same way, and B5 accepts a failure only then):
  - `hier`: HARM rejects the configuration: "The keyword W is reserved (in variable declaration): W" (a parameter named `W` is dumped as a signal);
  - `multipath`: no RTL predicates, so HARM stops: "DT placeholder domain is empty!" (with `all`, no template is written and HARM mines nothing, exit 0);
  - HARM writes no `--dump-assertion-info` file when mining yields nothing to qualify.
- **On the corpus** (B4's run): most predicates read internal signals, so placement makes few antecedent-only (e.g. sha3 2 of 29, ima_adpcm_decoder 7 of 110, constructs 8 of 9; 0 on uart, uart_to_bus, gaussian, srdy); the templates are the larger change.
- **Measurement** (Q4, reported): the miner portfolio's `scripts/h22_measure.py` at `6c03d84` (branch `ms/C1-proof-cache`), output `runs/h22/measure/h22.md`. HARM through `refine`, 2 rounds, 100 proofs per round, mining budget 600 s, structure `filter` and `io`, on the 8 RTL fixtures and the two P1 pilot designs; 60 of 60 runs. First-round precision (PROVEN of proved) and final PROVEN, for none / placement / all:

  | design | structure | none | placement | all |
  |---|---|---|---|---|
  | arbiter | filter | 9/15, 10 | 9/15, 10 | 18/23, 18 |
  | arbiter | io | 8/11, 7 | 8/11, 7 | 17/20, 17 |
  | counter | filter | 1/3, 2 | 1/3, 2 | 1/4, 9 |
  | fsm | filter | 8/9, 8 | 8/9, 8 | 27/31, 25 |
  | fsm | io | 3/7, 2 | 3/7, 2 | 1/5, 2 |
  | wide | filter | 1/1, 1 | 1/1, 1 | 1/2, 1 |
  | sha3 | filter | 45/100, 101 | 45/100, 101 | 50/100, 103 |
  | sha3 | io | 31/100, 90 | 31/100, 90 | 21/100, 65 |
  | ima_adpcm_decoder | filter | 19/100, 10 | 19/100, 10 | 17/100, 13 |
  | ima_adpcm_decoder | io | 11/100, 10 | 11/100, 9 | 7/100, 10 |

  - `placement` only removes candidates: the same mined set as `none` on arbiter, sha3 and ima_adpcm_decoder in `filter` (no input-only predicate reached a consequent); in `io` on ima_adpcm_decoder 181 of 1409 removed, all ranked below the 100 proved.
  - `all` (the templates): in `filter`, final PROVEN up on every design that mines (arbiter 10 → 18, counter 2 → 9, fsm 8 → 25, sha3 101 → 103, ima_adpcm_decoder 10 → 13, wide equal); in `io`, mixed (arbiter 7 → 17, sha3 90 → 65, fsm and ima_adpcm_decoder equal).
  - Nothing to measure (all 6 configurations, not caused by H22): counter in `io`; hier and multipath (the findings above); structs (HARM mines 0); constructs (HARM's only assertions read the reset, which the portfolio drops as vacuous under `disable iff`); wide in `io`.

## H23: signals named after HARM keywords (2026-10-12, macOS 15.3.2 arm64, Apple clang, Python 3.12, pyslang 12.0.0)
The tests were written first and committed failing in `ae98aa9`: `tests/keywordNameTests.cc` (R3, R4), the fixture `tests/input/h23/keywords` (R1: signals and a parameter named `X`, `W`, `G`, `F`, `R`, `next`, `true`, `false`, `substr`), `tests/coi/check_keywords_mine.py` (R2, R5) as ctest `h23_mine_keywords` and `h23_mine_hier`.

| Test | Result |
|---|---|
| R3 the parser: a trace with keyword-named variables parses; `\name ` is the variable for every keyword name; bare `true`/`false` stay constants; a bare keyword-named variable in a proposition is an error naming the escape; `X`, `F`, `W`, `R`, `until`, `next`, `nexttime` read the same with or without variables named after them | pass (`KeywordNameTest`, 7 tests) |
| R4 SVA prints the plain name; HARM's own syntax prints `\name ` and reads back to the same assertion | pass |
| R1, R2 `keywords`: harm-coi writes the escaped names in its propositions; HARM mines (28 assertions with `--hints all`), every SVA reads only the design's signals by their plain names; `W |=> next`, `G == 2'b11 |-> R`, `W |-> true` and an assertion with `F` in its consequent are found | pass |
| R5 `hier`: HARM gets past the declaration of the parameter `W` and stops as on `multipath` ("DT placeholder domain is empty!": no RTL predicate) | pass |
| harm-coi pytest (with `test_keywords.py`: harm-coi's keyword list equals HARM's header) | 68 passed |
| R6 `ctest -E ImplicationTest` (254 tests: unit, parser, coi, regression, the H0 baselines byte-identical) | 253 of 254, then 254: `h14_doc_coverage` found H22's and H23's entries missing from the release notes, the report and the developer guide (H22's slipped through its own review); added, the doc tests pass |

- **Deviation found while writing the tests** (D-037, the plan): `hier` has no RTL predicate, so H23 removes its stop but it still mines nothing; R5 says so. The fixture `keywords` gained three registers whose conditions read `F`, `R` and `true`: harm-coi makes propositions only of signals that conditions read, so without them those signals could never be consequents.
- **Fixed in a test, not in HARM:** R3's comparison of operators printed SVA, which has no release operator; it compares HARM's own syntax instead.

## H24: relations from the RTL, harm-coi's default with `--hints` (2026-10-13, macOS 15.3.2 arm64, Apple clang, Python 3.12, pyslang 12.0.0)
The tests were written first and committed failing (`5fa4ad8`, then one failing commit before each change: `cd5caad`, `14636f6`, `a7689c4`, `355b9a7`, `139e255`, `25a3244`, `eaab12c`, `00d122a`): `tools/harm-coi/tests/test_relations.py` (R1–R3 and the switch), `tests/coi/check_relations_mine.py` (R4–R6, R10) as the 13 ctests `h24_*` on the fixtures `tests/input/h24/{alu,updown,regbank,pipemul,satacc}` (copies of the miner portfolio's D1 designs and golden traces).

| Test | Result |
|---|---|
| R1–R3 harm-coi on hand-written RTL: relations from `<=` / `assign` with SystemVerilog's widths (masks, widened operands of `*` and `<<`, conditional expressions parenthesised under `$past`), none from the reset branch, caps; both polarities of 1-bit reset-value flags; `x`/`!x` for assigned-only flags; `$fell(R)` / `$rose(R)` with `--reset`; `$stable(x)` for registers held under a condition; no proposition mixing the reset (`rst \|\| clr`); signals wider than 511 bits dropped; origin `rtl-relation` | pass (harm-coi pytest: 85 passed) |
| The switch (sign-off): with `--hints` and `--emit-config` relations are on; `--relations` changes nothing; `--no-relations` writes the output before H24; without `--hints`, no relations and no error; `--relations` without `--hints` is an error | pass |
| R4 every unconditional relation holds at every cycle of the golden trace after reset (an independent Python evaluator of the VCD, not HARM), 5 fixtures | pass (`h24_relations_oracle_*`) |
| R5, R6, R10 HARM mines `op == 3'b1 \|-> r == … a - b …` and `!rst \|=> y == $past(r)` (alu), `… down \|=> unf` and `… up \|=> ovf` (updown), `$fell(rst) \|-> cfg1 == 8'b1010` (regbank), the counter's increment from its relation (updown), `!rst \|=> m2 == $past((a1 + 16'b0) * b1)` and the fixed antecedents not cone-filtered in `filter` mode (pipemul), `$stable` and the clear relation (satacc) | pass (8 ctests) |
| R7 without relations (no `--hints`, or `--no-relations`) the output and the H0 baselines are unchanged | pass (`ctest`: 268 of 268, coi 120 of 120) |
| R8 (portfolio, container) the adapter keeps `$fell(rst) \|-> cfg1 == …` and `!rst \|=> …`, drops `rst \|=> …` and `rst \|\| clr \|=> …`; OpenFPV proves the kept `$fell` assertion on `regbank` and refutes it on `regbank/B01`; HARM's ranges over the signed `acc` hold on satacc's golden trace under OpenFPV's trace check | pass (`tests/test_h24_adapter.py`, `tests/test_h24_container.py`: 2 passed) |
| R9 D1 (49 bugs, 12 designs; portfolio, with C2's grouped proofs): HARM with relations catches 34 of 37 tuned and 11 of 12 held-out bugs, 45 of 49 (HARM without: 14 of 37); no bug HARM caught before is lost. Per category: ctrl 10/10, data 5/8, timing 8/8, proto 5/6, reset 8/8, corner 9/9. Missed: fifo/B04 (a memory with a variable index), satacc/B01, satacc/B04 (sign extension), skidbuf/B01 | measured (`runs/d1/h24-final3-20261013` in the portfolio) |
| R9 D1b (the bug as the design, judged against the golden one): 30 of 37 tuned and 10 of 12 held-out, 40 of 49 (HARM without: 12 of 37), median first rank 5.5, mean precision 0.12; no bug lost | measured (`runs/d1/h24-hunt-final3-20261013`) |
| R9 cost (P1's designs, `filter`, 90-minute cap): loop time without / with relations: sha3 33.6 / 84.2 min, uart 25.5 / 33.5, ima_adpcm_encoder 35.2 / 38.0 (both stop on the mining timeout in round 2); assertions kept 181 / 1,131, 160 / 521, 613 / 718; held-out mutants caught 1 of 6 / 5 of 6 | measured (`runs/p1-h24-cost4`) |

- **Deviations from the plan:** Q6's numerics were tried (contiguous clustering, value deltas) and dropped (the user, 2026-10-13): on D1 they caught nothing the relations missed and added 19% candidates; R11 (a signed cluster) went with them, and its container check became "HARM's ranges over a signed variable read the same in OpenFPV" (no bug: they do). Conditional relations and `$stable` got their own single-cycle decision trees (domains 6, 7, `dtLimits="1D,2W,2A,-0.1E,U"`): in the timing classes they made ima's mining go from 215 s to over 900 s. Relations reading a signal wider than HARM's 511 bits are dropped (sha3).
- **HARM changes (C++):** in COI `filter` mode a proposition written in a template is not cone-filtered; no `!!x` among the decision tree's candidates.
- **Switch:** opt-in during H24, harm-coi's default from 2026-10-13 (the user, on the D1 and cost results above); H22's placement test passes `--no-relations` to keep testing H22 alone.
- **Found, not changed:** harm-coi turns a signed RTL comparison (`sum > 13'sd2047`) into an unsigned one (`sum > 13'd2047`) (D-038).
- **Fixed at sign-off:** the report had not built since `2ff8ecb` (an unescaped `$stable` in the release-notes section; `h14_report_builds` failed); fixed, it builds (27 pages).

## H25: signed RTL conditions and relations, `$signed`/`$unsigned` (2026-10-13, macOS 15.3.2 arm64, g++-13, Python 3.12, pyslang 12.0.0, Icarus Verilog 12.0)
The tests were written first and committed failing (`f60982b`): `tools/harm-coi/tests/test_signed.py` (S1), `tests/oracle/gen_h25_fixture.py` and `fixture_h25` as ctest `h25_signed_fixture` (S2), ctests `h25_relation_satacc` (S3) and `h25_mine_satacc` (S4) on H24's `satacc` fixture, the portfolio's `tests/test_h25_container.py` (S6).

| Test | Result |
|---|---|
| S1 harm-coi: `$signed(sum) > 13'sd2047`, `$signed(sum) < -13'sd2047`, `$signed(acc) == -12'sd3` (a negative reset value); an unsigned constant keeps the comparison unsigned (`sum > 13'd5`); always-true comparisons dropped; relations with sign extension, signed comparison, signed `>>>`, `$unsigned(sum) >> 1`; designs with no signed signal unchanged | pass (harm-coi pytest: 92) |
| S2 `$signed`/`$unsigned` on H19's trace (C integers, signed and unsigned logic, `integer`, `time`, x/z bits): 163 expressions (alone, in comparisons, arithmetic, `>>>`, extension, nested, selects, concatenations, `?:`, variable shifts) equal Icarus Verilog's values; each printed text re-parses to the same values and prints the same | pass (163 of 163) |
| S2 (added after the implementation) Z3: 9 pairs with sign casts, every 4-valued assignment of a 2-bit and a 3-bit variable: no unsound answer, no bad counterexample, the 6 true equivalences proved | pass (`Z3EquivalenceTest.signCastsOnAllAssignments`) |
| S3 the sign-extension relation `sum == (($unsigned($signed(acc) + 13'sd0) + $unsigned($signed(x) + 13'sd0)) & 13'd8191)` is written; it holds on the trace by the independent evaluator and by HARM's own evaluation (new in H25, for every unconditional relation) | pass |
| S4 HARM mines with the signed conditions (`$signed(sum) < -13'sb11111111111 \|=> sat`) and the relation (`!rst \|-> sum == …`) | pass |
| S5 the H0 baselines and every earlier test unchanged | pass (`ctest`: 271 of 271; `h14_doc_coverage` had run before the documents were written, then passed) |
| S6 (portfolio, container) the propositions pass the SVA subset check; OpenFPV's trace check agrees with HARM on `satacc`; the relation is PROVEN on `satacc` and CEX on `satacc/B01` | pass (6; they needed no portfolio change, so they passed when written) |
| S7 (portfolio) D1 with HARM and relations, against H24's run (`runs/d1/h24-final3-20261013`): 46 of 49 (was 45); gained `satacc/B01`, none lost; still missed `fifo/B04`, `satacc/B04`, `skidbuf/B01`. L2-only translation 24 (was 23). D1b: 41 of 49 (was 40), gained `satacc/B01`, none lost; median first rank 5.0 (was 5.5), mean precision 0.12 (unchanged). D1 11 min, D1b 25 min (most proofs from the C1 cache) | measured (`runs/d1/h25-20261013`, `runs/d1/h25-hunt-20261013` in `~/miner-portfolio-h24`) |

- **Found while implementing, fixed (test first):** the first rendering of a sign extension, `($signed(x) + 13'sd0)`, sat in the relation's unsigned context (the mask), where SystemVerilog and HARM (D-035) zero-extend: HARM evaluated it false on 289 of 502 samples, while H24's trace oracle (unbounded integers) called it true. It is now `$unsigned($signed(x) + 13'sd0)` (a function's argument is self-determined); S1's two expectations written with the same mistake were corrected, and S3 now also checks HARM's evaluation (it fails on the old rendering, checked).
- **Added to the plan's scope:** the RTL's own `$signed`/`$unsigned` calls are translated (S1's `$unsigned(sum) >> 1` needed it; before H25 every system call was dropped).
- **Not H25's, recorded (D-039):** HARM's `?:` with an x condition takes the else branch (D-011) where SystemVerilog merges the branches (S2's case uses a 2-valued condition); `-w'sdN` is a unary minus, opaque to Z3 (sound); a constant assigned outside a reset branch (`acc <= -12'sd2047`) gives no proposition, which is why `satacc/B04` (saturation at −2048) is still missed.
- **Found after the merge, fixed:** the five `satacc` ctests (three of H24, two of H25) wrote to one directory, so under `ctest -j8` they could fail together (1 of 4 parallel runs on `dev`); `check_relations_mine.py` now uses one directory per invocation: 0 failures in 12 parallel runs.

## H26: constants assigned outside a reset branch (2026-10-14, macOS 15.3.2 arm64, g++-13, Python 3.12, pyslang 12.0.0)
The tests were written first and committed failing (`60b200e`: `tools/harm-coi/tests/test_constants.py` (C1), ctest `h26_mine_satacc` (C2); then for (a) the limit in `test_relations.py`).

| Test | Result |
|---|---|
| C1 harm-coi: a registered constant under a condition gives `x == c` in domain 7 (`acc == 12'd2047`), a negative one of a signed target `$signed(acc) == -12'sd2047`, a combinational one domain 6 (`y == 8'd5`, `y == 8'd9`); a constant signal (`assign k = 4'd3`) nothing; a reset value assigned again gains domain 7, written once; a target with 9 distinct constants none, `-v` says why; `--no-relations` none | pass (harm-coi: 98) |
| C2 HARM mines `… \|=> $signed(acc) == -12'sb11111111111` and `… \|=> acc == 12'b11111111111` on `satacc` | pass |
| C3 the H0 baselines and every earlier test unchanged | pass (`ctest`: 272 of 272) |
| C4 (portfolio) D1 and D1b with HARM and relations, against H25 (`runs/d1/h25-*` in `~/miner-portfolio-h24`) | D1 46/49, D1b 41/49: no change. HARM mined the negative saturation in round 0, and OpenFPV refuted it: a counterexample with `clr` high in the same cycle; the true guard `en && !clr && $signed(sum) < -13'sd2047` has three propositions, the relation trees allowed two |
| (a) the relation trees take three (`1D,3W,3A`; the user, 2026-10-14), measured | below |

**(a), measured** (HARM `ms/H26-constants` + the limit, `exp/H26-3A`; the portfolio as in C4):
- Mining, HARM alone on the machine, the same configurations with each limit: sha3 39.9 / 38.9 s, ima_adpcm_encoder 294.3 / 291.7 s, uart 10.7 / 11.2 s, D1 `satacc` 0.4 / 0.5 s, `traffic` 39.4 / 39.6 s; assertions +6, +5, +6, +2, +2.
- D1: **47/49** (gained `satacc/B04`, none lost; the final set has `!clr && $signed(sum) < -13'sb11111111111 && en |=> $signed(acc) == -12'sb11111111111`); 10.4 min (9.7 with two); candidates over D1 3,389 (3,345). Still missed: `fifo/B04`, `skidbuf/B01`.
- D1b: 41/49, no change (one round per bug, D1b's Q1: the three-proposition guard needs the counterexample of a first round); median first rank 5.0, mean precision 0.115 (0.120).
- The C4 cost run on P1's designs reused cached proofs, so it is no cost measure; its assertion counts (sha3 1,069, uart 511, ima 720) are within 6% of H24's.

- **Found:** `--reduce implies --atom-premises` is not the bottleneck of a D1 run; C1's cache audit is (22.6 of 28.2 loop-minutes with a warm cache; the portfolio's W1 now skips it in development runs).

## H27: pinned and checked third-party downloads (2026-10-15, macOS 15.3.2 arm64 and Ubuntu 22.04 x86_64)
The tests were written first and committed failing (`1e21d0a`); the implementation is `163e021`.
- **`third_party/fetch.sh`:** `fetch <url> <sha256> <file>` downloads over HTTPS with the certificate checked (curl, else wget; curl also takes `file://` for the tests). It keeps the file only if its SHA-256 matches, and otherwise fails, naming both values.
- **Checksums:** Spot 2.9.7 (now over https), Boost 1.83.0 (its value matches the one boost.io publishes), Z3 4.13.4, Verilator 5.052, Icarus `v13_0`, yosys 0.69. The values are from the downloads of 2026-10-15, written into each script.
- **antlr4:** the checkout of tag `4.13.2` must be commit `cc82115a4e7f53d71d9d905caa2c2dfa4da58899`, so a moved tag is refused.
- **Errexit:** `set -euo pipefail` in every script. Boost's clang probe no longer uses `grep -q`, which under pipefail could read as false.
- **`install_all.sh`** stops at the first failing script and names it.
- **Tests:** `h27_fetch`, `h27_pins` and `h27_install_all_stops` pass.

**T4, fresh installs from a clone of the branch:**

| | macOS (arm64, g++-13) | Linux (Ubuntu 22.04, 32 cores, cmake 3.31; trivergence's session) |
|---|---|---|
| `install_all.sh --no-tools` | exit 0, 656 s | exit 0, 386 s (with another job running) |
| antlr4 | "HEAD is now at cc82115a4 … prepare release 4.13.2" | the same |
| HARM | builds, `HARM v3-331-g163e021` | builds, `HARM v3-331-g163e021` |
| H27's tests and `h11g` | 4/4 | 4/4 |

- **Why** (from the plan): trivergence's first image build of the miners failed late, as a CMake error, because `wget` was missing and `install_all.sh` went on. Its second build, with the portfolio's recipe running each script with errexit, succeeded.
- **HARM's fast tests** (`ctest -LE slow`) on the fresh macOS build passed (1,587 s), except `h14_doc_coverage`: H27 was not yet in the release notes and the report. Both are updated (the report's sources; the PDF is rebuilt with a release, as since H21), and the check passes.

## H28: harm-coi's default timescale (2026-10-15, macOS 15.3.2 arm64, Python 3.12, pyslang 12.0.0)
The test was written first and committed failing; the change is one argument.
- **Why:** trivergence's F7 tools run (its finding F7-F2). harm-coi failed on AssertLLM2's `i2c_slave` with "design element does not have a time scale defined but others in the design do" (3 errors), because some of its files declare a `timescale` and the others do not. Reproduced on the Mac.
- **Change:** `frontend.elaborate` passes slang `--timescale 1ns/1ps`, the default for a file without one, as trivergence (`triad_core.rtl_files.slang_args`) and OpenFPV do. A file's own `timescale` still governs it.
- **Tests:**
  - `tests/test_timescale.py`: two files, one with `` `timescale 1ns/1ps `` (and one with `1ps/1ps`) and one without; both elaborate. They raised `FrontendError` before.
  - harm-coi's whole suite: 100 passed.
  - On `i2c_slave` itself the 3 errors are gone.
- **Release notes and report** list H28 (`h14_doc_coverage` passes).

**H27 and H28 signed off by the user 2026-10-15** ("Sign off all three": H27, H28 and the miner portfolio's GoldMine fix); merged into `dev`.

## H29: the pairs of `--reduce implies` (2026-10-15, macOS 15.3.2 arm64)
The tests were written first and committed failing (`b5e9a92`).
- **Why:** trivergence's F7 tools tests time out (600 s) for harm and harm-rel on AssertLLM2's `i2c_slave`. On Linux with no budget HARM took 642 s, 607 of them in `--reduce implies` (5,710,870 pairs among 6,481 assertions). Any shared atom linked a pair, and the reset that most antecedents read linked nearly all of them.
- **Change:**
  - `reduceByImplication` checks only the pairs sharing a consequent atom, or whose consequent atoms a proved fact links. It counts them exactly in O(n) memory and stores them only up to the cap.
  - `--implies-max-pairs N` (default 2,000,000; 0: no cap): above N the step is skipped for that context, HARM says so, and the equivalence step's result is kept.
  - `--dump-assertion-info` gains `"implication": {context: {pairs, maxPairs, skipped, dropped, seconds}}`.
- **Measurement first** (a scratch build counting both pair sets; through the miner portfolio's adapter on its corpus, 8 fixtures and 12 D1 designs, harm and harm-rel):
  - the new filter keeps the same sets in all 40 runs; total time 210 s → 76 s; the corpus's largest case, traffic (harm-rel), 305,674 → 58,875 pairs and 94 → 26 s;
  - checking HARM's finite model before Spot's automata gave the same sets but was slower (365 s in total): not done.
- **i2c_slave** (trivergence's inputs: `config.xml`, `coi.json`, 3 golden VCDs; its command, 4 threads):

| | pairs | step | total | dropped | kept |
|---|---|---|---|---|---|
| `bf490b0` (Linux, trivergence) | 5,710,870 | 607 s | 642 s | 1,831 | 4,650 |
| `bf490b0` (Mac) | 5,710,870 | 479 s | 509 s | 1,831 | 4,650 |
| H29 (Mac) | 1,192,278 | 70 s | 99 s | 1,744 | 4,737 |

  H29's kept set contains `bf490b0`'s 4,650 and 87 more (implications whose consequents share no atom, through vacuity or facts). Nothing it keeps less. Under the cap, so reduced.
- **The default cap:** at least 2× the corpus's largest count under the new filter (58,875) and below what `i2c_slave` needed before (5.7 M): 2,000,000. At `i2c_slave`'s rate it bounds the step at about 2 minutes on the Mac and 3.5 on trivergence's Linux.
- **Tests:**
  - `h29_implies_pairs` (`tests/input/h29`, where every antecedent reads `!rst` or x1..x3): 58 pairs checked of 184 that share any atom, counted from `--reduce equiv`'s output; cap 1 skips and keeps `--reduce equiv`'s 20; cap 0 and cap 58 give the same 10 as no cap;
  - `h29_needs_reduce_implies`;
  - H3's and H3b's expected sets unchanged;
  - `ctest` on macOS: 277 of 277 passed;
  - the miner portfolio's corpus with this binary: the same kept sets as `bf490b0` in all 40 runs.
- **Release notes, README, report** (options table, reduction cost, milestones) list H29; `h14_doc_coverage` passes.
- **Linux** (Ubuntu 22.04 x86_64, 32 cores; trivergence's session, the portfolio clone, incremental build `v3-340-g1544636`):
  - `ctest -j8`: 276 of 277 passed in 2,106 s (`h14_report_builds` skipped). Both H29 tests passed.
  - The failure was `LogTest.concurrentThreadsKeepOneValidLog`, a SIGSEGV. It is intermittent: run alone, it passed 4 of 5 times, and `--repeat until-fail:30` crashed again. On the Mac it passed 60 of 60.
  - The cause predates H29 (H11f's test; H29 does not touch logging). `message.cc` writes the console text outside its log mutex, and the test redirects `std::cout` to one shared `ostringstream`, which its 8 threads then write at once: a data race in the test's sink, not in HARM's runs. It is reported to the user as a separate fix.
  - i2c_slave with this binary: 125 s in total (642 s at `bf490b0`); the step checks 1,192,278 pairs in 89.9 s and drops 1,744; 4,737 kept, the same as on the Mac.

**H29 signed off by the user 2026-10-16** ("I approve H29 and F7C"); merged into `dev`. The LogTest race stays open, as a separate fix.

## H30: one message at a time on the console (2026-10-16; owner the portfolio's Mac session)
- **Why:** on Linux, H11f's `LogTest.concurrentThreadsKeepOneValidLog` crashed now and then (H29's run: 1 of 277). `messageInfo`, `messageWarning` and `messageError` printed outside any lock, and the test's 8 threads printed into one shared `std::ostringstream`, which is not thread-safe. In HARM's own runs `std::cout` is stdout, which does not crash, but the characters of messages from several threads could interleave.
- **Change:** each message's text is built in a local string, then written and flushed under a new `consoleMutex` in `message.cc`. This mutex is separate from `logMutex`, so printing never waits for a log file's `flock`. The order (log file, then console) and the printed bytes are unchanged; the line breaks that were `std::endl` are `\n` with one flush at the end.
- **Tests** (written first, committed failing in `e1a47e6`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `consoleWarningsDoNotInterleave`: 8 threads × 200 warnings into a stream buffer that notices overlapping writers | failed every run (about 1,300 overlaps; 0 of 1,600 whole blocks) | pass |
| T2 | `consoleInfosDoNotInterleave`, the same for infos | failed every run | pass |
| T3 | `concurrentThreadsKeepOneValidLog` also checks its sink: 1,600 whole warnings | passed on the Mac (the race is rare there) | pass |
| T4 | `consoleTextIsUnchanged` (info, warning) and `LogTestDeathTest.consoleErrorTextIsUnchanged` | pass | pass |
| T6 | Mac: whole `ctest -j8` | | 277 of 277 tests, no failure (1,889 s); `ctest -R LogTest --repeat until-fail:50` passed |

- **Docs:** release notes (milestone row), the report's introduction (39 milestones, H0–H30), its portability section (F-L9) and its milestone table.
- **T5 (Linux):** Ubuntu 22.04 x86_64, trivergence's session, the portfolio clone at `0cdce5a`, incremental build: `ctest -R LogTest --repeat until-fail:50` passed all 50 repeats (27 s; before H30 it crashed within 30); `ctest -j8`: 277 tests, 0 failed, 276 passed (10 of them on their expected-error regex), 1 skipped (`h14_report_builds`: no LaTeX on that machine); 2,062 s. The clone was returned to `f230470` (v1.0.2's pin).

Ready for the user's sign-off.

**H30 signed off by the user 2026-10-16** ("I sign off H30"); merged into `dev`.

## H31: the report brought up to date (2026-10-16, macOS 15.3.2 arm64; documentation only)
- **Why:** the user asked to update the report with what changed since it was written. The committed PDF dated from 2026-10-10 (no H21–H30); `harm-coi`'s features since H10 were one-line bullets under the portability section's "Smaller changes"; the limitations contradicted H23 and H29; the validation section counted 233 tests.
- **Change:**
  - `06_harm_coi.tex`: hints (H22), relations (H24, with a runnable example on `counter`), signed RTL (H25), constants (H26), elaboration (H23, H28); the bullets in `07_portability.tex` replaced by a pointer;
  - `01_introduction.tex`: "What is new" (harm-coi's hints and relations, the dumps for other tools, the bound on implication pairs, operators as in SystemVerilog), the figure's `--hints`;
  - `09_limitations.tex`: the reduction cost after H29, the H23 limit removed, parallel implication checks as future work;
  - `08_validation.tex`: the oracles of H15, H16, H18, H19, H22, H24/H25, H25 and H29, mutation rows for H15 and H18, 277 tests;
  - `A_reference.tex`: `harm-coi`'s options; H31's row; release notes' H31 row;
  - the PDF rebuilt (31 pages).
- **Tests** (written first, committed failing in `d926f8c`; in `check_coverage.py`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | every `harm-coi` option in the reference | 19 missing | pass |
| T2 | H5, H5a, H10, H22, H24, H25, H26, H28 cited in the `harm-coi` section | 5 missing | pass |
| T3 | the committed PDF cites every milestone on the board | 10 missing (H22–H31) | pass |
| T4 | `ctest -L doc`: `h14_report_builds`, `h14_doc_coverage`, `h14_doc_examples` (14 examples, harm-coi's included) | | 3 of 3 |
| T5 | read-through of the rendered PDF (pdftotext): the new section, introduction, limitations, validation and reference tables | | one example line wrapped badly, fixed; every claim checked against VALIDATION and DECISIONS (the D1 counts restated as tuning and held-out bugs) |

- No private path or secret in the diff or the PDF's text. HARM's code is unchanged, so no Linux run.

**H31 signed off by the user 2026-10-16** ("I sign off H31"). It merges into `dev` after H30, on whose branch it is based.

## H32: the decision tree's known solutions in text order (2026-10-16; owner the portfolio's Mac session)
- **Why:** trivergence's F7 parity test on miner portfolio v1.0.2: harm-rel on AssertLLM2's `i2c_slave` kept 11,039 and 11,037 assertions from byte-identical inputs (`--max-threads 4`).
- **Investigation** (scratch builds; H32_PLAN has the steps): not Z3 (the slowest of 3,736 queries 6 ms, none timed out, work counts equal between runs); reproduced on the Mac in 3 of 16 full runs, always the same family `X ##1 clearStartStopDet |-> CurrState_SISt == 4'b1111`; one permutation never varied (200 of 200), 13 consequents varied in 8 of 40. The tree's log showed one candidate stored in one run and skipped as known in another: `isKnownSolution` keyed the antecedent after sorting its propositions by address (`sortByWidth()`).
- **Change:** `DTSolution::key` (new, used by `isKnownSolution`) lists the propositions in text order; `sortByWidth` has no default order. Docs: release notes, the report (41 milestones, a "same assertions in every run" item in the portability section, the milestone table), PDF rebuilt.
- **Tests** (written first, committed failing in `387d2d1`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `DTSolutionTest.keyIgnoresObjectOrder`: the same two texts in objects of opposite address order give one key, in text order | fail (`true$false$$` against `false$true$$`) | pass |
| T2 | `i2c_slave` harm-rel with trivergence's inputs (not committed), `--max-threads 4`, two to four runs at once: 8 full runs; the 13-consequent cut 40 runs | 3 of 16 full and 8 of 40 cut runs differed | 8 of 8 identical (11,041); 40 of 40 identical (1,434) |
| T3 | `ctest -j8` on macOS, the H0 baselines included | | 277 of 277 (1,940 s) |
| T4 | the miner portfolio's corpus (8 fixtures and 12 D1 designs, harm and harm-rel, 2 runs each), kept sets against HARM before H32 | | 80 of 80 identical |

- `i2c_slave`'s 11,041 are the usual 11,037 and the 4 of the family, now always found (they are kept whenever the tree reaches them, as it did in some runs before); nothing lost.
- **T3 on Linux** (Ubuntu 22.04 x86_64, trivergence's session, the portfolio clone at `36d8674`): `ctest -j8` 277 tests, 0 failed, 1 skipped (`h14_report_builds`: no LaTeX), 2,099 s.
- **T2 on Linux:** harm-rel on trivergence's `i2c_slave` inputs, `--max-threads 4`, 4 runs two at a time: all 11,041 assertions, sorted lists identical (sha256 `269d8f7a…`), the same 4 additions over v1.0.2's 11,037 as on the Mac, nothing missing; 88 s each.
- **T5** (trivergence's F7 tests on the next portfolio release): pending.

Ready for the user's sign-off.

**H32 signed off by the user 2026-10-16** ("I sign off H32"); merged into `dev`.

## H33: no default cap on `--reduce implies` (2026-10-16; owner the portfolio's Mac session)
- **Why:** the user asked whether HARM's implication step is always cheaper than proving what it drops. The miner portfolio measured it (scratch script, OpenFPV bound 20, timeout 120 s, 36 runs of its corpus: 8 fixtures and 10 D1 designs, harm and harm-rel; `d1-traffic` not measured, its prover hung): the step checked 40,583 pairs in 9.2 s and dropped 384 assertions whose proof takes 964 s of prover time (all 1,772 candidates: 4,237 s). 4 of the 384 were proved while the assertion kept in their place was refuted. The user decided: "I approve H33, remove the cap" (D-041).
- **Change:** `--implies-max-pairs` defaults to 0 (no cap); a cap set by the user works as in H29. Docs: README, release notes, the report (reduction cost, limitations, options and decisions tables, 42 milestones), PDF rebuilt (32 pages).
- **Tests** (written first, committed failing in `108767c`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `h29_implies_pairs`: `--reduce implies` without a cap records `maxPairs` 0 | fail (`maxPairs` 2000000) | pass |
| T2 | `ctest -j8` on macOS, the H0 baselines included | | 277 of 277 |
| T3 | `i2c_slave` harm-rel with trivergence's inputs (not committed), default arguments, `--max-threads 4` | step skipped (2,289,548 pairs > 2,000,000), 11,041 kept | step runs: 2,289,548 pairs, 134 s, 2,550 dropped, 8,491 kept, the same set as the earlier run with `--implies-max-pairs 0`; HARM 202 s in all |
| T4 | trivergence's F7 tests on the next portfolio release | | pending |

- No corpus design reaches the old cap (the largest, `d1-traffic` harm, has 41,632 pairs), so the corpus's output is unchanged.
- Doc checks: `check.sh` (the PDF builds), `check_coverage.py`, `run_examples.py` (14 examples) pass. No private path or secret in the diff or the PDF's text.
- **T2 on Linux** (Ubuntu 22.04 x86_64, trivergence's session, the portfolio clone at `cc7ff8f`): `ctest -j8` 277 tests, 0 failed, 1 skipped (`h14_report_builds`: no LaTeX), 2,107 s.
- **T3 on Linux:** default arguments, `--max-threads 4`: the step runs (2,289,548 pairs, 189 s, 2,550 dropped), 8,491 kept; the sorted assertion list's sha256 `4a222e05…` equals the Mac's. HARM 268 s in all (H32, step skipped: 88 s); max RSS 221 MB.

Ready for the user's sign-off.

**H33 signed off by the user 2026-10-16** ("ok, I approve"); merged into `dev`.

## H34: one HARM name per port-connected net (`harm-coi --aliases`) (2026-10-24; owner the portfolio's Mac session)
- **Why:** trivergence's F7 run on AssertLLM2's `i2c_slave` (harm): 4,737 assertions over 28 variables, 5 signals under two scopes each; HARM mined the copies' equality and repeated assertions per copy (3,854 distinct texts without the prefixes). trivergence's lead approved the plan for the user (the user, 2026-10-24: "Do what trivergence tells you to do"), as part of the miner portfolio's AL1 (D-042).
- **Change:** `harm-coi --aliases` (off by default): a whole-signal port connection or `assign a = b` (`wire a = b`) of equivalent types, the driven side with no other source, neither side unknown or on the clock's path, is one net; its visible names become the shallowest one (then string order) in predicates, hints, relations and cones; the zero-delay self edge is dropped and `assign a = b` gives no relation; `coi.json` gains `aliases` (schema updated), `--edges` lists them. Docs: README, D-042, the report (harm-coi section, options, decisions and milestones tables, 43 milestones), PDF rebuilt (32 pages).
- **Tests** (written first, committed failing in `e9981b9`; fixture `tests/input/h34/aliases`, its trace by Verilator, seed 1):

| # | Test | Before | After |
|---|---|---|---|
| T1 | the fixture's classes: input-port, output-port and `assign` copies, a chain of three; not merged: an operator, a part-select, a constant, a width change, an inout, the clock's copies | fail (no `--aliases`) | pass |
| T2 | no predicate names a copy, no duplicate predicate text, no relation `a == a`, no zero-delay self edge | fail | pass |
| T3 | without `--aliases`: the copies' names, no `aliases`; the earlier fixtures with `--aliases`: `hier` `{dout: [g[2]::w]}`, `multipath` `{rb: [z]}`, `constructs` `{a: [bus::valid], g: [k], o: [u::o]}` (by hand from the RTL), the 4 others byte-identical to their output without the flag | fail | pass |
| T5 | two hash seeds give the same bytes | fail | pass |
| T6 | `ctest -j8` on macOS | | 276 of 277 in the full run (2,059 s); `h14_doc_coverage` failed until the report documented `--aliases` and D-042 (`d835112`), then passed; harm-coi's pytest (`h5_unit`) 111 passed |
| T6 | Linux (trivergence's session, at `d835112`) | | 277 of 277 passed, 1 skipped (`h14_report_builds`); `h14_doc_coverage` passed (2,104 s, other jobs running) |

- **On `i2c_slave`'s RTL** (no trace, `--vcd-recursion 16`): 18 nets merged, among them trivergence's `sdaOut`, `writeEn`, `clearStartStopDet`, `startStopDetState` and `rst` (`rst`, `u_i2cSlave::rst`); `u_i2cSlave::u_serialInterface::rst` (driven by `rstSyncToClk | startEdgeDet`) is not.
- **On `i2c_slave` with traces** (Linux, the portfolio's AL1 T7, F7's stimulus): harm 4,737 → 3,439 assertions, 28 → 23 variables; harm-rel 8,491 → 5,857, 48 → 39; the same 18 classes.

**H34 signed off by trivergence's lead 2026-10-24** for the user (the user, 2026-10-24: "Do what trivergence tells you to do"), at `c1f4b70`, after being told of the portfolio corpus shortfall (AL1 T7) and `i2c_slave`'s part F; merged into `dev`.

## H35 and H36: the clock-domain map (`--domains`) and one domain (`--cut-domains`) (2026-10-26; owner the portfolio's Mac session)
- **Why:** the miner portfolio's MC1 (the user, 2026-10-26; D1: a domain reads no other domain's register). Measured while building it: with `--clock X`, a register on another clock is `unknown`, which HARM treats as in every cone, so it was mined on X's ticks (`two_counters` on clk_a: `cnt_b == 4'b1111 ##3 cnt_a == 4'b1111 |=> cnt_a == 4'b1111`; `clk_b` a target). H36 was planned for MC1's second stage and moved to the first.
- **Change:** `--domains` (D-043, schema `domains.v1.json`); `--cut-domains` (D-044, `coi.json`'s `cut`). Docs: README, guide, report (45 milestones), PDF rebuilt (33 pages).
- **Tests** (written first, committed failing in `cf457de`, `fe83197`; fixtures `tests/input/mc`, the traces by Verilator with two unrelated clocks, 10 and 7 ns):

| # | Test | Before | After |
|---|---|---|---|
| H35 T1 | the maps of `two_counters`, `cdc_fifo`, `derived`, `raw_cross`, by hand from the RTL, valid against the schema | fail (no `--domains`) | pass |
| H35 T2 | the 7 single-clock fixtures: one domain, `coi.json` byte-identical with and without `--domains` | fail | pass |
| H35 T3, T4 | `--reset` gives the resets each domain reads; two hash seeds, same bytes | fail | pass |
| H36 T1 | `two_counters` on clk_a: `cut` is exactly clk_b's domain; nothing names one; nothing unknown | fail (no `--cut-domains`) | pass |
| H36 T2 | `cdc_fifo` on rclk: the write side cut, the read side's synchronizer and logic mined targets (all unknown before) | fail | pass |
| H36 T3, T4 | without the flag unchanged; the 7 single-clock fixtures byte-identical with it; two hash seeds | fail | pass |
| T5 | `ctest -j6` on macOS at `3bc50e5` | | 277 of 277 (2,064 s); harm-coi's pytest 135 passed |
| T5 | Linux (trivergence's session, at `1c1f0f8`) | | 277 of 277 (`h14_report_builds` skipped: no LaTeX); harm-coi's h5_unit 135 |

- **On AssertLLM2's 23 multi-clock designs** (RTL only, Mac): 17 are mapped and 6 stop at elaboration errors. The 17 have 77 domains, 37 of them derived (`openmsp430`'s clock gates are 35), 4,041 crossings and 75 synchronizers.

**H35 and H36 signed off by the user 2026-10-26** ("Yes, go"), at `dfc8e6a`, as part of the miner portfolio's MC1a; merged into `dev`.

## H37: each asynchronous reset's edge in the domain map (`reset_edges`) (2026-10-27; owner the portfolio's Mac session)
- **Why:** the miner portfolio's MC1b (its D2): a domain's `disable iff` needs its reset's polarity, which H35's map did not record.
- **Change:** each domain of `--domains` gains `reset_edges`, `{reset root: [edges]}`, its keys the domain's `resets` (D-045; schema `domains.v1.json`). Docs: README, report (46 milestones), PDF rebuilt.
- **Tests** (written first, committed failing in `d237efd`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `tests/input/mc`'s four fixtures: `reset_edges` as written by hand (`two_counters` pos, `cdc_fifo` neg, synchronous resets none), valid against the schema, keys equal to `resets` | fail (no `reset_edges`) | pass |
| T2 | H35's tests updated for the field; `ctest -j8` on macOS at `cd0f1d2` | | 277 of 277; harm-coi's pytest 139 passed |
| T2 | Linux (trivergence's session, at `cd0f1d2`, 2026-10-27/28) | | 277 of 277; harm-coi 139 passed |

- **In use:** the portfolio's MC1b mines every domain with this reset (T10 on AssertLLM2's multi-clock designs, the portfolio's VALIDATION).

**H37 signed off by the user 2026-10-28**, at `cd0f1d2`, as part of the miner portfolio's MC1b; merged into `dev`.

## H38: a 1-bit VCD variable with a nonzero index; a top port kept as its net's name; selects rebased to the kept name's range (2026-10-28; owner the portfolio's Mac session)
- **Why:** the miner portfolio's FX1 (parts C and H; its MC1b T10 and T9). AssertLLM2's `pci_bridge` and `rtftextcontroller` stopped in HARM's VCD reader on `$var wire 1 P! i0 [1:1] $end`; `pci_bridge`'s reset `pci_rst_i` was merged into a top-level wire, so `--reset pci_rst_i` was "not a visible top input"; and once the VCD read, harm-rel stopped on `pci_bridge`'s `pci_clk_i` with "Index 31 is outside the declared range [19:19] of 'conf_wb_am1_out'" (a merged name's select kept the submodule's index).
- **Change:** see H38_PLAN.md. A 1-bit `[k:k]` variable reads as a vector of range `[k:k]`; the kept name of a net is its shallowest visible name, then a top input, then a top output, then string order (D-042 amended); a bit or range select of a merged name is rebased to the kept name's declared range, in predicates and relations.
- **Tests** (written first, committed failing in `775bebf`, `af4e844`, `976d802`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `tests/input/h38/bit_index.vcd`: values by name and by the declared index; another index is an error | fail (abort) | pass |
| T2 | `tests/input/h38/ports`: `rst_i` and `o` kept over `a_rst` and `aa_q`; `--reset rst_i` accepted; H34's expectations updated (three classes) | fail | pass |
| T2b | `tests/input/h38/ranges`: `m[31]` of `[31:31]` is `am[19]`, `w[6:5]` of `[7:4]` is `aw[2:1]` | fail (`am[31]`, `aw[6:5]`) | pass |
| T3 | `ctest -j8` on macOS at `83344f5` | | 278 of 278; harm-coi's pytest 144 passed |

- **In use:** the portfolio's FX1 T9: harm, harm-rel and the satminer arms read `pci_bridge` and `rtftextcontroller` (`rtftextcontroller`: harm 0 → 502 on the main clock); harm-rel on `pci_bridge`, every domain, ends in `timeout` (615 s, no candidate) instead of the index error.
- **Linux** (the trivergence session, 2026-10-28, at `e60ee08`): `ctest -j8` 278 of 278; harm-coi 144 passed.

**H38 signed off by the user 2026-10-28**, at `0955268`, as part of the miner portfolio's FX1; merged into `dev`.

## CR1: fixes from the miner portfolio's correctness review (2026-10-30/31; owner the portfolio's Mac session)

Findings C7b-1, C7b-5 (HARM) and C9-1, C9-2 (harm-coi) of the portfolio's CR1 (its doc/plan/CR1_PLAN.md and
CR1_FINDINGS.md); fixing all four was the user's decision (2026-10-30). Branch `ms/CR1-harm` from `58e9e21`.

| # | Test | Before | After |
|---|---|---|---|
| T1 | `CR1Test.nextCycleImplicationDoesNotCrossACut`: `G({a} \|=> b)`, a on the last cycle of a segment, b false on the next segment's first: pending (U), holds; the AT/CF cell does not count it | fail (F, `Assertion fails` at [3,4]) | pass |
| T2 | `CR1Test.expandedTemplateContingencyMatchesItsText`: the DT template expanded to `{v2 ##1 v1} \|=> con` has the contingency table of the same text parsed | fail (AF row 4 vs 3) | pass |
| T3 | `CR1Test` contrasts: without the cut the same instance fails; `\|->` at a cut unchanged | pass | pass |
| T4 | harm-coi `tests/test_cr1.py`: a packed array's element select is not a bit (`w[2]` of `[3:0][7:0]`); a real bit select still is; `sum <= a + b`, `cat <= {a, b}`, `subw <= a - b` keep the context width (`5'd0`, `8'd0` in the text) | fail (2 of 3) | pass |
| T5 | `ctest -j8` on macOS | | 279 of 280; the one failure `regression_fsm`, an ordered baseline reordered by the fix (T6); after T6, 25 of 25 regression cases pass |
| T6 | regression baselines rewritten with `update_baseline.sh` (ordered), **the user's approval, 2026-10-30/31**: `sub_platform1k` (32 lines), `bl_master1h` (10), `svaFunctions` (25), every changed line an assertion with a `##` antecedent crossing `--min-frank 0.9` (C7b-5's AF row); `fsm`: the same 10 assertions, three depth-0 ones ranked lower (the scores are normalised by the set's maximum) | | |
| T7 | harm-coi's pytest | 149 passed | 150 passed; `test_relations`' concatenation expectations updated (`r == ((a + 9'd0) << 1)`, `c == (((a + 16'd0) << 8) \| b)`: HARM shifts at the operand's width) |

**Later CR1 fixes (2026-10-31)**, each test committed failing first:
- C7b-2: with `--sva`, a plain `=>` is an error (it was evaluated as `->` but printed as `|=>`); `->` keeps its warning.
- C7b-3: the permutator appends an equivalent placeholder to the cluster just opened (`equals.back()`); two equivalence clusters gave an out-of-bounds write (bus error).
- C7b-4: an assertion dropped as equivalent to a representative that an implication dropped is recorded as `equivalent, implied`, with the kept assertions the representative was dropped for (its record had none).
- C7a-1: VCD times parsed with `strtoull`, in the scanner's source and the checked-in `VCDScanner.cpp` (`atoi` was wrong past 2^31 units, 2.1 ms at Verilator's 1 ps).
- C7a-3: `--dump-trace-as-csv` keeps each row's last character.
- C7a-7: `$past`, `$stable`, `$rose` and `$fell` do not read across the start of a concatenated VCD file (`expression::traceFileStart`); reset cuts are read across as before. No baseline changed.
- harm-coi C9-3 (the user, 2026-10-31: accept the cost): a path past the depth limit is clipped at `max_depth + 1`, not cut. `pci_bridge`'s config takes 0.7 s before and after, with 36,378 sources (was 36,186). H40's synthetic wide-cone bound relaxed to 10 s (8 s now, under 3 s before); its reference clips the same way.
- harm-coi C9-4: a truncating cast is not its operand's signal, and a signed signal compared with a constant above its range gives no predicate. The packed-struct case stays open (latent: Verilog designs).
- harm-coi C9-5: an `always_ff` with an event control harm-coi cannot read (`@(posedge clk iff en)`) makes its targets unknown (it crashed).
- harm-coi C9-6: a top inout port's leaves are unknown.
- harm-coi C9-7: relations walk generate-for blocks and instance arrays.
- Second pass (C8b), at `045777a`:
  - C8b-1: reading a one-file trace clears the file-start table (a later faulty trace in one process was judged by an earlier trace's file starts).
  - C8b-2: an `equivalent, implied` record takes its premises from the representative's pairs.

**Tests (Mac, 2026-10-31) at `045777a`:** `ctest -j8` 284 of 284 passed; harm-coi pytest 156 passed. No regression baseline changed after T6.

## H41: a template's `!` over a proposition with a binary operator prints with brackets (2026-11-04; owner the portfolio's Mac session)
- **Why:** the miner portfolio's DD1 (A7, its doc/plan/DD1_PLAN.md). The template `!P1(8) W P2(8)` over a state
  encoding printed `!uart_parser1.main_sm == 4'b1 until ...`, which SystemVerilog reads as `(!main_sm) == 1`, another
  property. The defect was in the copy of an assertion the miner writes (`fillAssertion`: a placeholder becomes a
  BooleanLayerInst); a parsed formula and the template itself already printed brackets.
- **Change:** `hasHigherPrecedence(const ope&, const temporalOpe&)` (expUtils/ope.hh) is false when the outer
  operator is BooleanLayerNot: `!` binds tighter than any binary operator. A bare signal still prints `!b`.
- **Tests** (written first, committed failing in `1b69134`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `DomainTest.notOverComparisonPrintsBrackets`: `G({P0(1)} \|=> !P1(2) W P0(1))` with `b` and `x == 3'b100`, through `fillAssertion`: SVA `always (b \|=> !(x == 3'b100) until b)`, Spot `G({b} \|=> !(x == 3'b100) W b)`; `!b` unbracketed | fail (`!x == 3'b100`) | pass |
| T2 | `ctest -j6` on macOS at `5e7905e` | | 283 of 284, the one failure h5_unit (harm-coi's pytest), passed rerun alone; a second `ctest -j6` 284 of 284 (h5_unit 505 s) |

- **In use:** the portfolio's DD1 A6-A7 check (uart_to_bus, harm and harm-rel): one harm-rel false alarm's text
  corrected (`uart_rx_1.ce_1_mid |-> !(main_sm == 4'b1) until addr_auto_inc`); e2's and e3's top 100 held no
  misprinted candidate, so their results stand.

**H41 signed off by the user 2026-11-09**, as part of the miner portfolio's DD1-deep-designs; merged into `dev` (`5a96497`).

## H39 and H40 (pointers)
- **H39** (`--deadline`, `--mine-deadline`, `--implies-workers`, the faster implication step, the ranking's sort,
  harm-coi's use before declaration) was validated in the miner portfolio's HX1 (its doc/plan/VALIDATION.md, HX1):
  openmsp430's implication step 1,163 s → 384 s with the same 11,532 kept assertions and 1,138 records. **Signed off by
  the user 2026-10-29**; merged into `dev` (`798fe28`).
- **H40** (harm-coi's cone closure in linear time) was validated in the portfolio's BR1-best-effort: T1 against H39's
  closure on random graphs; `pci_bridge`'s domain map for `pci_clk_i` 255 s → 13.5 s with the same `domains.json` and
  `domains_coi.json`; the wide-cone bound 30 s (the user, 2026-11-09). **Signed off by the user 2026-11-09**; merged
  into `dev` (`ddbecc2`).

## H42-v4-release: HARM v4 released (2026-11-12; owner the portfolio's Mac session)
- **Why:** the user, 2026-11-12: "a good time to finally complete harm v4 release". Plan: H42_PLAN.md (approved
  2026-11-12). Branch `ms/H42-v4-release` from `dev` at `5a96497`.
- **Change:** documentation through H41 and CR1 (release notes, migration guide, report and its PDF, harm-coi's README,
  the README); the Dockerfile's default ref `v4`; part B2's test and image fixes. No HARM or harm-coi source change.
- **Tests:**

| # | Test | Before | After |
|---|---|---|---|
| T1 | `h14_doc_coverage` with PLAN.md's rows H34-H42 (committed failing in `b0e0d12`) | fail (17 uncited) | pass (`e809b8a`) |
| C1 | full `ctest -j4` on macOS at `e809b8a` (includes `h14_doc_examples` and `h11_readme_commands`, C4) | | 283 of 284 in 1,902 s; the one failure DTOTest's `keyIgnoresObjectOrder`, passed 5 of 5 alone (fixed in B2) |
| C3 | the Docker image (`docker/build.sh ms/H42-v4-release`) on saturn (trivergence, Linux, 32 cores) at `273dead` | | fail: in-image `ctest -j32 -LE slow` 247 of 249: `h27_fetch` (no curl), `h5_unit` (30.07 s wall against `< 30`) |
| B2a | `h27_fetch` in the image | fail | the Dockerfile installs curl |
| B2b | `test_t1_wide_cone_is_fast` bounds `time.process_time()` | 30.07 s wall at 32 jobs | 8.6 s CPU, 8.9 s wall on the Mac; the test 419 s (the reference comparison) |
| B2c | `DTSolutionTest.keyIgnoresObjectOrder` pairs across allocations | old test: 28 of 120 full DTOTest runs failed at 8 at a time (Mac) | 120 of 120 at 8, 500 of 500 at 16 |
| C3 | the Docker image on saturn at `f8b9c79` (trivergence, 2026-11-12) | | build exit 0 in 33 min; in-image `ctest -j32 -LE slow` 249 of 249 (`h14_report_builds` skipped: no LaTeX), 1,221 s |
| C2 | full `ctest -j8` (slow included) in that image | | 284 of 284 (`h14_report_builds` skipped), 1,570 s |
| C2 | harm-coi `pytest -q` in that image | | 156 passed, 445 s |

- **Note:** after pytest's summary the log has slang's diagnostic report ("Top level design units: m", "Build failed:
  1 error, 0 warnings") from a test that expects an elaboration error (`frontend.elaborate` reports it before raising);
  slang's output is buffered and flushed at the process's exit. It does not change any result.

**H42-v4-release signed off by the user 2026-11-12** ("Sign off, release"), at `12c1464`; merged into `dev`, `dev` into `main`, tagged `v4`.

**Docker Hub (part D step 6), 2026-11-12:** `docker/build.sh v4` on saturn (trivergence) at `41d5e96`: build exit 0 in 32 min, in-image `ctest -LE slow` 249 of 249 (`h14_report_builds` skipped), `git describe` `v4`. Pushed from saturn after the user's own `docker login` (logged out right after): `samger/harm:v4` and `samger/harm:latest`, the same manifest `sha256:065d5b7db834ae20d3a3cac09160639e0256c60e63f99813b8cbb4c65ce5d367` (linux/amd64), checked from the Mac with `docker buildx imagetools inspect`.

## H43-struct-fields: a packed struct's field, when the trace has only the struct (2026-11-13; owner the portfolio's Mac session)
- **Why:** the open case of CR1's C9-4 (the portfolio's CR1_FINDINGS.md). Verilator dumps a packed struct as one vector unless it runs with `--trace-structs`; with `--vcd`, harm-coi named a field by the whole vector, so predicates and relations stated something else: `s.hi == 4'd3` became `s == 4'd3`, `s.hi <= a` the relation `s == $past(a, 1)`. Plan: H43_PLAN.md (approved by the user 2026-11-13).
- **Change:** the frontend records each packed field's bits in its struct (slang's `bitOffset`, nested fields summed). A field visible only through the vector is written as the vector's part-select (`s[7:4]`), a bit select of it at the field's lsb + i; a field whose bits are not known is not visible (dropped with a reason). Signal sets and roles keep the visible name; relation targets are keyed by their text, so each field has its own `$stable` and constants. Cones are unchanged.
- **Tests** (written first, committed failing in `a355993`; fixture `tests/input/h43`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | one vector per struct: `s[7:4] == 4'd3`; `s[7:4] == $past(a, 1)`, `s[3:0] == ($past(~a, 1) & 4'd15)`, `q == $past(s[7:4], 1)` | fail (`s == 4'd3`, `s == $past(a, 1)`) | pass |
| T2 | the fields traced one by one: `s::hi`, `u::in::b` as before | pass | pass |
| T3 | a nested struct and a field's bit select: `u[2:0] == 3'd5`, `u[2:0] == $past(c, 1)`, `z == $past(u[1], 1)` | fail (`u == 3'd5`) | pass |
| — | HARM mines the fixture with the emitted configuration | | 15 assertions, no error |
| T4 | `ctest -j4` on macOS at `6a7fae3` (harm-coi's pytest included, `h5_unit`) | | 284 of 284, 1,937 s |

**H43-struct-fields signed off by the user 2026-11-13** ("Sign off, merge to dev"); merged into `dev`.

## H44-eval-v4: H11's AssertLLM2 evaluation on v4, each effect apart (2026-11-13; owner the portfolio's Mac session)
- **Why:** numbers for a possible tool paper on HARM v4. H11 (v3-154) mixed the cone filter and the reduction in C7 and predates the relations from the RTL. Plan: H44_PLAN.md (approved by the user 2026-11-13).
- **Change:** `eval/run_eval.py` runs R, R+F, R+F+X, RR, RR+F+X (`--configs`, `--threads`, `--designs`). Deviation from the plan: one HARM fix. A proposition in a template is parsed from its source text, spaces kept; `getText()` dropped them, and `c == 8'b1 ? 1'b1 : 1'b0` read as the based literal `8'b1?1`. The fault-based qualification hit it when parsing a printed relation again (uart_to_bus RR and RR+F+X).
- **Results:** `eval/results/assertllm2-v4/results.md`. C0 times out on 10 of 10 designs; with the RTL, 9 of 10 run (aes_cipher times out everywhere). R+F+X equals H11's C7 counts and coverage on its 8 designs, and uart_to_bus now completes. The filter makes most of the cut (1.5-19x) and both coverage drops; the reduction adds at most 1.8x and changes no coverage. The relations (RR) kill more mutants on 7 of 9 designs (+20 to +40 points).
- **Tests** (the fix's test written first, committed failing in `9818e10`):

| # | Test | Before | After |
|---|---|---|---|
| T1 | `H44Test.TernaryAfterBasedLiteralInTemplate`: `G(a -> x == (c == 8'b1 ? 1'b1 : 1'b0))` and two spellings parse and hold | fail (Antlr parse error) | pass |
| T2 | `H44Test.PrintedTernaryParsesAgain`: the printed assertion parses again to the same text | fail | pass |
| T3 | `H44Test.QuestionDigitInBasedLiteral`: `8'b0000001?` still one literal | pass | pass |
| T4 | uart_to_bus, the relation alone with `--fd` (the failing case) | Antlr parse error | 2,905 assertions, 2 of 5 faults |
| T5 | `ctest -j3` on macOS at `0b7a45f` (harm-coi's pytest included) | | 285 of 285, 1,915 s |
| T6 | on the fixtures, R equals C6 and R+F+X equals C7, run for run (`56b0677`) | | equal |

## H45-mutant-eval: bug finding on open designs with classical mutants, for the HARM v4 paper (2026-11-13 to 2026-11-14; owner the portfolio's Mac session)
- **Why:** the HARM v4 paper needs bug-finding numbers on designs outside trivergence's corpora (its overlap check:
  PULP common_cells only, OpenTitan left out).
- **Plan:** H45_PLAN.md:
  - approved by the user 2026-11-13 (Q1-Q3 as recommended, Q4 no);
  - the per-assertion fault results (approved 2026-11-13);
  - the amendment on verification-quality traces, after which the hint-level study moves to miner-portfolio's
    HL1-hint-levels (approved 2026-11-13: "approve both").
- **Changes for HL1's RQ3,** approved in miner-portfolio's HL1_PLAN.md and not in H45_PLAN.md: the depth variants, the
  `+watchdog=` plusarg, and the corpus entries lossy_valid_to_stream and stream_delay.

**Change:**
1. **HARM:**
   - `--dump-assertion-info` gives, with `--fd`, each assertion's fault traces (`faults`, sorted) and `faultsComplete`
     (true with `--find-min-subset`).
   - An assertion switched to a fault trace evaluates it over that trace's own length (`AutomataBasedEvaluator::
     changeTrace`, 1339b67). Before, a fault trace of another length than the mining trace was read past its end
     (a bus error on the PULP corpus) or only up to the mining trace's length.
2. **`eval/mutants/`:**
   - the mutator (pyslang, source level: stuck-at, inversion, operator, condition, constant; sites in macro
     expansions skipped);
   - simulation and activation (Verilator; the strongest activation over the held-out seeds);
   - scoring (a failure on any held-out golden trace is a false positive; a kill on any seed counts);
   - coverage (`coverage_report.py`);
   - the driver (`mutants_eval.py`, over run_eval.py's configurations).
3. **The corpus:** 12 PULP common_cells v1.40.0 designs (pinned, `fetch.sh`) plus 8 depth variants (`<design>_d<n>`,
   one more define; the base golden traces byte-identical). Each has a wrapper with fixed parameters and a testbench
   written for this evaluation: directed tests from reset, then a constrained-random phase.
   - A shared watchdog (`tb_common.svh`, `+watchdog=`, default 10,000 cycles) ends a run that a mutant stalls.
   - `traces.run` has a 600 s wall-clock limit, and a mutant that reaches it is set aside as hung and replaced like an
     uncompiled one.
   - The cause: on exp_backoff, a stuck counter bit made a directed test wait forever. Four simulations wrote 216 GB of
     VCD on the Mac before they were stopped and deleted.
4. **Results:** `eval/results/mutants-v4/results.md` and `.csv`, HARM's configurations on the 10 base designs
   (saturn).

**Tests** (written first, committed failing; `eval/mutants/tests/test_h45.py`, run by ctest):

| # | Test | Failing commit | Passing in |
|---|---|---|---|
| T1-T6 | mutator sites and kinds, every mutant compiles, stuck-at semantics, sampling, activation, scoring, run_eval unchanged | `2b0a179` | `a1f6281` |
| T7 | per-assertion `faults` on a CSV fixture with three faulty traces; their union is HARM's covered set | `2b0a179` | `72c45a5` |
| T8-T10 | coverage of the design, several mining and held-out seeds, `--reset` and a reset-fixed assertion | `9bda26e` | `61c6147` |
| T11 | `--fd` with fault traces of another length than the mining trace | `3b64344` | `1339b67` |
| T12 | a mutant that stalls the testbench ends (watchdog; the run's wall-clock limit) | `337236a` | `026468d` |
| T5-T6 (variants) | each depth variant builds with its define; the base goldens' sha256 unchanged; `+watchdog=` | `04898fa` | `d3ba5d9` |
| T16 | lossy_valid_to_stream and stream_delay build; golden traces deterministic per seed, different between seeds; the directed phase ends before the watchdog | `2f81b94` | `16011a2` |

| | Mac |
|---|---|
| `eval/mutants/tests` (pytest) at `16011a2` | 22 passed, 1 skipped without `HARM_BIN`; T10 passes with it |
| `ctest -j3` on macOS at `16011a2` (harm-coi's pytest included) | 286 of 288, 1,908 s. Two failures, neither in H45's code (below) |

- **`h45_unit`:** ctest puts `third_party/verilator/bin` first on PATH. In this worktree `third_party` was a link to
  another checkout's built tools (for z3), whose Verilator was built against an older macOS SDK and no longer compiles
  (`__API_DEPRECATED_MSG0`). The same tests pass with Verilator 5.034 from PATH (22 passed, and T10 with `HARM_BIN`).
  In a checkout with its own `third_party` this does not arise.
- **`h14_doc_coverage`:** "report: milestone H44 not found". `dev` fails the same way, because H44 was merged without
  its report entry. Fixed on this branch: H44 and H45 in the report (the milestone table, the smaller changes, the
  `faults` field of `--dump-assertion-info`, the test count, a limitation on `--fd`, the evaluation paragraph), and
  H45 on PLAN.md's board. The PDF was rebuilt (37 pages). `check_coverage.py` passes, and so does `check.sh` (no
  LaTeX error, no undefined reference); the PDF's text has no private path.

**Runs:**
- **Configurations:** C0, R, R+F, R+F+X, RR, RR+F+X on the 10 base designs (saturn, `h45-tools:1` = samger/harm:v4
  plus Verilator 5.034, the Mac's version; the base golden traces built on Linux are byte-identical to the Mac's).
  All 60 runs ended; C0 timed out on 10 of 10 and RR on 5.
- **Result:** RR+F+X kills 718 of 839 activated mutants (86%) against R+F+X's 464 (55%).
- **The 5,000-cycle pilot of 2026-11-13** (one seed per trace) had many false positives, for example 376 assertions of
  R+F+X failing on golden seed 2. It led to the amendment, and its numbers are not used.

**Coverage** (all 20 entries, mining seeds 1-5; in HL1's results):
- Line coverage is below 90% only on code that cannot run with the corpus parameters:
  - lfsr: the cipher-layer functions, `CipherLayers` 0;
  - id_queue: the `FULL_BW` branch, `FULL_BW` 0;
  - stream_delay: the `FixedDelay == 1` and `StallRandom` branches.
- Toggle coverage: exp_backoff 63% (the high counter bits; 93% at d14) and stream_delay 67%.

**Found and not fixed** (the user, 2026-11-14: a proposed amendment for these was dropped):
- **`--fd` and the deadline:** `--fd` checks the fault traces on one thread (`Qualifier::fbqUsingFaultyTraces` sets
  `MAX_THREADS = 1`) and does not look at `--deadline`. On larger designs (a UART loopback from PULP apb_uart_sv, PULP
  axi's AXI-Lite to APB bridge, common_cells' cdc_reset_ctrlr), HARM was killed by the caller's hard limit with no
  output.
- **Non-ASCII sources:** `mutate.apply` cuts the source as a Python string at pyslang's byte offsets, so in a file
  with a non-ASCII character (the UART's licence header) every later edit lands off and no mutant compiles. No
  corpus entry has such a character.

**Release:** per the amendment, after sign-off this merges into `dev` and is released as HARM v4.1 (dev, H44's parser
fix, the `faults` field, the `--fd` trace-length fix); the paper cites that commit (a condition of trivergence, 2026-11-13).

**H45-mutant-eval signed off by the user 2026-11-14** ("Ok, go ahead"); merged into `dev`, `dev` into `main`, tagged `v4.1`.

## H46-hint-levels-eval: the hint-level study's scripts, to reproduce the HARM v4 letter (2026-11-14; owner the portfolio's Mac session)
- **Why:** the letter for IEEE Embedded Systems Letters measures HARM by hint level. Its arms, level rule and
  long-range recipe were defined in a private wrapper. The user (2026-11-14): "put it in HARM as eval/hint-levels".
  The hint levels stay out of HARM's features.
- **Plan:** H46_PLAN.md, approved by the user 2026-11-14 ("approved, Q1 a, Q2 a, go ahead"). The trivergence
  project's lead confirmed that publishing these definitions is no problem.

**Change:** `eval/hint-levels/`, evaluation code only; `src/` and `tools/harm-coi/` are unchanged.
- **`arms.py`:** the five arms as harm-coi and HARM command lines, the level rule (L0, L1, L2), and the deep recipe:
  the long-range templates over the design's 1-bit flags and state encodings, the event-in-state template, the
  two-pass budget, and the trivial forms dropped. Its helper functions are copied from the wrapper (`inspect`).
  Compared by syntax tree, with docstrings and comments aside, all 26 equal the wrapper's. The one exception is the
  free-text origin label of the added positive flags, `positive` here, which HARM does not use in mining. The
  top-level `mine()` was written to follow the wrapper's, and T2 checks it.
- **`cut.py`:** the trace cut, identical by syntax tree.
- **`run_arms.py`:** the driver, with the wrapper's scoring (identical by syntax tree).
- **`filter_check.py`, `tables.py`, `reproduce.sh`, `README.md`.**
- **`results/`:** the letter's CSVs, with local paths in two error messages replaced by `<work>`.
- **Registration:** ctest test `h46_unit`.
- **Report:** H46 in the milestone table, 289 tests, the evaluation paragraph; the PDF rebuilt.

**Tests** (written first, committed failing in `9ff8124`; at that commit T1, T3 and T5 fail because the scripts are
absent):

| # | Test | Result |
|---|---|---|
| T1 | only the standard library, pyslang and the directory's modules; no private path, hostname, internal code or the word trivergence in any file | pass, after one fix to the test: it scanned its own pattern |
| T2 | on harm-coi's counter and fsm fixtures, for L0, L0+roles, rel and deep: the configuration files, HARM's command lines and the kept and dropped assertions equal the wrapper's (recorded in `tests/fixtures/adapter_reference.json`, machine paths as placeholders) | 8 of 8 pass |
| T3 | the level rule, the reset-active drop, the trivial long-range forms and the cut, on hand-made cases | pass |
| T4 | lossy_valid_to_stream and id_queue prepared on the Mac from `eval/mutants/corpus.json`: L0+roles and deep kill the same mutants as the letter's runs on Linux | 2 of 2 pass, 413 s |
| T5 | `tables.py` rebuilds the letter's numbers from `results/` | pass |
| — | `ctest -j3` on macOS at `2eeed86` | 288 of 289, 1,908 s. The one failure is `h45_unit`, as at H45: this worktree's `third_party` was a link to another checkout's tools, whose Verilator no longer compiles against the macOS SDK (`__API_DEPRECATED_MSG0`). The same tests pass with Verilator 5.034 from PATH |

- **Found while testing:** the generator that copied the helper functions also stripped internal codes from comments.
  Its pattern deleted the driver's first argument definition (`help="HARM H45's …"`), and T4 found it. That line
  was restored, and the syntax-tree comparison above was added to rule out other changes.
- **The doc checks:** `check_coverage.py` passes, and so does `check.sh` (37 pages). The PDF's text has no private
  path.

**H46-hint-levels-eval signed off by the user 2026-11-14** ("both fine, sign off H46 after ctest, tag v4.1.1"); merged into `dev`, `dev` into `main`, tagged `v4.1.1`.

## H47-design-sizes

**Plan:** `doc/plan/H47_PLAN.md`, approved by the user 2026-11-15. The letter's Table IV now gives each design's size;
this milestone puts the script behind those numbers in the package.

**What changed** (`eval/hint-levels/` only; `harm` and `harm-coi` unchanged):
- **`sizes.py`:** per corpus design, elaborated with `eval/mutants`' `elaborate()` at the corpus's defines: the top's
  input and output ports (clock and reset included) and their bits, and the non-blank, non-comment lines of the PULP
  files it compiles (submodules included, the corpus wrapper excluded).
- **`results/sizes.csv`:** the 20 corpus designs; the 10 base designs total 1,449 lines.
- **`reproduce.sh`** (a `sizes` step), **`tables.py`** (prints the sizes when `sizes.csv` is present), **`README.md`**.
- **Report:** H47 in the milestone table and the milestone count; the PDF rebuilt.

**Tests** (written first, committed failing in `78be41b`, where T1 and T6 fail because `sizes.py` is absent):

| # | Test | Result |
|---|---|---|
| T1 | as at H46, now also over `sizes.py` and `results/sizes.csv` | pass |
| T6 | `sizes.py` gives Table IV's values on the 10 base designs, 1,449 lines in all, and `results/sizes.csv` equals its output on the 20 designs | pass |
| — | `eval/hint-levels/tests` with the Mac's harm (`build-mac`) | 12 passed, 2 skipped (T4: no prepared directory) |

- **Not run:** the full `ctest`. The change touches only `eval/hint-levels/` and its tests, which run under `h46_unit`;
  the test count stays 289.
- **Found while testing:** this worktree's `build-mac/harm` no longer finds z3, antlr4 and boost (its `third_party`
  is no longer a link to a full checkout). The tests ran with those libraries from another checkout on
  `DYLD_LIBRARY_PATH`. Environmental; nothing in the repository changed.
- **The doc checks:** `check.sh` passes (37 pages), and so does `check_coverage.py` (56 milestones). The PDF's text has
  no private path.

**H47-design-sizes signed off by the user 2026-11-15** ("sign off H47 and release v4.1.2"); merged into `dev`, `dev` into `main`, tagged `v4.1.2`.

## H48-none-arm: the fault check on all threads; the hint-level study's none arm, bounded and complete (2026-11-15 to 2026-11-16; owner the portfolio's Mac session)

**Plan:** `doc/plan/H48_PLAN.md`, approved by the user 2026-11-15. In the letter's runs, `none` (HARM's own
`--generate-config`, no RTL) passed no `--deadline` and timed out on 8 of 9 designs; on `credit_counter` most of its
time was the fault check, which ran on one thread.

**What changed:**
- **HARM, `Qualifier::fbqUsingFaultyTraces`:** the fault check runs on `--max-threads` threads and prints "Fault check
  on N threads". The assertions are split into contiguous chunks, one per thread; each fault trace is parsed once (one
  parse at a time, the next one while the current is checked: the VCD scanner is not reentrant); the fault lists are
  merged in the assertions' order, and without `--find-min-subset` only the first failing assertion is kept, as before.
  No new option; `--max-threads 1` is the old loop.
- **`eval/hint-levels`:** `none` gets the other arms' `--deadline`; `none-full` gets none, and reports HARM's "Time to
  mine" and the time after it (`post_s`: reduction, ranking, fault check, output), the search done and the peak memory.
  Both drop from `--generate-config`'s output the signals constant over the mining traces (parameters).
  `run_arms.py --mem-gib`; `tables.py` reads `results/none.csv`; `reproduce.sh` gets `none` and `assertllm2-20` steps.
- **Data:** `results/none.csv` (the last run of each design, both variants), `results/assertllm2-20-threads.csv`
  (AssertLLM2, C0 and RR+F+X with 20 HARM threads); `results/arms.csv` loses its 10 v4.1 `none` rows.
- **Report:** H48 in the milestone table, 57 milestones, 290 tests; the limitations on the fault check and on the
  implication workers' memory; the PDF rebuilt.

**Tests** (written first, committed failing in `ded1043`; T8 and T9 again in `035d8f0` for the `post_s` rename):

| # | Test | Result |
|---|---|---|
| T7 | `check_h48_parallel_fd.py` (ctest `h48_parallel_fd`): the h45 fault fixture, its three fault traces copied 8 times and interleaved; `--max-threads 1` and `4` give the same `--dump-assertion-info`, fault lists included, with and without `--find-min-subset`; the threads message is printed | pass |
| T8 | `none` passes `--deadline`, `none-full` does not; both drop a constant parameter; both report `mine_s`, `post_s`, the search and the peak memory | pass |
| T9 | `tables.py` reads `none.csv` (status, assertions, kills, false positives, `mine_s`, `post_s`, search, peak memory) | pass |
| T4 | (H46) the arms on `credit_counter` reproduce the letter's numbers | pass, 249 s (413 s before H48) |
| — | `eval/hint-levels/tests` with the Mac's harm | 15 passed, 2 skipped |
| — | `ctest -j8` on macOS at `c3c370d` with this entry's report changes | 288 of 290, 1,940 s. `h45_unit` fails as at H45 and H46 (Verilator's runtime does not compile against this Mac's SDK headers; environmental); `h14_doc_coverage` failed because the committed PDF did not cite H48 yet, and passes after the rebuild |

- **Deviation from the plan:** the plan's T7 named the two harm-coi fixtures and three prepared designs; T7 uses one
  fixture, with 24 fault traces so that every thread's share holds every kind of fault. The study's runs are a second
  check on real designs: on the eight designs where both variants finish, `none` and `none-full` kill the same
  mutants.
- **Linux:** the binary built on Linux (jupiter and saturn, Verilator 5.052) made every run below; the full `ctest` on
  Linux was not run for H48.
- **Found while testing:** this worktree's `third_party` links had gone; with only spot, antlr4, boost and z3 relinked,
  CMake found no yosys and no Verilator 5.052, so a first `ctest` registered 283 tests and failed the 7
  `*_reproduce_*` ones (they need Verilator 5.052; macOS has 5.034 on the path). With yosys, Verilator and Icarus
  relinked, 290 are registered. Environmental; nothing in the repository changed.

**The runs** (HARM at `dbeaabb`, Docker image `h45-tools:1`; `results/none.csv`):
- **`none`, 3,600 s, 6 threads, 3 at a time, 20 GiB per HARM process (saturn):** kills 806 of 839 activated mutants
  (96%), 42,518 assertions, 4,680 false positives; it stops at its deadline on six designs. A first batch at 7 GiB
  stopped `rr_arb_tree`, `id_queue` and `exp_backoff` at that limit; they were re-run at 20 GiB.
- **`none-full`, one at a time on all of a container's threads:** eight designs finish on saturn (20 threads, 20 GiB)
  in 208-2,522 s, with the same kills as `none`. `rr_arb_tree` reached 20 GiB on saturn after 6,925 s and 38 GiB on
  jupiter (24 threads, 40 GB container) after 7,824 s. `id_queue` ran out of memory after mining, in
  `--reduce implies` (28 forked workers), in a 22 GB container on jupiter (after 5.7 h) and in a 28 GB container on
  saturn (28 threads, after 4.2 h). The user chose to report it as it stands, without a run with fewer workers.
- **AssertLLM2, C0 and RR+F+X, 20 threads, 600 s (saturn):** C0 finishes 2 of 10 designs, RR+F+X 8.
- trivergence's lead let these runs go first on both machines and allowed 28 threads and 28 GB on saturn for them.
- **The doc checks:** `check.sh` passes (37 pages), and so does `check_coverage.py` (58 milestones). The PDF's text has
  no private path.

**H48-none-arm signed off by the user 2026-11-16** ("ok, signed. Merge into dev and main (no linux rerun for now)"); merged into `dev`, `dev` into `main`. The full `ctest` on Linux was left for later by the user.

## H49-docker-test-paths: the hint-level tests pass with HARM at /harm (2026-12-03; owner the portfolio's Mac session)

**Plan:** `doc/plan/H49_PLAN.md`, approved by the user 2026-12-03. The Docker image `samger/harm:v4.1.3` did not
build on jupiter: its build-time `ctest -LE slow` failed `h46_unit` (254 of 255 passed), because T2's path clean-up
replaced the repository path `/harm` also inside the closing tag `</harm>`.

**What changed:** `eval/hint-levels/tests/test_hint_levels.py` only. T2's clean-up is the module function `_norm`,
which replaces a path only where it stands as a path (not after a letter, digit, `_` or `<`; followed by `/`, a quote,
a space or the end). `adapter_reference.json`, HARM, harm-coi and the study's scripts and data are unchanged.

**Tests** (T10 written first, committed failing in `ae81277`):

| # | Test | Result |
|---|---|---|
| T10 | `_norm` keeps `<harm>` and `</harm>` with root `/harm` and replaces `/harm/...` and `'/harm'`; a long root gives the same result; the binary becomes `<HARM_BIN>` | pass |
| T2 | (H46) the arms equal the wrapper's reference, 8 cases | pass (reference: the binary as `<HARM_BIN>`, see below) |
| — | `eval/hint-levels/tests` with the Mac's harm | 16 passed, 2 skipped |
| — | ctest `h46_unit`, `h14_doc_coverage`, `h14_doc_examples` on macOS | 3 of 3 |

- **The doc checks:** `check.sh` passes (37 pages), and so does `check_coverage.py`. The PDF's text has no private
  path. The report: 58 milestones, H49 in the milestone table; still 290 tests (T10 runs under `h46_unit`).
- **At `/harm` (jupiter, the v4.1.3 build's cached layer after `make`, before its `ctest`; nothing built or pushed):**
  with the fixed test file, `h46_unit` still failed, now only on the command lines: the reference held the Mac's
  binary as `<HARM>/build-mac/harm`, the image's is `<HARM>/build/harm`.
- **Deviation from the plan (second fix):** `_norm` now replaces the HARM binary before the repository, so the binary
  is `<HARM_BIN>` wherever it is built, as the module's docstring already said; `adapter_reference.json` changes
  only there (10 `<HARM>/build-mac/harm` to `<HARM_BIN>`), and T10's expected text with it. After it,
  `eval/hint-levels/tests` on the Mac: 16 passed, 2 skipped; `h46_unit` in the layer at `/harm`: pass.
- **Left for the release:** the full in-image `ctest -LE slow` of the v4.1.4 Docker build on jupiter.

**H49-docker-test-paths signed off by the user 2026-12-03** ("yes, go"); merged into `dev`, `dev` into `main`, tagged `v4.1.4`.

## H50-check-mode: HARM checks existing assertions on many traces (2026-12-23; owner the portfolio's Mac session)

**Plan:** `doc/plan/H50_PLAN.md`, approved by trivergence's lead 2026-12-23 ("approve H50 with the 20-mutant check"),
through trivergence (the user's rule of 2026-10-24). Request: trivergence's B11-4, to replace its trace checker
(OpenFPV trace mode + Verilator replay) for mutant kills of mined suites.

**Found before implementation:** the HARM that trivergence used for its check test was a stale pre-v4 build in its
image (`HARM v3-222-g55bc66a`). Released HARM v4.1.4, on the same command (6 golden VCDs of PIT merged, 827
statements): all 827 parse and exactly the 7 statements of trivergence's expected result fail. The plan's items 1 and
2 (parse what the printer prints; no failures across file boundaries) needed no code change; T1 and T2 guard them.

**What changed:** `--check-only` (no mining; the `check="1"` templates and `--check-file` lines; each trace file read
and checked on its own; assertions split over `--max-threads` threads, the next file read while the current one is
checked), `--check-json`, `--fd` with `--check-only` (faults as trace files or directories of trace files; the kill
matrix); the VCD reader keeps per variable the cycles whose sampled value had an x/z bit (`Trace::markUnknown`,
carried through merging); `TemplateImplication::checkOnTrace` (attempt by attempt: failing, unknown, pending, and
antecedent hits that hold). Mining is unchanged.

**Tests** (T1-T7 written first, committed failing in `7a32876`; implementation `3f6d8f6`):

| # | Test | Result |
|---|---|---|
| T1 | mined assertions with `?:` and `$past` over sub-scope names, fed back with `--check-file`: all parse and hold | pass |
| T2 | `G({a} |=> b)` failing only across two files' boundary holds (pending 1); a `--reset` cut the same; mining keeps it | pass |
| T3 | x/z: a violation reading x is unknown; one before the first x fails; pending at a file's end holds; cycle 0 fails | pass |
| T4 | JSON header, files and lengths, per-file values (first failing attempt in file cycles), golden verdicts | pass |
| T5 | 1 and 8 threads: identical JSON; `check="1"` templates and `--check-file`: identical JSON | pass |
| T6 | faults as directories and files; kills; an assertion failing on golden kills nothing | pass |
| T7 | `--check-only` mines nothing: mining templates ignored, no mined assertions | pass |
| — | `ctest -j8 -LE slow` on macOS at the implementation | 260 of 262, 1,593 s: `h45_unit` fails as at H45-H49 (Verilator's runtime does not compile against this Mac's SDK; environmental); `h14_doc_coverage` failed until the new options were documented, and passes after |

- **Deviation (implementation detail):** the configuration's `check="1"` templates did not follow `changeTrace`
  (their evaluation stayed on the first file; T5 found it). They are re-parsed from their printed text, as the fault
  check (`--fd`) already does for mined assertions; T1 shows that the printed text parses back. The cause in the
  configuration's templates was not investigated; mining and the existing `check="1"` output do not use
  `changeTrace`.
- **Clarification:** a fault is killed if the assertion fails on one of its files and does not fail on the golden
  files (trivergence's rule: an assertion that fails on golden kills nothing); the plan's wording was "holds or is
  vacuous on every golden trace", which differs only for an assertion that is unknown on golden (x/z).
- **Approximation (approved with the plan):** "reads x/z" means one of the assertion's variables has an x/z bit at a
  cycle of the attempt up to its failing cycle, not SystemVerilog's per-subexpression three-valued evaluation; only
  failing attempts can become unknown, so a file's verdict can be `holds` where trivergence's checker says unknown.
  Kills and golden silence use failures only.

**Validation on trivergence's data (jupiter, not committed; the patched source built in a container from
samger/harm:v4.1.4):**
- **golden6 (6 VCDs, 10,001 cycles each, 827 statements):** 820 hold, 7 fail: exactly golden6-expected.json's 7.
  1 thread 42 s, 8 threads 21 s (load 18-20), identical JSON.
- **The lead's 20-mutant check:** 20 B11-4 PIT mutants picked with seed 50 among the 176 with violations and traces on
  jupiter (339 with violations in all); traces copied, 6 files each. Per mutant, HARM's failing assertions vs
  trivergence's violated statements (confirmed or unconfirmed), mapped through the candidates' provenance (827
  statements to 827 assertions, the same set as trivergence's checkall.xml):

| Mutant | ours | HARM | difference | x/z |
|---|---|---|---|---|
| golden | 7 | 7 | 0 | no |
| tm-sa0-e312b56c | 7 | 7 | 0 | no |
| tm-ob1-baf55716 | 7 | 7 | 0 | no |
| tm-sa0-2dc5ac5f | 78 | 78 | 0 | no |
| tm-sa1-c91a93dc | 7 | 7 | 0 | no |
| tm-ob1-542407aa | 8 | 8 | 0 | no |
| tm-sa0-c3ca07e5 | 7 | 7 | 0 | no |
| tm-os-ebd23f5b | 62 | 62 | 0 | no |
| tm-cp-47d5c131 | 19 | 19 | 0 | no |
| tm-sa1-21d9af9e | 34 | 34 | 0 | no |
| tm-os-aa20c160 | 71 | 71 | 0 | no |
| tm-ob1-1c365b89 | 7 | 7 | 0 | no |
| tm-sa1-edac3215 | 32 | 32 | 0 | no |
| tm-sa1-4b8c0f78 | 7 | 7 | 0 | no |
| tm-cp-941f3083 | 51 | 51 | 0 | no |
| tm-sa0-19851041 | 8 | 8 | 0 | no |
| tm-cp-4eadcc34 | 7 | 7 | 0 | no |
| tm-cp-fe64f2e0 | 79 | 79 | 0 | no |
| tm-cp-bd9c7390 | 7 | 7 | 0 | no |
| tm-cp-3ca15a10 | 19 | 19 | 0 | no |
| tm-sa1-8d2d0dff | 7 | 7 | 0 | no |

  0 differences. The run (golden + 20 mutants, 126 files, 8 threads, jupiter at load ~1.5) took 116 s. This is not a
  comparison with trivergence's ~130 s per mutant, which includes its Verilator replay and was measured under load;
  a fair comparison (same mutants and load, trace check and replay timed apart) is left to trivergence after the
  release (the user, 2026-12-23).
- **The doc checks:** `check.sh` passes (37 pages), and so does `check_coverage.py`. The PDF's text has no private
  path. The report: 59 milestones, H50 in the milestone table; the new options in the reference table, the README and
  the release notes.

**H50-check-mode signed off by trivergence's lead 2026-12-23** ("yes, sign off H50 and do the timing comparison"), through trivergence (the user's rule of 2026-10-24); merged into `dev`, `dev` into `main`, tagged `v4.2.0`.
