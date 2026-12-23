#include "message.hh"
#include <cstddef>
#include <iostream>
#include <memory>
#include <stdlib.h>
#include <string>
#include <vector>

#include "commandLineParser.hh"
#include "harmVersion.hh"

// HARM
cxxopts::ParseResult parseHARM(int argc, char *argv[]) {
  try {
    cxxopts::Options options(argv[0], "");
    options.positional_help("[optional args]").show_positional_help();

    std::string file = "";

    // clang-format off
options.add_options()
("csv", ".csv trace", cxxopts::value<std::string>(), "<FILE>")
("vcd", ".vcd trace", cxxopts::value<std::string>(), "<FILE>")
("generate-config", "generate template xml configuration from input trace(s)")
("dump-trace-as-csv", "dump the input trace(s) as a csv file", cxxopts::value<std::string>(), "<FILE>")
( "force-int", "force all logic (4-value) types to be treated as integers (x and z will be treated as 0)")
( "print-logic-as-int", "logic constants will be printed in integer format instead of binary (x and z bits will  be treated as 0) ")
( "vcd-dir", "path to a directory containing .vcd traces", cxxopts::value<std::string>(), "<DIRECTORY>")
( "vcd-ss", "select a scope of signals in the .vcd trace (disables vcd-r, use " "\"--vcd-r=1\" to enable it again)", cxxopts::value<std::string>(), "<String>")
( "vcd-r", "recursively add signals for sub-scopes, default recursion depth is <max depth>", cxxopts::value<std::string>()->implicit_value( std::to_string((size_t)-1)), "<uint>")
( "vcd-unroll", "create a context for each scope when generating the config file " "(mutually esclusive with vcd-r, default recursion depth is <max depth>)", cxxopts::value<std::string>()->implicit_value( std::to_string((size_t)-1)), "<uint>")
( "split-logic", "split bitvectors into boolean variabes (must be used with --generate-config) ")
("csv-dir", "path to a directory containing .csv traces", cxxopts::value<std::string>(), "<DIRECTORY>") 
("conf", ".xml configuration file", cxxopts::value<std::string>(), "<FILE>")
( "clk", "clk signal", cxxopts::value<std::string>(), "<String>")
( "reset", "propositional expression that signals an active reset when it evaluates to true on the input traces", cxxopts::value<std::string>(), "<String>")
( "sva", " output assertions in SystemVerilog Assertion format")
( "psl", " output assertions in PSL format")
( "spotltl", " output assertions in spotLTL format")
( "sva-assert", "output simulable sva assertions in the format 'assert property( (posedge <input_clk>) <assertion> )'. Must be used together with --sva")
( "fd", "path to the directory containing faulty traces", cxxopts::value<std::string>(), "<DIRECTORY>")
("max-threads", "max number of threads that harm is allowed to spawn", cxxopts::value<size_t>(), "<uint>")
( "test-level", "test one level of the 3lp (1,2 or 3)", cxxopts::value<size_t>(), "<uint>")
( "dont-normalize", "rank assertions using the absolute value (not " "normalized) of metrics ")
( "find-min-subset", "find the minimum number of assertions covering " "all faults")
( "dump-to", "dump assertions to file. If the the path points to a directory, each context will be dumped to a sperated file", cxxopts::value<std::string>(), "<DIRECTORY> or <FILE>")
( "dump-stat", "dump statistics to file")
( "max-ass", "maximum number of assertions to keep after the ranking", cxxopts::value<size_t>(), "<uint>")
( "min-frank", "minimum final ranking score (all assertions below this level are discarded)", cxxopts::value<double>(), "<float> (between 0 and 1)")
("dump-vac-ass", "dump vacuous assertions to file", cxxopts::value<std::string>(), "<FILE>")
( "keep-vac-ass", "do not discard vacuous assertions")
( "reduce", "redundancy reduction: syntactic (default: identical text and contingency table), equiv (also equivalent propositions, proved with Z3), implies (also assertions implied by another one, proved with Spot; safety assertions only)", cxxopts::value<std::string>(), "<syntactic|equiv|implies>")
( "keep", "with --reduce implies, which side of an implication is kept: stronger (default), weaker, or ranked (the better ranked)", cxxopts::value<std::string>(), "<stronger|weaker|ranked>")
( "trace-end", "how an assertion still pending at the end of a trace is judged: harm (default: it holds) or sva (IEEE 1800 end-of-simulation semantics: it fails if the pending obligation is strong, e.g. s_eventually or not nexttime)", cxxopts::value<std::string>(), "<harm|sva>")
( "dump-implications", "with --reduce implies, dump every dropped assertion with the kept assertions that imply it (or that it implies, with --keep weaker) as JSON", cxxopts::value<std::string>(), "<FILE>")
( "dump-assertion-info", "dump, for every kept assertion, its metric values and its propositions (offset, variables, origin) as JSON", cxxopts::value<std::string>(), "<FILE>")
( "atom-premises", "with --reduce implies, also use implications between atoms proved with Z3 (e.g. cnt > 9 implies cnt > 8, H3b)")
( "atom-premises-max", "with --atom-premises, the maximum number of Z3 queries between atoms (default 2000)", cxxopts::value<size_t>(), "<N>")
( "deadline", "seconds from HARM's start: the implication step (--reduce implies) checks pairs until then, a pair not checked counts as unrelated; mining's deadline defaults to 0.75 of it (H39)", cxxopts::value<double>(), "<S>")
( "implies-workers", "with --reduce implies, the processes that check its pairs (default: --max-threads, for large steps only); the result does not depend on it (H39)", cxxopts::value<size_t>(), "<N>")
( "mine-deadline", "seconds from HARM's start: mining starts no template or permutation after it, and what was mined is qualified and written (H39)", cxxopts::value<double>(), "<S>")
( "implies-max-pairs", "with --reduce implies, skip the implication step for a context with more pairs to check than this (default 0: no cap); the equivalence step still runs", cxxopts::value<size_t>(), "<N>")
( "dump-prop-table", "dump, for every context, its propositions and their value at every cycle of the trace as JSON (prop-table v1)", cxxopts::value<std::string>(), "<FILE>")
( "dump-coi-report", "dump, for each consequent proposition of a context with <coi>, the antecedent propositions outside its cone (with origin) as JSON", cxxopts::value<std::string>(), "<FILE>")
( "skip-invalid-props", "skip (with a warning) <prop> and <numeric> expressions that cannot be parsed, instead of stopping")
( "include-ass", "create a new context 'external' with the assertions contained in " "the provided FILE (one assertion per line), if a context named " "'external' is present in the config file, then the assertions " "will be added to that context", cxxopts::value<std::string>(), "<FILE>")
( "sample-by-con", "if the number of mined assertions exceeds the value provided by " "max-ass, assertions are selected favouring consequent diversity")
( "ddd", "Enables dumping of debug data", cxxopts::value<std::string>(), "<DIRECTORY>")
( "interactive", "enable interactive assertion ranking")
( "dont-print-ass", "do not print the mined assertions")
( "check-dump-eval", "for each 'check' assertion, dump the evaluation on the input traces of antecedent, consequent, shift (each assertion is dumped to a different file)", cxxopts::value<std::string>(), "<DIRECTORY>")
( "check-only", "check the assertions of the check templates (and of --check-file) on every trace file, without mining; with --fd, each fault is a trace file or a directory of trace files")
( "check-file", "with --check-only, a file of assertions to check, one per line", cxxopts::value<std::string>(), "<FILE>")
( "check-json", "with --check-only, write the verdicts per assertion and trace file as JSON", cxxopts::value<std::string>(), "<FILE>")
( "silent", "disable all outputs")
("wsilent", "disable all warnings")
( "isilent", "disable all infos")
("psilent", "disable all progress bars")
( "name", "name of this execution (used when dumping statistics)", cxxopts::value<std::string>(), "<String>")
("version", "print HARM's version (git describe: tag, commits since, commit) and exit")
("help", "Show options");
    // clang-format on

    auto result = options.parse(argc, argv);

    if (result.count("help")) {
      std::cout << options.help({"", "Group"}) << std::endl;
      exit(0);
    }
    if (result.count("version")) {
      std::cout << "HARM " << HARM_VERSION << std::endl;
      exit(0);
    }

    //usage
    if (((result.count("vcd") == 1 || result.count("vcd-dir") == 1) &&
         result.count("clk") == 0) ||
        (result.count("vcd") == 0 && result.count("vcd-dir") == 0 &&
         result.count("csv") == 0 && result.count("csv-dir") == 0) ||
        (result.count("conf") == 0 &&
         result.count("dump-trace-as-csv") == 0 &&
         !(result.count("check-only") && result.count("check-file")))) {

      std::cout << "Usage:\n";
      std::cout << "vcd input --> harm [--vcd <vcdFile> | --vcd-dir "
                   "<dirPath>] --clk "
                   "<clkSignal> --conf <xmlConfigFile> "
                   "[<OptionalArguments...>]\n";
      std::cout << "csv input --> harm [--csv <csvFile> | --csv-dir "
                   "<dirPath>] "
                   "--conf <xmlConfigFile> [<OptionalArguments...>]"
                << "\n";
      exit(0);
    }
    //errors
    messageErrorIf(result.count("vcd-unroll") &&
                       (result.count("vcd-r")),
                   "Can not use 'vcd-unroll' with 'vcd-r'");
    messageErrorIf(
        result.count("vcd-unroll") &&
            !result.count("generate-config"),
        "Can not use 'vcd-unroll' without 'generate-config'");

    messageErrorIf(!result.count("dump-trace-as-csv") &&
                       !result.count("conf") &&
                       !(result.count("check-only") && result.count("check-file")),
                   "Config file path must be provided unless "
                   "--dump-trace-as-csv or --check-only with --check-file is used");
    messageErrorIf(
        ((result.count("vcd") || result.count("vcd-dir")) &&
         (result.count("csv") || result.count("csv-dir"))),
        "Mixing vcd with csv traces");

    messageErrorIf((result.count("check-file") || result.count("check-json")) && !result.count("check-only"),
                   "--check-file and --check-json need --check-only");
    messageErrorIf(
        result.count("split-logic") &&
            !result.count("generate-config"),
        "--split-logic must be used with --generate-config");

    return result;

  } catch (const cxxopts::OptionException &e) {
    std::cout << "error parsing options: " << e.what() << std::endl;
    exit(1);
  }
}

