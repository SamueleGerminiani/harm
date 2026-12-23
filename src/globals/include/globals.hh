
#pragma once
#include <atomic>
#include <chrono>
#include <stddef.h>
#include <string>
#include <vector>

enum class Language;

namespace l3Constants {
/// The maximum number of threads to use for the third layer of parallelization
extern size_t MAX_THREADS;
} // namespace l3Constants
namespace l2Constants {
/// The maximum number of threads to use for the second layer of parallelization
extern size_t MAX_THREADS;
} // namespace l2Constants

namespace l1Constants {
/// The maximum number of threads to use for the first layer of parallelization
extern size_t MAX_THREADS;
} // namespace l1Constants

// command line config
namespace clc {
///--vcd --csv --vcd-dir --csv-dir
extern std::vector<std::string> traceFiles;
///--fd
extern std::vector<std::string> faultyTraceFiles;
///--include-ass
extern std::string includeAss;
///--conf
extern std::string configFile;
///--check-dump-eval
extern std::string checkDumpEvalDirectory;
///--check-only (H50): check the check assertions on every trace file, no mining
extern bool checkOnly;
///--check-file (H50): assertions to check, one per line
extern std::string checkFile;
///--check-json (H50): the check results as JSON
extern std::string checkJson;
///--fd with --check-only (H50): the faults, each a trace file or a directory of trace files (name, files)
extern std::vector<std::pair<std::string, std::vector<std::string>>> checkFaults;
///csv or vcd
extern std::string parserType;
///--clk
extern std::string clk;
///--reset
extern std::string reset;
///FIXME
extern std::string evaluatorType;
///--sva, --psl, --spotltl
extern Language outputLang;
///--sva-assert
extern bool svaAssert;
///print SystemVerilog as HARM did before D-002 (true, ::, nexttime, eventually); set only while
///edit rules are matched, so that existing edit rules keep working
extern bool legacySvaPrinting;
///--generate-config
extern bool genConfig;
///--dump-trace-as-csv
extern std::string dumpTraceAsCSV;
///--max-threads
extern size_t maxThreads;
///--dump-to
extern bool dumpAssToFile;
///--dump-to
extern std::string dumpPath;
///--dump-to
extern bool dumpAssSplitContexts;
///--keep-vac-ass
extern bool keepVacAss;
///--skip-invalid-props
extern bool skipInvalidProps;
///--reduce: "syntactic", "equiv" or "implies"
extern std::string reduce;
///--keep: "stronger", "weaker" or "ranked" (with --reduce implies)
extern std::string keep;
///--dump-implications
extern std::string dumpImplications;
///--trace-end: "harm" (pending instances hold) or "sva" (pending strong obligations fail, D-016)
extern std::string traceEnd;
///--dump-assertion-info
extern std::string dumpAssertionInfo;
///--dump-prop-table (H15)
extern std::string dumpPropTable;
///HARM_VERSION (git describe), for the files HARM writes
extern std::string harmVersion;
///--atom-premises, --atom-premises-max (H3b, D-025)
extern bool atomPremises;
extern size_t atomPremisesMax;
///--implies-max-pairs (H29): --reduce implies is skipped for a context with more pairs; 0 (the default since H33): no cap
extern size_t impliesMaxPairs;
///--deadline, --mine-deadline (H39): seconds from HARM's start; < 0: none. The implication step
///stops checking pairs at the deadline; mining starts no template or permutation after its own
extern double deadline;
extern double mineDeadline;
///--implies-workers (H39): processes checking the implication step's pairs; 0 (default): --max-threads, from
///IMPLIES_PAIRS_PER_WORKER pairs per process
extern size_t impliesWorkers;
///--dump-coi-report (H9, D-022)
extern std::string dumpCoiReport;
///--dump-vac-ass
extern std::string dumpVacAss;
///--max-ass
extern size_t maxAss;
///--min-frank
extern double minFrank;
///--find-min-subset
extern bool findMinSubset;
///--interactive
extern bool intMode;
///--split-logic
extern bool splitLogic;
///--force-int
extern bool forceInt;
///--force-int
extern bool printLogicAsInt;
///--dont-print-ass
extern bool dontPrintAss;
///--vcd-r
extern size_t vcdRecursive;
///--vcd-unroll
extern size_t vcdUnroll;
///--vcd-ss
extern std::string selectedScope;
///--silent
extern bool silent;
///--wilent
extern bool wsilent;
///--isilent
extern bool isilent;
///--psilent
extern bool psilent;
///--dump-stat
extern bool dumpStat;
///--dump-normalize
extern bool dontNormalize;
///--sample-by-con
extern bool sampleByCon;
///--ddd
extern bool dumpDebugData;
extern std::string debugDataPath;
} // namespace clc

// harm stat
namespace hs {

/// The name of the current "execution", --name
extern std::string name;
extern size_t timeToMine_ms;
/// Number of mined assertions
extern size_t nAssertions;
/// Number of faults covered by the mined assertions
extern size_t nOfCovFaults;
/// Minimum of faults covering the mined assertions
extern size_t nFaultCovSubset;
///Total length of the input trace
extern size_t traceLength;
///Number of input fault
extern size_t nFaults;
/// --check-dump-eval: one index.json record per dumped assertion, in check order (D-030)
extern std::vector<std::string> checkDumpEvalIndex;
/// H39: HARM's start, and mining's progress against --mine-deadline
extern std::chrono::steady_clock::time_point start;
extern std::atomic<size_t> permutationsDone;
extern std::atomic<size_t> permutationsTotal;
extern std::atomic<size_t> templatesNotStarted;
extern std::atomic<bool> mineCut;
/// H39: seconds since HARM's start
double elapsed();
/// H39: true once mining's deadline has passed (and records the cut)
bool mineDeadlinePassed();
/// H39: the implication step's deadline as a time point; max() without --deadline
std::chrono::steady_clock::time_point reduceDeadline();

} // namespace hs
