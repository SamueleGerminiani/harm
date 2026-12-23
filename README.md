## HARM

The official repo of the Hint-Based AsseRtion Miner

<img src="doc/figures/icon.png" alt="drawing" width="200"/>
  

## Table of contents

- [Project info](#project-info)
- [Quick start](#quick-start)
  - [Dependencies](#dependencies)
  - [Build the project](#build-the-project)
  - [Run default tests](#run-default-tests)
- [How to use the miner](#how-to-use-the-miner)
  - [Run with a vcd trace](#run-with-a-vcd-trace)
  - [Run with a csv trace](#run-with-a-csv-trace)
  - [Notes on input interpretation](#notes-on-input-interpretation)
  - [Automatically generating a configuration file](#automatically-generating-a-configuration-file)
- [The configuration file](#the-configuration-file)
  - [1. Proposition (`<prop>`)](#1-proposition-prop)
  - [2. Numerics (`<numeric>`)](#2-numerics-numeric)
  - [3. Domains](#3-domains)
  - [4. Template (`<template>`)](#4-template-template)
    - [Decision Tree Operators](#decision-tree-operators-dtos)
    - [SystemVerilog features](#systemverilog-features)
    - [Metric](#metric)
  - [Cone of influence (`<coi>`)](#cone-of-influence-coi)
  - [Editing Rules Configuration](#editing-rules-configuration)
- [harm-coi: cones and predicates from the RTL](#harm-coi-cones-and-predicates-from-the-rtl)
- [How to check an assertion](#how-to-check-an-assertion)
- [Optional Arguments](#optional-arguments)
  - [Logging Flags](#logging-flags)
  - [Trace Configuration](#trace-configuration)
  - [Assertions & Ranking](#assertions--ranking)
  - [Dumping](#dumping)
  - [Fault Analysis](#fault-analysis)
  - [Miscellaneous](#miscellaneous)
- [Docker](#docker)
- [Citations](#citations)

## Project info

HARM (Hint-based AsseRtion Miner) is a tool to generate Linear Temporal Logic (LTL) assertions starting from a set of user-defined hints and the simulation traces of the design under verification (DUV). The tool is agnostic with respect to the design from which the trace was generated, thus the DUV source code is not necessary. The user-defined hints involve LTL templates, propositions and ranking metrics that are exploited by the assertion miner to reduce the search space and improve the quality of the generated assertions. This way, the tool supports the work of the verification engineer by including his/her insights in the process of automatically generating assertions.

![](doc/figures/harm_demo.gif)

**HARM v4** adds semantic redundancy reduction (`--reduce`), cones of influence from the RTL (`<coi>`, `harm-coi`), SystemVerilog syntax in propositions and valid SystemVerilog output. All new features are opt-in.
- What is new: `doc/RELEASE_NOTES_v4.md`; coming from v3: `doc/MIGRATING_v3_to_v4.md`.
- The technical report on v4, with how each part was validated: `doc/report/harm_v4.pdf` (rebuild with `make -C doc/report`).
- For developers: `doc/DEVELOPER_GUIDE.md`.


# Quick start

For now, we support only Linux and Mac OS (both x86 and arm64) with gcc and clang (c++17) and cmake 3.30+.

## Dependencies
* [spotLTL](https://spot.lrde.epita.fr/install.html)
* [antlr4-runtime](https://www.antlr.org)
* [boost 1.83+](https://boostorg.jfrog.io/artifactory/main/release/1.83.0/source/)
* [Z3 4.13](https://github.com/Z3Prover/z3) (optional, for `--reduce equiv`/`implies` and `--atom-premises`; build with `-DHARM_WITH_Z3=OFF` to do without)
* Python ≥ 3.11 with [pyslang](https://pypi.org/project/pyslang/) (optional, only for `harm-coi`, see below)
* For the tests only (optional; built by `install_all.sh` unless `--no-tools`): [Verilator 5.052](https://github.com/verilator/verilator) (the simulation oracles), [Icarus Verilog 13.0](https://github.com/steveicarus/iverilog) (a fixture generator) and [yosys 0.69](https://github.com/YosysHQ/yosys) with `read_slang` (the harm-coi cross-check). CMake prefers the ones in `third_party`, then those on `PATH`; a Verilator older than 5, or a yosys without `read_slang`, is treated as missing and its tests are skipped

  

* Install all the dependencies manually or simply run the commands below.

### Ubuntu
```
sudo apt-get install -y uuid-dev pkg-config
```
For the tools (Verilator, Icarus, yosys), also:
```
sudo apt-get install -y autoconf flex bison help2man gperf perl gawk libfl-dev zlib1g-dev libreadline-dev tcl-dev libffi-dev python3
```
yosys needs CMake ≥ 3.28 (HARM needs 3.30) and a C++20 compiler (GCC ≥ 11, Clang ≥ 17 or Xcode ≥ 16.4).

### macOS
For the tools (Verilator, Icarus, yosys), with Homebrew (the scripts use Homebrew's bison and flex, since macOS's bison is too old):
```
brew install autoconf bison flex gperf help2man gawk readline tcl-tk libffi pkg-config cmake
```

### Third party
* Install all dependencies. All these dependencies will be compiled from source.
* This will not dirty your system, as all the dependencies will be installed in the third\_party directory.

```
cd third_party
bash install_all.sh              # libraries and tools
bash install_all.sh --no-tools   # libraries only (enough to build and run HARM)
```
Each tool can also be installed alone: `install_verilator.sh`, `install_iverilog.sh`, `install_yosys.sh`.

> **Use one compiler for everything.** The dependencies and HARM must be built with the same C++ compiler. Mixing C++ runtimes (e.g. two `libstdc++` versions, or `libstdc++` and `libc++`) makes HARM crash at start-up. The install scripts use `CC`/`CXX` (default `cc`/`c++`) and record the compiler in `third_party/<dep>/.harm_toolchain`. CMake warns if HARM is configured with a different one. Example:
> ```
> CC=gcc-13 CXX=g++-13 bash install_all.sh
> cd ../build && CC=gcc-13 CXX=g++-13 cmake -DCMAKE_BUILD_TYPE=Release ..
> ```
> On macOS the scripts build against `SDKROOT=$(xcrun --show-sdk-path)` unless `SDKROOT` is set. Homebrew gcc may fail to compile against the newest Command Line Tools SDK, so point `SDKROOT` to an SDK your gcc supports if needed.


## Build the project

Create a build directory.
```
mkdir build && cd build
```

Run cmake.

```
cmake -DCMAKE_BUILD_TYPE=Release ..
```

Build all targets: harm and tests.
```
make
```

To profile HARM with gprof, configure with `-DHARM_PROFILE=ON`, which compiles and links with `-pg`. Every run then writes `gmon.out`, which `gprof build/harm gmon.out` reads. A default build writes no `gmon.out`.

### Mac OS only
* Install the libraries (specify a proper path using cmake) 
```
make install
```
* Add the libraries to the runtime library path
```
export DYLD_LIBRARY_PATH=<path_to_install_directory>/harm/lib:$DYLD_LIBRARY_PATH
```

## Run default tests

```
ctest            # every test: about 230, about 32 minutes
ctest -LE slow   # without the slow ones
```
The tests that need Verilator, Icarus, yosys or harm-coi's Python are registered only when those are found; CMake says which at configure time. `doc/DEVELOPER_GUIDE.md` lists the labels.


# How to use the miner  
HARM has two main inputs, a trace in the form of a vcd/csv file and a set of hints.
Hints consist of a set of propositions, templates and metrics; they are defined in a separate xml configuration file. 
The user can find several working examples in the "examples" directory.

## Run with a vcd trace

```
./harm --vcd trace.vcd --clk clock --conf config.xml
```

* clock is the signal used to sample time (every posedge).
* config.xml is the configuration file containing propositions and templates.
* Use --vcd-dir <DIRECTORY> to give as input a set of .vcd traces (concatenated in path order)
* IMPORTANT: see the options --vcd-ss and --vcd-r to make harm capture the correct VCD scope and signals

## Run with a csv trace

```
./harm --csv trace.csv --conf config.xml
```
* Use --csv-dir <DIRECTORY> to give as input a set of .csv traces (concatenated in path order)
* Note that you do not have to specify a clock signal when using a csv file, as each row is already considered a clock event.
* A CSV trace must contain the declaration of the design's variables in the first row, following a C/Verilog style.
	
Example of a valid csv file:
```
int var1, bool var2, float var3, logic [3:0] var4
23, 1, 34.7, xxxz
34, 0, 99.912, 0101
```


## Notes on input interpretation

### Supported Variable Types
Harm supports a comprehensive list of **C** and **SystemVerilog (SV)** variable types:

* **C Integers:** `bool`, `char`, `short`, `int`, `long int`
* **C Fixed-Width & Unsigned:** `int32_t`, `int64_t`, `uint32_t`, `uint64_t`, `size_t`, `unsigned {char|short|int|long int}`
* **Floating Point:** `float`, `double`, `shortreal`, `real`, `realtime`
* **SystemVerilog Integers:** `byte`, `shortint`, `int`, `longint`, `integer`, `time` (including `signed`/`unsigned` variants)
* **SystemVerilog Logic/Net:** `bit`, `reg`, `logic`, `wire` (including `signed` variants)

### Value Interpretation Rules
When reading traces, Harm interprets input values based on the variable type:

* **Base 10:** Used for all C integer types and SV 2-value integers.
* **Base 2:** Used for SV 4-value bit-vectors (e.g., `wire`, `reg`, `logic`, `int`).

> **Note:** For both C and SV types, if a type is explicitly **signed**, the input value is treated as a 2's complement integer.

### Formatting Binary Inputs (Base 2)
When providing binary inputs, leading zeros (left-padding) are **optional** for unsigned values or positive signed values. However, they are **mandatory** for negative signed values.

**Example:**
For a variable declared as: `logic signed [7:0] v1`

| Desired Value | Input Format | Interpretation |
| :--- | :--- | :--- |
| **4** (Positive) | `100` | Pads to `00000100` (Decimal 4) |
| **-3** (Negative) | `11111101` | **Must provide full binary representation.** Treated as 2's complement. |

Harm will always output base 2 values without leading zeros.


	
## Automatically generating a configuration file
To simplify the creation of a new test, HARM is capable of generating a sample configuration file using the variables found in the trace. The user might want to modify the generated configuration file to adapt it to her/his needs.

For vcd:
```
./harm --vcd trace.vcd --clk clock --conf path/to/newConfig.xml --generate-config
```
For csv:
```
./harm --csv trace.csv --conf path/to/newConfig.xml --generate-config
```

 HARM will create the configuration file on the path given as an argument.

From the RTL, `harm-coi --emit-config` (tools/harm-coi) writes a configuration whose propositions are the conditions, case labels, FSM states, comparisons and reset values of the design, with `origin="rtl"` and a `<coi>` element.

# The configuration file

> **Recommendation:** Always start from an automatically generated configuration file using the `--generate-config` option.

The configuration file is organized into **contexts**. Each context groups related hints, which primarily consist of propositions, templates, and metrics.

### XML Structure Example
```xml
<harm>
    <context name="c1">
        <prop exp="var1 && var2" loc="dt"/>
        <prop exp="var3 + var4 > 100" loc="dt"/>
        <prop exp="!var5 || !var6" loc="c"/>
        <prop exp="var10" loc="c"/>
        <prop exp="var11" loc="c"/>
        
        <numeric clustering="K,10Max,0.01WCSS,><,==,>=,<=" exp="var12" loc="c"/>
        <numeric clustering="K,10Max,0.01WCSS,==" exp="var13" loc="[dt]"/>
        <numeric clustering="K,10Max,0.01WCSS,><,==,>=,<=" exp="var7 + var8" loc="a"/>
        
        <template dtLimits="4A,3D,2D,-0.1E,U,O" exp="G({..#1&..}|-> X(P0))" />
        <template dtLimits="4A,3D,2D,-0.1E,U,O" exp="G({..#1&..}|-> X(P0))" />
        
        <edit rewrite="G({@(..##..,f) ##@(N,n1) @(P,s)}|->{##@(N,n2) @(P,t)})" 
              to="G({@(f)}|->{##@(n1+n2) @(t)})" 
              constraint='(s=="true" || s=="1") && n1!=2' />
        <edit remove="G({@(P,a)}|->{@(P,b)})" constraint="a==b" />

        <filter name="causality" exp="1-afct/traceLength" threshold="0.45"/>
        <sort name="pRepetitions" exp="1/(pRepetitions*2+1)" />
        <sort name="frequency" exp="atct/traceLength"/>
    </context>
</harm>
```
## 1. Proposition (`<prop>`)
Propositions are non-temporal boolean expressions defined in the `exp` attribute. They are used to fill placeholders in templates, while metrics are used to perform the final ranking of assertions.

### Data Types & Internal Representation
Harm supports standard C/C++ operators (boolean, relational, arithmetic, bitwise, string).

* **Integers:** C/C++ integer types are **2-valued integers** of their declared width (`char` 8 bits … `long int` 64), signed or unsigned. `integer` and `time` are 4-state, as in SystemVerilog.
* **Logic/Net:** Verilog types (e.g., `reg`, `wire`, `logic`) are represented as **4-value bit vectors** (0, 1, x, z) with a max width of **511 bits**.
* **Floats:** All float types are internally represented as **C doubles**.

> **Note:** All operators available for integer types are also supported for logic types. For the full grammar, refer to `src/antlr4/propositionParser/grammar/proposition.g4`.

### Operator precedence
Operators bind as in C and SystemVerilog (IEEE 1800-2017 Table 11-2), from the tightest:

| Operators | Notes |
| :--- | :--- |
| `x[i]`, `x[a:b]` | selects |
| `!` `~` `-` `+` (unary) | `!x` is 1 where `x` has no known 1 bit, else 0 (HARM's 2-valued rule) |
| `*` `/` | |
| `+` `-` | `x-1` needs no blanks |
| `<<` `>>` | |
| `<` `<=` `>` `>=` `inside` | a comparison gives 0 or 1, usable as a number: `(a < b) + 1`, `x < y < z` |
| `==` `!=` `===` `!==` | a Boolean compared with a number compares numbers: `(x > 0) == y` is `y == 0` or `y == 1` |
| `&`, then `^`, then `\|` | below the comparisons: `x & y == y` is `x & (y == y)` |
| `&&`, then `\|\|`, then `?:` | |

All binary operators are left-associative. A CSV `bool` is a 1-bit number wherever it is an operand of one of these operators (`a + a == 2`, `a ^ b`, `!a ^ b` is `(!a) ^ b`); a bracketed Boolean can be one too (`(a && b) ^ c`). HARM prints propositions with the brackets these rules need, so a printed proposition re-parses to itself. **Changed in v4:** `!x == y`, `x & y == y` and `(x > 0) == y` used to read `!(x == y)`, `(x & y) == y` and `(x > 0) == (y != 0)`; write those brackets if that is what you mean.

### Evaluation and conversions
Operations evaluate as in SystemVerilog (IEEE 1800-2017 §11.4, §11.6, §11.8), so that a mined assertion holds in a simulator exactly where it holds in HARM:
- **Signedness:** an operation is unsigned if any operand is unsigned (also for C types), and as wide as its widest operand; an unsized decimal literal is 32 bits (64 if it does not fit); each operand is extended from its own width, sign-extended only when the operation is signed.
- **Context-determined widths:** a comparison is computed at the width of its widest operand, and its arithmetic operands with it: with an 8-bit `ch`, `ch << am == 0` is computed at 32 bits (the literal `0`), `q + r == 5'd16` at 5 bits.
- **Shifts:** the amount is unsigned and taken at its own width; shifting by the width or more gives 0; `>>` is logical, `>>>` arithmetic on a signed value, `<<<` is `<<`. A shift never stops HARM.
- **Division by zero:** x for `logic` (false when compared), 0 for the 2-valued C types (they have no x).
- **x and z:** an x/z bit in an operand of `+ - * /` makes the whole result x; bitwise operators work bit by bit (as before); a comparison with an x/z operand is false (unchanged).
- **Printing:** a literal prints as text that re-parses to the same value and type: `4'b0x01` (not `4'bx01`, which means `4'bxx01`), `8'sb…` keeps its `s`, an unsigned C constant prints as a sized literal (`0x1F` as `8'b11111`), a real keeps its point (`2.0`).

### SystemVerilog Syntax in Propositions
Besides C/C++ operators, propositions accept these SystemVerilog forms:

| Form | Example | Notes |
| :--- | :--- | :--- |
| Based literals | `8'd9`, `4'hA`, `6'o7x`, `4'b1?0?`, `8'sd5` | `x`, `z` and `?` (= `z`) digits; `_` separators. A leading `x`/`z` digit extends to the full width. Values wider than the size are truncated, with a warning. Unsized `'h`/`'d`/`'o` literals are 32 bits wide. Unsized `'b` literals keep HARM's historical width (the number of digits). |
| Fill literals | `q4 == '1`, `r8 !== 'z` | `'0 '1 'x 'z` take the width of the other operand. A fill literal must meet a sized operand. |
| Concatenation | `{go, s} == 3'b110` | At least two items. Items can be logic, int (with its declared width) or bool variables. Unsized integer constants are not allowed (use e.g. `4'd3`). |
| Replication | `{2{q4}}`, `{4{1'b0}}` | |
| Sign casts | `$signed(sum) < -13'sd2047`, `$unsigned(sw) > 8'd200` | IEEE 1800-2017 §20.5: the argument's bits and width, the sign changed; the argument is self-determined. A VCD vector is unsigned in HARM, so `$signed(x)` is how a proposition reads a signal the RTL declares `signed`. |
| Conditional | `(go === 1'b1 ? cnt : 4'h0) > 4'd5` | As in SystemVerilog, `?:` has the lowest precedence: write it in parentheses when it is an operand of another operator. The condition is a proposition; the branches have a common type. |
| Case equality | `q4 === 4'b1x0z`, `q4 !== '0` | Bitwise identity, including `x` and `z` (always true or false). |
| Bitwise operators on `bool` | `a ^ b`, `~a & c`, `a ^ q4` | A CSV `bool` operand of `&`, `\|`, `^`, `~` (and of every numeric operator) is a 1-bit unsigned value, as in SystemVerilog (`a ^ q4` zero-extends `a`). In templates, `&` and `\|` stay temporal operators (`G(a & b -> c)` is `{a & b}`), so they are not bitwise inline there. |
| Hierarchical names | `u_core.state` | The same as `u_core::state` (the name used in VCD traces). |
| Bit and part selects | `asc[2]`, `off[6:3] == 4'd9` | On a vector with a declared range in the VCD (`[1:10]`, `[10:3]`, `[7:0]`), the indices are SystemVerilog's: inside the range and in its direction, otherwise an error. Assertions print them as written. Without a declared range (CSV traces), an index is a bit position counted from the right, from 0. Packed multi-dimensional vectors are seen flattened (`[1:0][3:0]` is `[7:0]`). Bit-blasted vectors (one VCD `$var` per bit) take the highest index as the MSB. |

Concatenation is supported in `<prop>`/`<numeric>`, not inline in templates (where `{...}` is a SERE).

> **x and z values.** HARM's propositions are always true or false, and a proposition and its negation are always complementary. Wherever a 4-valued value becomes a truth value, `x`/`z` counts as **false**:
> - a comparison (`== != < <= > >=`) is false if any bit of an operand is `x` or `z`;
> - a value used as a condition (`v`, `a[1]`) is true only if it has a known 1 bit;
> - `!`, `&&` and `||` then work on true/false values;
> - `===` and `!==` compare `x`/`z` exactly, as in SystemVerilog.
>
> **A SystemVerilog simulator differs** (IEEE 1800-2017 §11.4.4, §11.4.5, §11.4.7, §16.6). A comparison or condition can be `x`, `!`/`&&`/`||` propagate `x`, and an assertion treats a final `x` as false. On cycles where a signal has `x`/`z` bits, HARM and a simulator can therefore disagree, in both directions. With `a = 4'b10x1`, `b = 4'b1001`, `c = 4'b0001`, `p = 1'bx`, `w = 4'b00x0`:
>
> | Proposition | HARM | Simulator | Consequence |
> |---|---|---|---|
> | `!(a == b)`, `!(a < c)`, `!p`, `!w`, `p \|\| !p` | true | false (x) | HARM can mine an assertion that a simulator then sees fail on those cycles |
> | `a != c` (a known bit differs), `v != 4'b0` with `v = 4'b01x0` | false | true | HARM can miss an assertion that holds in simulation |
> | `a == b`, `a === b`, `a !== b`, `v` with `v = 4'b01x0` | same | same | — |
>
> **When it matters:** only on traces with `x`/`z` values, e.g. 4-state simulators (Icarus, commercial tools) before reset, uninitialised memories, or tri-state and inout nets (`z`). Verilator traces are 2-state, except possibly for such nets.
>
> **What to do:**
> - mine from cycles after reset;
> - write propositions with `===`/`!==` where `x`/`z` must be told apart (`sda !== 1'b0` instead of `!(sda == 1'b0)`): those agree with a simulator;
> - treat a "HARM holds, simulator fails" disagreement on an `x`/`z` cycle as this known difference.
>
> `tests/input/h1b` pins these values. An option with SystemVerilog's semantics was considered and not adopted: it would make a proposition and its negation both false on `x` cycles, which HARM's decision trees and reductions assume never happens.

### Invalid propositions
By default, a proposition that cannot be parsed stops HARM. With **`--skip-invalid-props`**, it is skipped with a warning (`Invalid proposition skipped`) and mining continues with the others.

### Signals named after HARM keywords
A trace may have variables named after HARM's keywords (`X`, `W`, `G`, `F`, `R`, `next`, `until`, `always`, `eventually`, `s_eventually`, `nexttime`, `substr`, `first_match`, `intersect`, `inside`, `and`, `or`, `not`, `true`, `false`). In a formula (a proposition, a template, an assertion file), write such a variable as a SystemVerilog escaped identifier: a backslash, the name and a blank, `\W `. A bare keyword keeps its meaning (`W` is the weak until, `true` the constant), so `G(\W  -> X \next )` reads the variables `W` and `next` with the operators `G` and `X`. In a proposition, a bare name that is a variable and not a proposition word (`true`, `false`, `and`, `or`, `not`, `inside`) stops HARM with a message naming the escape. Any other variable may be written escaped too (`\a ` is `a`). SVA output prints the plain name (`W` is a legal SystemVerilog name); HARM's own syntax (`--dump-to`, read back with `--ass-file`) prints the escaped form. harm-coi writes such signals escaped in the propositions it emits.

### Relations from the RTL (harm-coi)
`harm-coi --hints FILE --emit-config CFG` (with `--reset R`, or `--reset !R` for an active-low reset) adds to the configuration by default (`--no-relations` turns it off):
- **relations from assignments:** `x <= e` in a clocked process gives `x == ($past(e, 1) & M)`, `assign x = e` gives `x == (e & M)` (`M` the mask of `x`'s width, written only where SystemVerilog would truncate);
- **fixed templates:** an unconditional relation goes to `G({!R}|=> P0(4))` (registered) or `G({!R}|-> P0(5))` (combinational), so it is mined without unrelated antecedents; the reset values also go to `G({$fell(R)}|-> P0(3))`, the first cycle after the reset, which `disable iff (R)` does not switch off;
- **both polarities** of a 1-bit flag's reset-value predicate, and `x`/`!x` for a 1-bit signal that is only assigned;
- **single-cycle trees for relations:** a conditional relation or `$stable(x)` is a consequent of its own template, `G({..#1&..}|=> P0(7))` (`|->`, domain 6, for combinational logic), with `dtLimits="1D,3W,3A,-0.1E,U"`: the condition guarding an assignment is one cycle's, of up to three propositions. No `<numeric>` is written.
- **signed RTL:** a comparison of two signed operands is written on `$signed` (`$signed(sum) < -13'sd2047`; a negative constant is kept), a sign extension as `$unsigned($signed(x) + 13'sd0)` and a signed `>>>` as `$unsigned($signed(a) >>> n)` (self-determined, so the relation's unsigned mask cannot turn them unsigned).
- **constants:** a constant assigned to a whole signal outside the reset branch (`acc <= 12'sd2047` under `sum > 13'sd2047`) is a consequent `acc == 12'd2047` in the same single-cycle trees; not for a constant signal, a 1-bit target (both polarities already) or a lookup table (more than 8 distinct constants).

Such relations restate the RTL: mined from a design, they describe that design, bugs included. They catch a *changed* design (a regression, a mutant); a bug already in the RTL shows only when the statement is compared with the intent (the specification).

### One name per net (`harm-coi --aliases`)
A net that crosses a module port is dumped once per scope (`u_i2cSlave::sdaOut` and `u_i2cSlave::u_serialInterface::sdaOut`). Without `--aliases` each copy is its own signal, and HARM mines their equality and repeats other assertions once per copy. With `--aliases`, harm-coi gives the copies one name:
- **one net:** a port connection, `assign a = b` or `wire a = b` whose other side is a plain reference to one signal of an equivalent type (struct fields pair one by one), when nothing else drives the driven side and neither side is unknown or on the clock's path. An operator (`.rst(a | b)`), a select, a concatenation, a constant, a width change or an inout port is not one net. Trace values are never used;
- **the name kept** is the shallowest visible one (fewest scope levels), then a top input port, then a top output port, ties broken by string order. Predicates, hints, relations and cones use it, so the copies' predicates are one, and `assign a = b` gives no relation;
- **recorded** in `coi.json`'s `aliases`, `{kept: [merged names]}`, and in `--edges` (`alias kept = merged, ...`).

### Clock domains (`harm-coi --domains`)
harm-coi samples one clock. `--domains FILE` maps a design's clock domains first, without choosing one (`-o` is then optional):
- **domains:** one per clock root, a process's clock followed back through wires and ports, with its edges, its registers and its resets (the roots of their asynchronous controls). A clock made by logic or a register (a divider, a gate) is `derived`, `from` the domains it comes from;
- **crossings:** a register of another domain that reaches a domain's register through wires and logic, `{signal, from, to, into}`;
- **synchronizers:** a register fed through wires only by one foreign register, followed by a register fed only by it (the 2-flop chain), `{clock, from, first, second}`;
- **reset edges:** `reset_edges` gives each asynchronous reset's edge (`neg`: active low);
- **with `--reset NAME`**, each domain lists the given resets its registers read; `unclocked` lists the registers whose clock cannot be told.

`coi.json` and the other outputs are unchanged. The schema is `doc/schemas/domains.v1.json`.

**One domain (`--cut-domains`).** Without it, a register on another clock is `unknown`, and HARM treats unknown signals as in every cone, so they are mined on the sampling clock's ticks (assertions over two clocks). With it, every signal of another domain is cut: its registers, its clock, the top inputs only it reads and the signals computed only from those are no target, source, predicate, hint or relation, and the cones stop at them (`coi.json`'s `cut` lists them). A register fed from another domain, such as a synchronizer's first stage, is mined from its own domain's sources. On a single-clock design nothing changes.

### ⚠️ Important Warnings

> **VCD Traces & Hierarchies**
> If you are using a VCD trace, variables must include their full hierarchical path prefix.
> * *Example:* `test1::modn::a` refers to variable `a` inside module `modn`, instantiated in `test1`.
> * Check your VCD file to retrieve the exact path.

> **Type Conversions**
> When constructing expressions with mixed types (e.g., `char` and `int`, or `size_t` and `logic`), standard **C/Verilog implicit type conversion rules** apply (including overflow/underflow behavior).
> * See [C implicit conversion rules](https://en.cppreference.com/w/c/language/conversion) for details.

---

## 2. Numerics (`<numeric>`)
The `<numeric>` element allows you to automatically generate propositions using clustering algorithms. Harm can generate predicates over arithmetic expressions (e.g., `c == expression`, `c_min <= expression <= c_max`).

### Configuration Attributes
* `exp`: Specifies the numeric expression to analyze (supports `int`, `logic`, or `double`).
* `clustering`: A comma-separated list of options to customize the generation process.

### Clustering Options
| Option | Description |
| :--- | :--- |
| **K** | Use the **K-means** algorithm. |
| **C** | Use an algorithm to generate all **contiguous subsequences** of integer/logic data. |
| **\<N\>E** | **Exclude** the value `<N>` from clustering. Can be used multiple times.<br>_Note: `<N>` must be a base-10 integer or float; for a float numeric it is compared as a number (`2E` and `2.0E` exclude 2.0)._ |
| **\<N\>Max** | Keep only the **top N** generated propositions (ranked by support). |
| **\<F\>WCSS** | **Elbow Method:** Stop K-means when variance reduction drops below `<F>` (float between 0-1). |
| **==** | Generate propositions of the form: `<numeric-exp> == c` |
| **>=** | Generate propositions of the form: `<numeric-exp> >= c` |
| **<=** | Generate propositions of the form: `<numeric-exp> <= c` |
| **><** | Generate propositions of the form: `min <= <numeric-exp> <= max` |

> **Note:** When using the **C** (contiguous) option, propositions use the `SetMembership` operator instead of `>=` and `<=` to improve readability.

### Reference
For a detailed explanation of the clustering procedure in Harm, please refer to:
> S. Germiniani and G. Pravadelli, **"Exploiting clustering and decision-tree algorithms to mine LTL assertions containing non-boolean expressions,"** *2022 IFIP/IEEE 30th International Conference on Very Large Scale Integration (VLSI-SoC)*, Patras, Greece, 2022. [DOI: 10.1109/VLSI-SoC54400.2022.9939640](https://doi.org/10.1109/VLSI-SoC54400.2022.9939640)

## 3. Domains
HARM allows the definition of **"domains"** to restrict which propositions (or numerics) can be inserted into specific placeholders.
* **Assignment:** Use the `loc` attribute in `<prop>` or `<numeric>` tags.
* **Multiple Domains:** A single proposition can belong to multiple domains.
* **Default Behavior:** If the `loc` attribute is omitted, the proposition is available in **all** global domains.

### Global Domains
There are 4 reserved global domains:

| Domain | Description |
| :--- | :--- |
| **`a`** | Used only to fill placeholders in the **antecedent** (excluding decision tree operators). |
| **`c`** | Used only to fill placeholders in the **consequent**. |
| **`ac`** | Used in placeholders appearing in **both** the antecedent and the consequent. |
| **`dt`** | Used only to fill **Decision Tree (DT) operators**. |

### Local Domains
You can define custom "local" domains using **unsigned integers** as IDs in the `loc` attribute (e.g., `loc="1"`, `loc="1,2"`). These IDs can be referenced in template placeholders to narrow the search space.

### Advanced: Numerics in Decision Trees
By default, numerics are processed using a clustering algorithm on the **entire trace**. However, when using DT operators, you can delegate the generation process to the DT algorithm (which selects specific parts of the trace). This behavior is controlled by square brackets `[]`.

| Syntax | Behavior |
| :--- | :--- |
| `loc="1"` | **Pre-generation:** Harm generates propositions using the *entire trace*. The results are assigned to domain `1`. |
| `loc="[1]"` | **Delegation:** The numeric is passed raw to the Decision Tree algorithm. It is used only in DT operators containing domain `1`. |
| `loc="[dt]"` | **Global Delegation:** The numeric is used in **all** DT operators. |

---

## 4. Template (`<template>`)
Templates define the structural patterns for mining assertions. They follow the form `G(antecedent -> consequent)` and support most LTL/SVA operators (PSL, SpotLTL, and mixed cases).

* **Placeholders:** Variables in the form `P<N>` (e.g., `P0`, `P1`).
* **Domain Restriction:** Placeholders can specify allowed domains using `P<N>(id1, ...)` to restrict which propositions fill them.
    * *Example:* `G(P0 && P1 -> P2 W P3)` has 4 placeholders.
    * *Example:* `P0(1, c)` accepts propositions from local domain `1` or global domain `c`.

* **Invariants:** `G(P0)` (or `G(<formula>)`, without an implication) mines invariants. It is read as `G(true -> P0)`, so its placeholders take consequent (`c`) propositions, and it is printed back as `G(P0)`. Decision-tree operators need an implication and are not allowed in invariants. Causality-type metrics are not meaningful for invariants.

> **Grammar Reference:** For the full grammar, check `src/antlr4/temporalParser/grammarTemporal/temporal.g4`.

### Decision Tree Operators (DTOs)
There are three special placeholders that invoke a DT algorithm to synthesize complex expressions. These can only be used **once** in the antecedent.

| Operator | Function | Example Expansion |
| :--- | :--- | :--- |
| `..&&..` | Synthesizes a conjunction. | `v1 && v2 && ... && vn` |
| `..##1..` | Synthesizes a sequence with delay 1. | `v1 ##1 v2 ... ##1 vn` |
| `..#1&..` | Synthesizes a sequence of conjunctions. | `(A && B) ##1 (C && D)` |

> **Note:** DTOs also support domain restrictions, e.g., `..&&..(id1, id2)`.

### DTO Configuration (`dtLimits`)
Templates using DTOs may specify a `dtLimits` attribute to configure the decision-tree algorithm. The parameters are comma-separated (e.g., `dtLimits="4A,3D,U"`).

#### Structural Limits
| Param | Description |
| :--- | :--- |
| **`<N>`A** | **Max Operands:** The maximum number of atomic propositions to add. |
| **`<N>`D** | **Max Temporal Depth:** The maximum number of temporal operands (delays) to add. |
| **`<N>`W** | **Max Width:** The maximum number of propositions to add at a specific depth level. |

#### Search Strategy & Heuristics
| Param | Description |
| :--- | :--- |
| **S** | **Sequential:** Constructs expressions in strict order (e.g. `i3 ##1 i2 ##1 i1` → `o1`). |
| **U** | **Unordered:** Can add operands in any order. |
| **COV** | **Coverage:** Use a coverage-based heuristic to split the dataset. |
| **ENT** | **Entropy:** Use an entropy-based heuristic to split the dataset. |

#### Effort & Constraints
| Param | Description |
| :--- | :--- |
| **`<F>`E** | **Computational Effort:** Controls how many candidates are selected to split the search space.<br>• **E < 0:** Minimal effort, keeps only the best candidate.<br>• **E = 0:** Use all best candidates (tied score).<br>• **0 < E <= 1:** Use top `E` percent of candidates.<br>• **E > 1:** Use top `N` candidates. |
| **O** | **Offset:** Returns assertions obtained by negating the consequent of a generic implication that is false whenever the antecedent is true. |
| **!N** | **No Negation:** Prevent the DT from generating negated propositions (Default: Enabled). |
| **PF** | **Perfect Fit:** Force `ATCF == 0` in every split. Reduces quantity but increases quality (Default: Disabled). |
| **DRP** | **Don't Reuse Props:** Prevent reusing the same proposition multiple times in a path. |
| **DRN** | **Don't Reuse Numerics:** Prevent reusing the same numeric multiple times in a path. |
| **DR** | **Don't Reuse:** Enables both `DRP` and `DRN`. |
  
### SystemVerilog features

#### Set Membership
Harm supports the standard SystemVerilog (SVA) set membership operator:

```systemverilog
<exp> inside { <numeric_range>, <numeric>, ... }
```

**Syntax:**
* **Ranges:** Defined using square brackets `[<min>:<max>]`.
* **Operands:** `<numeric>` can be any integer or logic expression.


* **Open Ranges:** The `$` token can be used to specify the minimum or maximum limit of the variable type (e.g., `[0:$]` represents 0 to max).
* **Behavior:** The expression evaluates to `true` if `<exp>` is contained within the set defined by `{...}`.


#### Functions
Harm supports the use of standard SystemVerilog Assertion system functions in both the **propositional layer** (inside propositions and numerics) and the **temporal layer** (inside templates).

| Function | Description |
| :--- | :--- |
| `$stable(<exp>)` | Returns true if the expression has not changed from the previous cycle. |
| `$rose(<exp>)` | Returns true if the expression changed from 0 to 1 (rising edge). |
| `$fell(<exp>)` | Returns true if the expression changed from 1 to 0 (falling edge). |
| `$past(<exp>, <uint>)` | Returns the value of the expression `<uint>` cycles ago. |

**Layer Constraints:**
* **Temporal Layer:** The `<exp>` must be a single placeholder (e.g., `P0`) or a complete boolean proposition.
* **Propositional Layer:** The `<exp>` can be any boolean or logic expression.
    * *Note:* The `$past` function also supports float types in this layer.

#### Metric
A metric is a numeric formula that measures the impact of specific assertion features. Metrics determine the final ranking of assertions and can be used in two ways:

1.  **Filtering:** Associated with a `threshold`. Assertions scoring below this threshold are strictly discarded.
2.  **Sorting:** Used to calculate an overall score to rank the remaining assertions.

**Available Assertion Features**
The following variables can be used to construct metric formulas.

**1. Contingency Table Metrics**
These variables represent the number of time units where specific conditions hold regarding the Antecedent (A) and Consequent (C).

| Variable | Condition (Antecedent $\rightarrow$ Consequent) |
| :--- | :--- |
| **atct** | Antecedent **True** $\rightarrow$ Consequent **True** |
| **afct** | Antecedent **False** $\rightarrow$ Consequent **True** |
| **auct** | Antecedent **Unknown** $\rightarrow$ Consequent **True** |
| **atcf** | Antecedent **True** $\rightarrow$ Consequent **False** |
| **afcf** | Antecedent **False** $\rightarrow$ Consequent **False** |
| **aucf** | Antecedent **Unknown** $\rightarrow$ Consequent **False** |
| **atcu** | Antecedent **True** $\rightarrow$ Consequent **Unknown** |
| **afcu** | Antecedent **False** $\rightarrow$ Consequent **Unknown** |
| **aucu** | Antecedent **Unknown** $\rightarrow$ Consequent **Unknown** |
| **ct** | Total time units where Consequent is **True** |

**2. Trace & Complexity Metrics**
* **`traceLength`**: Total length of the trace (sum of lengths if multiple input traces are used).
* **`complexity`**: The number of variables used in the assertion.
* **`pRepetitions`**: The number of repeated propositions in the assertion.

**3. Fault Analysis Metrics**
* **`faultCoverage`**: Number of faults covered by the assertion.
* **`nfCovered`**: Alias for `faultCoverage`.
* **`nFaults`**: Total number of faulty traces provided as input.

## Cone of influence (`<coi>`)
A context can name a cone-of-influence description of the design (`coi.json`, schema `doc/schemas/coi.v1.json`): for every signal in the trace, which signals can influence it and through how many registers (depth). The path is relative to the configuration file:
```xml
<coi file="design_coi.json" mode="rank"/>
```
In `rank` mode nothing is pruned. Three metric variables become available for `<sort>` and `<filter>`:

| Variable | Meaning |
| :--- | :--- |
| `coiFrac` | fraction of the antecedent propositions whose variables are all in the cone of the consequent's variables |
| `coiDepthFit` | fraction of antecedent propositions placed at a delay, relative to the consequent, that matches a depth of the cone. Under `until`, `eventually`, repetitions and ranges, being in the cone is enough |
| `coiUnknown` | number of antecedent propositions with a signal the cone file does not know (these are never penalised) |

An assertion without antecedent propositions (e.g. an invariant) scores 1. Example: `<sort name="structure" exp="coiDepthFit"/>`. See `doc/plan/DECISIONS.md` for the exact definitions.

**`mode="filter"`** prunes the search instead of ranking, GoldMine-style.
- **What is pruned:** for each consequent, antecedent propositions outside its cone are never tried.
  - Permutations of plain templates that use such a proposition are removed before mining.
  - Decision-tree candidates are restricted to the consequent's cone.
- **What counts as in the cone:** the same rule as `coiFrac`, so every assertion has `coiFrac` = 1. All variables of the proposition must be in the cone. Unknown signals count as in the cone. Propositions without variables, and placeholders shared by the antecedent and the consequent, are kept.
- **The other metrics** (`coiDepthFit`, `coiUnknown`) are still computed and can be used to sort.
- **Statistics:** HARM reports the search space before and after pruning, and `--dump-assertion-info` records it under `coiFilter`.
- **Assumes the RTL is correct.** Behaviour that an RTL bug removed or added cannot be mined, and HARM warns about it once. Use `mode="rank"` when looking for bugs.
- **A proposition written in the template itself** (`G({!rst}|=> P0)`, `G({$fell(rst)}|-> P0)`) is not filtered, only what placeholders load.
- **Not "rank mode minus out-of-cone assertions."** For plain templates the two are the same. With decision trees, pruning changes what the greedy tree explores, so filter mode can find in-cone assertions that rank mode misses. The guarantee is that filter mode gives the same result as rank mode on a configuration from which you deleted, for each consequent, the propositions outside its cone.

**`depth="any|bounded|exact"`** (filter mode only; default `any`) also uses the depths of the cone. An antecedent proposition is checked at its distance `d`, in cycles, from each consequent proposition:

| `depth` | A proposition is kept if each of its signals… |
| :--- | :--- |
| `any` | is in the cone of a consequent signal (as above) |
| `bounded` | reaches a consequent signal with `0 ≤ d ≤` its largest depth, or is saturated and `d ≥ 0` |
| `exact` | reaches a consequent signal with `d` among its depths, or is saturated and `d > max_depth` |

- **Example:** `y` gets `a` at depths 0 and 2.
  - `G(a -> X y)` (`d` = 1) is kept by `bounded`, not by `exact`;
  - `G(a -> X X X y)` (`d` = 3) is kept by neither.
- **Offsets:**
  - with `|->` the consequent starts at the end of the antecedent, with `|=>` one cycle later, and with `->` together with the antecedent;
  - a proposition after the consequent (`d < 0`) never fits;
  - where the offset is not fixed (`until`, `eventually`, repetitions, ranges), being in the cone is enough.
- **Decision trees:** each position of the operator has a fixed distance from the consequent. In `{..##1..} |-> c`, the last element is at distance 0, the one before at 1, and so on. A candidate is tried only at the positions where it fits.
- **The rule is `coiDepthFit`'s,** so with `exact` every assertion has `coiDepthFit` = 1.
- **Statistics:** the (candidate, position) pairs the trees tried, before and after the depth filter, in the info message and under `coiFilter` (`dtPairsBefore`, `dtPairsAfter`).

Propositions and numerics can carry an `origin` attribute (free text, e.g. `origin="spec"`), reported by `--dump-assertion-info`.

## Editing Rules Configuration

Users can define assertion editing rules using the `<edit>` tag. These rules allow for the automated removal or rewriting of mined assertions based on pattern matching.

### Rule Attributes
The `<edit>` tag supports two primary attributes:

* **`remove`**: Defines a pattern to identify assertions that should be directly discarded.
* **`rewrite`**: Defines a pattern to identify assertions to be modified. This must be paired with the `to` attribute, which defines the new structure of the assertion.

### Pattern Matching Syntax
The matching logic relies on the `@` operator. This operator ignores spaces when matching assertions.

#### 1. The `@` Operator
All propositions within a rule must be matched using this operator. It is used in two forms:
* **Match only:** `@(<type>)` matches a specific expression type.
* **Match and Capture:** `@(<type>, <var>)` matches the type and stores the resulting string in a variable named `<var>`.

#### 2. Supported Expression Types
You can match specific expression categories using the following type codes:

| Type Code | Description | Example Context |
| :--- | :--- | :--- |
| **P** | Propositions | `@(P)` matches a boolean proposition. |
| **N** | Unsigned Integers | `@(N)` matches a numeric value. |
| **..##..** | DT Operator Expressions | `@(..##..)` Matches expressions of the form p_1 \#\#1 p_2 ... \#\#1 p_n. |

---

### Rewriting and Constraints

When using the `rewrite` attribute, captured variables can be manipulated to generate a new valid assertion.

#### Variable Usage in `to` Rules
* **Standard Rewrite:** Variables captured in the `rewrite` rule are inserted into the `to` string using `@(<var>)`.
* **Arithmetic Operations:** Variables captured as type **N** (Numeric) can be used in arithmetic expressions.
    * Supported operators: $+$, $-$, $*$, $/$.
    * *Example:* If `n1` and `n2` are numeric variables, `@(n1+n2)` will generate a string representing the sum of their values.

#### Defining Constraints
Both `remove` and `rewrite` rules accept an optional `constraint` attribute. This is a boolean expression that must evaluate to **true** for the rule to apply.

**Data Types in Constraints:**
* **Type N:** Treated as **Unsigned Integers** (allows arithmetic).
* **Type P or ..##..:** Treated as **Strings**.

**String Operations:**
* **Equality:** `<var> == "<stringConstant>"`
* **Concatenation:** `<string> + <string>`
* **Substring:** `<string>.substr(index, length)` (follows C/C++ semantics).

---

### Example

The following example demonstrates a rule that rewrites an assertion based on specific conditions.

**The Rule:**
```xml
<edit 
    rewrite="G({@(..##.., f) ##@(N, n1) @(P, s)} |-> {##@(N, n2) @(P, t)})" 
    to="G({@(f)} |-> {##@(n1+n2) @(t)})" 
    constraint='(s == "true" || s == "1") && n1 != 2' 
/>
```

**Breakdown:**

1. **Capture:**
* `f` captures a DT expression.
* `n1` and `n2` capture integers.
* `s` and `t` capture propositions.


2. **Constraint Check:**
* The rule only applies if the string `s` is "true" OR "1".
* AND if the integer `n1` is not equal to 2.


3. **Output Generation (`to`):**
* It reconstructs the assertion using `f` and `t`.
* It calculates the sum of  and inserts the result into the new temporal operator.

- If the above rewrite rule is applied to assertion G({p1 ##1 p2 ##1 true} |-> {##3 p3}), the resulting assertion becomes G({p1 ##1 p2} |-> {##4 p3}).

# harm-coi: cones and predicates from the RTL
`tools/harm-coi` reads SystemVerilog RTL and writes the `coi.json` that `<coi>` reads: for every signal, the signals that can influence it, and through how many registers.
- **`--predicates`** adds the RTL's own predicates (conditions, case labels, FSM states, comparisons, reset values) as propositions with `origin="rtl"`.
- **`--emit-config`** writes a ready-to-run HARM configuration from them.

```
pip install -e tools/harm-coi          # Python >= 3.11
harm-coi --top <module> --files <rtl.sv>... --vcd-scope tb::dut --vcd-recursion 1 \
         --vcd trace.vcd -o coi.json [--predicates] [--emit-config config.xml]
```
See `tools/harm-coi/README.md` for what a cone means, which signals are reported as unknown, and the predicate rules.

#  How to check an assertion
The template expression has an additional parameter "check", if it is set to "1" then the miner analyses the corresponding assertion on the given trace, if the assertion does not hold on the input traces, it reports the cause of failure. Example:
```
<template check="1" exp="G({v1} |-> {(v2<10 && v3) && (v4==8 && v5)})" />
``` 
Note that the template must be fully instantiated (no placeholders).

### Checking many assertions on many traces (`--check-only`)
`--check-only` checks assertions without mining: the `check="1"` templates of the configuration and, with
`--check-file <FILE>`, one assertion per line (`--conf` can then be left out). Each trace file is checked on its own:
every cycle may start an attempt; an attempt whose window passes the end of the file (or a `--reset` cut) is pending
and does not fail; an attempt that would fail but reads an `x` or `z` value of one of the assertion's variables (VCD
traces) is unknown. The verdict per assertion and file is `fails` (at the first failing attempt), else `unknown`, else
`holds`, or `vacuous` if no antecedent held. The assertions are split over `--max-threads` threads.
```
harm --vcd-dir golden/ --vcd-ss tb::dut --vcd-r --clk clk --check-only --check-file assertions.txt \
     --fd mutants/ --check-json result.json --max-threads 8
```
With `--fd <DIRECTORY>`, each entry of the directory is a fault: a trace file, or a directory whose trace files
(searched recursively) are that fault's traces. An assertion kills a fault if it fails on one of the fault's files and
does not fail on the golden traces.

`--check-json <FILE>` writes `{"format": "harm-check", "version": "1", "harm", "golden": [{"file", "length"}],
"faults": [{"name", "files": [{"file", "length"}]}], "assertions": [...]}`; each assertion has `index` (its order in
the input), `context`, `text` (as HARM prints it), `golden: {"verdict", "files": [...]}` and, with `--fd`, `faults:
[{"name", "verdict", "files": [...]}]` and `kills` (the names of the faults it kills). Each file entry has `file`,
`verdict`, `first_fail` (`{"start", "end"}` of the first failing attempt, in the file's own cycles, or `null`) and
the numbers of `failing`, `unknown` and `pending` attempts and of `ant_hits` (attempts whose antecedent held and
that held). Without `--check-json`, one line per assertion is printed: its verdict on the golden traces and its text.
 
# Optional Arguments

### Logging Flags
| Flag | Description |
| :--- | :--- |
| `--help` | Show options. |
| `--isilent` | Disable all **info** messages. |
| `--psilent` | Disable all **progress bars**. |
| `--silent` | Disable **all** outputs. |
| `--wsilent` | Disable all **warnings**. |

#### Logging Details
Harm produces three main types of textual outputs:
* **INFO:** Reports execution information (Black color; execution continues).
* **WARNING:** Reports potential errors (Yellow color; execution continues).
* **ERROR:** Reports critical errors (Red color; execution halts).

> **Note:** Warnings and Errors are automatically appended in JSON format to `warning.log` and `error.log`. Do not manually edit these files.

---

### Trace Configuration
* **`--reset <String>`**
    Defines a propositional expression `pr` to represent a reset in a trace. Harm will not mine assertions where the behavior starts before the reset activates (`pr` is true) or ends after the reset becomes inactive (`pr` is false).

* **`--vcd-ss <string>`**
    Specify a scope of signals in the `.vcd` traces.
    * *Format:* `root_scope::sub_scope::sub_sub_scope::...::signal`

* **`--vcd-r=<uint>`**
    Recursively add signals for sub-scopes.
    * *Default:* Max depth of VCD.
    * **WARNING:** Signals in sub-scopes (relative to the root) require a scope prefix in the configuration file (and in the clock signal specified with `--clk`). If `--vcd-ss` is used, that scope becomes the root.

* **`--vcd-unroll=<uint>`**
    Create a context for each scope when generating the config file.
    * *Default:* Max depth.
    * *Constraint:* Mutually exclusive with `vcd-r`.

* **`--split-logic`**
    Generate a config file where all bivectors are split into single-bit variables. Must be used with `--generate-config`.

* **`--force-int`**
    Force all logic variable types to be treated as integers (`x` and `z` values will be treated as 0).

---

### Assertions & Ranking
* **`--max-ass <uint>`**
    The maximum number of assertions to keep after ranking.

* **`--dump-assertion-info <FILE>`**
    Write, for every kept assertion, a JSON record with its context, text, metric values (contingency table, `complexity`, final score, and the `<coi>` metrics when available) and its propositions (text, antecedent or consequent, cycle offset, variables, `origin`).

* **`--dump-prop-table <FILE>`**
    Write the proposition table (`prop-table` v1) as JSON: for every context, its propositions and the value HARM's evaluator gives each at every cycle of the trace. It is written when the configuration has been read, before mining, and changes nothing else; for the table alone, a configuration without templates is enough. It is what the miner portfolio's SAT miner reads instead of the traces.
    - **Header:** `format` (`prop-table`), `version` (`1`), `harm` (the version), `sampling` (`{"input": "vcd", "clock": <--clk>, "edge": "posedge", "values": "preponed"}`: the values just before each rising edge; or `{"input": "csv"}`: a row is a cycle), `length` (cycles), `traces` (each input file, in the order they were concatenated, with its `first` and `last` cycle), `segments` (the trace's cuts as `[first, last]`: the end of each file and, with `--reset`, of each reset interval). With `--vcd-dir`/`--csv-dir`, the files are in path order.
    - **Per context:** `propositions`, each with `id`, `text` (Spot LTL, as in `--dump-assertion-info`), `domains` (`a`, `c`, `ac`, `dt` or a domain number), `source` (`prop` or `numeric`, with `numeric` the numeric it was expanded from), `origin` (or `null`), and `values`: one character per cycle, `1` where the proposition is true, else `0` (x/z as in "x and z values"). A text listed twice in the configuration is one entry, with the union of its domains.
    - **`unexpanded_numerics`:** numerics with a bracketed domain (`loc="[dt]"`) are clustered by the decision tree while it mines, differently for every template, so they have no propositions in the table. Write `loc="dt"` to have them expanded over the whole trace, and listed.

* **`--dump-coi-report <FILE>`**
    Write, for every context with a `<coi>`, an out-of-cone report as JSON. It is computed from the configuration and the cone file, and does not change mining.
    - **For each consequent proposition** (domain `c` or `ac`), it lists the antecedent propositions and numerics (every other domain) that cannot influence it, with their `origin` and the signals outside the cone (`outside`). The rule is the one filter mode prunes with: a proposition is out if one of its signals is not in the cone of any consequent signal.
    - **Propositions HARM cannot decide** go to `unknown`, never to "out": a signal the cone file does not know, or a consequent whose cone is unknown (`coneUnknown`).
    - **Use:** a proposition with `origin="spec"` outside the cone is a disagreement between the specification and the RTL.
    - A context without `<coi>` is listed with `"coi": null`.
    - Numerics expanded into propositions (`loc="dt"`, not `"[dt]"`) are reported as their propositions, which do not carry the numeric's origin.

* **`--reduce <syntactic|equiv|implies>`**
    How redundant assertions are removed.
    * `syntactic` (default): assertions with the same text (ignoring spaces and brackets) and the same contingency table.
    * `equiv`: assertions are also merged when they differ only in **equivalent propositions**, e.g. `cnt == 4'd9` vs `4'd9 == cnt`. Equivalence is proved with Z3 under HARM's semantics, including `x`/`z`: `a != b` and `!(a == b)` are *not* merged, because they differ when `a` has `x` bits. A timeout or an unknown result never merges anything. Of a merged group, the assertion with the smallest text is kept.
    * `implies`: everything `equiv` does. In addition, an assertion is dropped when another kept assertion **implies** it, e.g. `G({a && b} -> c)` is implied by `G(a -> c)`.
      * Propositions keep their boolean structure (`&&`, `||`, `!`); the comparisons inside them are compared with Z3, as in `equiv`.
      * An implication is claimed only if it holds both over infinite words (proved with Spot, which is what SVA and formal tools need) and on every finite trace as HARM evaluates it, where an assertion still pending at the end of the trace holds.
      * Only **safety** assertions of the form `G(antecedent -> consequent)` with a fixed-length antecedent are reduced; the others (`F`, `[*]`, `##[m:n]`, …) are always kept.
      * Only assertions sharing a proposition are compared (or, with `--atom-premises`, linked by a fact).

  Example (`tests/input/h3/reduce.xml`: `c = a || d` on the trace; the templates `G(P0 -> P1)` and `G(P0 && P1 -> P2)`). Of the five mined assertions, the three conjunctions are implied by `G(a -> c)` or `G(d -> c)`:
<!-- example -->
```
$ harm --csv tests/input/h3/reduce.csv --conf tests/input/h3/reduce.xml --reduce implies \
    --dump-implications $OUT/implications.json > /dev/null
$ cat $OUT/implications.json
{"context": "default", "dropped": "G({a && b} -> c)", "kept": ["G(a -> c)"], "relation": "implied"},
{"context": "default", "dropped": "G({a && d} -> c)", "kept": ["G(a -> c)", "G(d -> c)"], "relation": "implied"},
{"context": "default", "dropped": "G({b && d} -> c)", "kept": ["G(d -> c)"], "relation": "implied"}
```
* **`--implies-max-pairs <N>`** (with `--reduce implies`; default `0`: no cap)
    Only the pairs of assertions that share a consequent atom (or whose consequent atoms a proved fact links) are checked. With a cap `N` > 0 and more than `N` such pairs in a context, HARM skips the implication step for it and says so; the equivalence step still runs, so the kept assertions are those of `--reduce equiv`. `--dump-assertion-info` records, per context, `"implication": {"pairs", "maxPairs", "skipped", "dropped", "seconds"}`.
* **`--implies-workers <N>`** (with `--reduce implies`; default: `--max-threads`, from 2,000 pairs per worker)
    The implication step's pairs are checked in `N` worker processes (each with its own copy of BuDDy's and Spot's state) and merged in the pairs' order, so the result does not depend on `N`.
* **`--deadline <S>`**, **`--mine-deadline <S>`** (seconds from HARM's start)
    With `--deadline`, the implication step checks pairs until then; a pair not checked counts as unrelated, so nothing is dropped that would not have been (fewer drops). With `--mine-deadline` (default: 0.75 of `--deadline`), mining starts no template, permutation or decision-tree step after it, and what was mined is qualified and written. `--dump-assertion-info` records `"deadline": {"deadline", "mineDeadline", "mineCut", "permutationsDone", "permutationsTotal", "templatesNotStarted"}` (written even when nothing was mined) and, per context, the implication step's `"unchecked"` pairs and `"deadlineHit"`.
* **`--atom-premises`** (with `--reduce implies`), **`--atom-premises-max <N>`** (default 2000)
    Also use facts between the comparisons inside propositions, proved with Z3 under HARM's semantics (x/z included):
    - implications, e.g. `cnt > 9` implies `cnt > 8`;
    - exclusions, e.g. `state == 1` excludes `state == 2`.

    So `G(cnt > 4'd8 -> b)` drops `G(cnt > 4'd9 -> b)`, and `G(a -> state == 2'd1)` drops `G(a -> !(state == 2'd2))`.
    - **The facts are assumed by both checks** (Spot, and HARM's finite-trace model). They hold on every trace HARM evaluates.
    - **They respect HARM's x/z rule:** `cnt != 1` implies `!(cnt == 1)`, but not the converse.
    - **Which pairs are asked:** only comparisons over a common variable, at most `N` Z3 queries per reduction. Beyond that, HARM prints a message and the reduction stays sound, only weaker.
    - **Where it helps:** outputs with numeric ranges or FSM states. It removed at least 16–22% of the survivors of `--reduce implies` on such examples.
* **`--keep <stronger|weaker|ranked>`** (with `--reduce implies`)
    Which side of an implication is kept: `stronger` (default) keeps the implying assertion, `weaker` keeps the implied one, and `ranked` keeps the better ranked. Equivalent assertions keep the smallest text.

* **`--dump-implications <FILE>`** (with `--reduce implies`)
    Write a JSON record for every dropped assertion, all contexts in one file: `{"version": "1", "implications": [{"context", "dropped", "kept": [...], "relation"}]}`, where `kept` lists the kept assertions that imply it (or that it implies, with `--keep weaker`), and `relation` is `implied`, `implies` or `equivalent`. With `--atom-premises`, a record whose claim needed facts between atoms also has `"premises": ["cnt > 4'b1001 -> cnt > 4'b1000", ...]`.

* **`--min-frank <float>`**
    Minimum final ranking score (0.0 to 1.0). All assertions below this level are discarded.

* **`--keep-vac-ass`**
    Do not discard vacuous assertions.

* **`--include-ass <FILE>`**
    Create a new context named `external` populated with assertions from the provided FILE (one per line). If an `external` context already exists in the config, assertions are appended to it.

* **`--sample-by-con`**
    If the number of mined assertions exceeds `--max-ass`, select assertions by favoring consequent diversity.

* **`--interactive`**
    Enable interactive assertion ranking.

* **`--print-logic-as-int`**
    Logic constants are printed in integer format rather than binary (`x` and `z` bits treated as 0).

* **`--dont-normalize`**
    Print assertions with non-normalized ranking metrics.

#### Output Formats
* **`--sva`**: SystemVerilog Assertion format, e.g. `always (req |=> ack)`.
* **`--sva-assert`**: Simulable SVA format: `assert property (@(posedge <input_clk>) (<property>))`.

  The SVA output is valid SystemVerilog and is accepted by common tools such as Verilator. Specifically:
  - `true`/`false` are printed `1'b1`/`1'b0`;
  - hierarchical names use `.`;
  - `p |-> nexttime q` is printed `p |=> q`, and `nexttime[n]` as `##n`, when `q` is boolean;
  - **HARM's `->` with an antecedent longer than one cycle** starts its consequent together with the antecedent, while SVA's `|->` starts it at the antecedent's end. It is therefore printed re-anchored at the end. For example:
    - `G({a ##1 b} -> X c)` is printed `a ##1 b |-> c`;
    - `G({a ##1 b} -> c)` is printed `a ##1 b |-> $past(c, 1)`.

    When that is not possible (an antecedent of variable length, or a non-Boolean consequent), it is printed with `implies`, which starts both sides together: `(a and nexttime b) implies nexttime c`. A single-cycle `->` (`a |=> b`) is printed as before.
  - unbounded eventually is printed `s_eventually`;
  - brackets follow SVA's operator precedence (IEEE 1800-2017 Table 16-3), which differs from HARM's: in SVA, `until` binds looser than `and`/`or`, and `s_eventually` looser than everything. So `(b W c) && F d` is printed `(b until c) and (s_eventually d)`.
* **`--trace-end <harm|sva>`**: how an assertion instance still pending at the end of a trace is judged.
  * `harm` (default): it holds. Every operator is treated as weak at the end of the trace, as HARM always has.
  * `sva`: as in a SystemVerilog simulator at the end of a simulation (IEEE 1800). A pending instance holds if its pending obligation is weak (`nexttime`, `until`, `always`, sequences), and fails if it is strong:
    * `s_eventually p`, i.e. `F p`;
    * `not nexttime p`, i.e. `!X p` = `s_nexttime !p`;
    * `not (p until q)`.

    For example, `G(a -> F b)` fails on a trace whose last `a` is never followed by `b`, and `G(a -> !X b)` fails when `a` holds on the last cycle.
  * Use `sva` when the mined SVA will be checked by a simulator. Each input trace (`--csv-dir`, `--vcd-dir`) ends separately. `--reduce implies` follows the selected semantics.

  `<edit>` rules still match the previous printing (`true`, `::`, `nexttime`, `eventually`), so existing rules keep working.
* **Spot LTL (the default output):** a proposition with `&&`, `||` or `^` at its top is printed in brackets under `X`, `F`, `!`, `W`/`U` and `R` (and `||`/`^` under `&&`), because Spot binds those operators tighter: `G(a -> X(b && c))`, not `G(a -> Xb && c)`.
* **`--psl`**: PSL format.
* **`--spotltl`**: Spot LTL format.

---

### Dumping
* **`--dump-to <PATH>`**
    Dump assertions to a file or directory.
    * If `<PATH>` is a **Directory**: Each context is dumped to a separate file within it.
    * If `<PATH>` is a **File**: All assertions are dumped to this single file.

* **`--dump-stat`**
    Dump mining statistics to file.

* **`--dump-vac-ass <FILE>`**
    Dump vacuous assertions to file.

* **`--ddd <DIRECTORY>`**
    Dump debug data (useful for understanding internal generation).

* **`--dump-trace-as-csv <FILE>`**
    Write the input trace(s) as a CSV file, then exit.

* **`--dont-print-ass`**
    Do not print the table of mined assertions (useful with `--dump-to`).

* **`--check-dump-eval <DIRECTORY>`**
    For each `check` assertion, dump the evaluation on the input traces to `<DIRECTORY>/<k>_<text>.csv`, one row per cycle: `t, Ant, Shift, Con, Ass` (the antecedent, its shift, the consequent, and the assertion's verdict at cycle `t`). `k` is the order in which the assertions are checked (contexts in order, `check` templates in configuration order); `<text>` is a shortened, readable form of the assertion. `<DIRECTORY>/index.json` maps each file to its assertion: `{"version": "1", "assertions": [{"file", "context", "spot", "sva"}, ...]}` with the exact Spot-LTL and SVA text. Find files through the index, not by their names. An existing `<DIRECTORY>` is removed first.

---

### Fault Analysis
* **`--fd <DIRECTORY>`**
    Path to the directory containing faulty traces (for fault coverage).

* **`--find-min-subset`**
    Find the minimum number of assertions covering all faults (must be used with `--fd`).

---

### Miscellaneous
* **`--max-threads <uint>`**
    Max number of threads HARM is allowed to spawn.

* **`--name <String>`**
    Name of this execution (used when dumping statistics).

* **`--version`**
    Print HARM's version and exit: `HARM <git describe>`, e.g. `HARM v4`, or `HARM v4-15-gf0b2a8b` for a build of `dev` 15 commits after `v4`, with ` (dirty)` if the sources had uncommitted changes.


# Docker

Download the docker image:
```
docker pull samger/harm:latest
```

Run it:
```
docker run -it samger/harm:latest
```

Build it yourself from a branch or tag (`v4` by default): `docker/build.sh [ref]`. The image contains Z3, harm-coi, Verilator and Icarus, and runs the fast tests while building.

# Citations
If you need to reference HARM in an academic publication, refer to the following paper:
```
S. Germiniani and G. Pravadelli, "HARM: A Hint-Based Assertion Miner," in IEEE Transactions on Computer-Aided Design of Integrated Circuits and Systems, vol. 41, no. 11, pp. 4277-4288, Nov. 2022, doi: 10.1109/TCAD.2022.3197525.
```