// dea
// clang-format off
cxxopts::ParseResult parseDEA(int argc, char *argv[]) {
    try {
        cxxopts::Options options(argv[0], "");
        options.positional_help("[optional args]").show_positional_help();

        std::string file = "";

        options.add_options()
            ("vcd", "vcd trace file type")
            ( "vcd-ss", "select a scope of signals in the .vcd trace (disables vcd-r, use " "\"--vcd-r=1\" to enable it again)", cxxopts::value<std::string>(), "<String>")
            ( "vcd-r", "recursively add signals for sub-scopes, default recursion depth is <max depth>", cxxopts::value<std::string>()->implicit_value( std::to_string((size_t)-1)), "<uint>")
            ( "vcd-unroll", "create a context for each scope when generating the config file " "(mutually esclusive with vcd-r, default recursion depth is <max depth>)", cxxopts::value<std::string>()->implicit_value( std::to_string((size_t)-1)), "<uint>")
            ("csv", "csv trace file type")
            ("ass-file", "", cxxopts::value<std::string>(), "path to assertion file (one per each line)")
            ("metric-name", "", cxxopts::value<std::string>(), "name of the metric (default is 'Metric')")
            ("metric-search-interval", "", cxxopts::value<std::vector<std::string>>(),
             "narrow the search of the nsga2 algo phase 2 clustering to a specified interval 'lower,upper' (default is '0.0,1.0')")
            ("max-clusters", "max number of clusters (must be used with kmeans)", cxxopts::value<std::string>(), "divide the score into N clusters")
            ("cs", "<INT>", cxxopts::value<std::string>(), "chunk-size number of assertions processed at a time (to avoid memory explosion)")
            ("nsga2-mi", "<FLOAT>", cxxopts::value<std::string>(), "minimum surface dominance increment to continue the nsga2 algo with another iteration, default is 1% (1)")
            ("nsga2-nt", "<INT>", cxxopts::value<std::string>(), "number of restarts in the nsga2 algorithm (default 3)")
            ("tech", "", cxxopts::value<std::string>(), "name axc technique used to perform the estimation (used to label the output files)")
            ("cls-type", "", cxxopts::value<std::string>(), "technique used to perform the clustering (nsga2, kmeans)")
            ("clk", "clk signal", cxxopts::value<std::string>(), "<String>")
            ("at-list", "path to a file containing a list of approximation token ids", cxxopts::value<std::string>(), "<FILE>")
            ("fd", "path to the directory containing the faulty traces (this is the second input of the script)", cxxopts::value<std::string>(), "<DIRECTORY>")
            ("bash", "path to the bash script capable of simulating the design (will be called using the 'bash' command)", cxxopts::value<std::string>(), "<FILE>")
            ("debug-script", "debug the input script (enables the script output)")
            ("max-threads", "max number of threads that harm is allowed to spawn", cxxopts::value<size_t>(), "<uint>")
            ("dump-to", "directory path to dump dea output (dea will not create the directory)", cxxopts::value<std::string>(), "<DIRECTORY>")
            ("recover-diff", "reuse the evaluation result of the previous run")
            ("gen-rand", "add the random clusters to the front of non-dominated solutions")
            ("push", "push the front: executes phase 2 of the nsga2 clustering")
            ("log", "plot damage in log scale")
            ("dont-plot", "silence gnuplot")
            ("dump-dmg-vs-metric", "dump a file containing the damage and corresponding metric error for each point of the pareto front")
            ("max-push-time", "max time to push the pareto frontier of phase II of the nsga2 clustering (in seconds)", cxxopts::value<std::size_t>(), "<unint>")
            ("min-push-time", "min time to push the pareto frontier of phase II of the nsga2 clustering (in seconds)", cxxopts::value<std::size_t>(), "<unint>")
            ("min-time", "min time to push the pareto frontier of phase I of the nsga2 clustering (in seconds)", cxxopts::value<std::size_t>(), "<unint>")
            ("only-sim", "run only phase 2 of the nsga2 clustering")
            ("plot-dominance", "plot the pareto dominance over time when running nsga2")
            ("metric-direction", "if 0, metric direction is from 0 (best) to 1 (worst), else metric direction is from 1 (best) to 0 (worst), default is 0", cxxopts::value<std::size_t>(), "<unint>")
            ("silent", "disable all outputs")
            ("wsilent", "disable all warning")
            ("isilent", "disable all info")
            ("psilent", "disable all progress bars")
            ("help", "Show options");
    // clang-format on

    auto result = options.parse(argc, argv);

    if (result.count("help")) {
      std::cout << options.help({"", "Group"}) << std::endl;
      exit(0);
    }
    if (!result.count("ass-file") ||
        (result.count("vcd") && !result.count("clk")) ||
        (!result.count("vcd") && !result.count("csv")) ||
        (!result.count("ass-file")) || (!result.count("at-list")) ||
        (!result.count("fd")) || (!result.count("bash")) ||
        (!result.count("dump-to"))

    ) {

      std::cout << "Usage:\n evaluator"
                   " [--vcd --clk <string> | --csv]\n"
                   " --ass-file <ASSERTIONS FILE>\n"
                   " --at-list <AT FILE>\n"
                   " --bash <BASH SCRIPT>\n"
                   " --fd <FAULTY TRACES DIRECTORY>\n"
                   " --dump-to <DEA OUTPUT DIRECTORY>"
                << "\n";
      exit(0);
    }

    return result;

  } catch (const cxxopts::OptionException &e) {
    std::cout << "error parsing options: " << e.what() << std::endl;
    exit(1);
  }
}
