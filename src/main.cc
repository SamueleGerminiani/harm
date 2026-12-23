#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>
#include <ostream>
#include <stdlib.h>
#include <string>
#include <thread>

#include "expUtils/smtEquivalence.hh"
#include <unordered_map>
#include <vector>

#include "CSVtraceReader.hh"
#include "harmVersion.hh"
#include "ManualDefinition.hh"
#include "Miner.hh"
#include "Qualifier.hh"
#include "TLMiner.hh"
#include "Trace.hh"
#include "TraceReader.hh"
#include "VCDtraceReader.hh"
#include "VarDeclaration.hh"
#include "commandLineParser.hh"
#include "cxxopts.hpp"
#include "ddd.hh"
#include "expUtils/ExpType.hh"
#include "globals.hh"
#include "harmIcon.hh"
#include "message.hh"
#include "misc.hh"
#include <random>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace harm;
using namespace expression;

/// @brief handle all the command line arguments
static void parseCommandLineArguments(int argc, char *args[]);

/// @brief automatically generates a config file only using the input trace
static void genConfigFile(std::string &configFile,
                          const TraceReaderPtr &tr);

int main(int arg, char *argv[]) {

  //enforce deterministic rand
  srand(1);

  //print welcome message (not with --version, which prints one line, H11)
  bool versionOnly = false;
  for (int i = 1; i < arg; i++) {
    versionOnly |= std::string(argv[i]) == "--version";
  }
  if (!versionOnly) {
    std::cout << getIcon() << "\n";
  }

  //it holds the employed modules
  Miner::ModulesConfig config;

  parseCommandLineArguments(arg, argv);

  // trace reader
  if (clc::parserType == "vcd") {
    VCDTraceReaderConfig vcdConfig = {
        clc::clk,          clc::selectedScope, clc::vcdUnroll,
        clc::vcdRecursive, clc::forceInt,
    };
    config.traceReader =
        generatePtr<VCDtraceReader>(clc::traceFiles, vcdConfig);
  } else if (clc::parserType == "csv") {
    config.traceReader =
        generatePtr<CSVtraceReader>(clc::traceFiles, clc::forceInt);
  }

  if (clc::dumpTraceAsCSV != "" || clc::genConfig) {

    if (clc::dumpTraceAsCSV != "") {
      messageInfo("Dumping trace as CSV...");
      const TracePtr &trace = config.traceReader->readTrace();
      dumpTraceAsCSV(trace, clc::dumpTraceAsCSV, clc::clk);
    }

    // automatic generation of the configuration file
    if (clc::genConfig) {
      messageInfo("Generating configuration file...");
      genConfigFile(clc::configFile, config.traceReader);
      messageInfo("Configuration file generated at " +
                  clc::configFile);
    }

    return 0;
  }

  //setting the modules
  if (!(clc::checkOnly && clc::configFile == "")) { // H50: --check-only with --check-file needs no --conf
    config.contextMiner =
        generatePtr<ManualDefinition>(clc::configFile);
  }
  config.propertyMiner = generatePtr<TLMiner>();
  config.propertyQualifier = generatePtr<Qualifier>();

  Miner miner(config);
  miner.run();
  return 0;
}

void parseCommandLineArguments(int argc, char *args[]) {
  //parse the cmd using an external library
  auto result = parseHARM(argc, args);

  if (result.count("name")) {
    hs::name = result["name"].as<std::string>();
  }

  //------------------------
  //vcd cases
  //vcd-ss or vcd-ss + vcd-r == 0 : get signals only in selected scope
  //vcd-ss + vcd-r = n with n>0 : get signals in selected scope and recursive with depth n
  //vcd-ss + vcd-unroll = n with n>0 : get signals in selected scope and recursive with depth n and make a context for each scope
  if (result.count("vcd-ss")) {
    clc::selectedScope = result["vcd-ss"].as<std::string>();
    clc::vcdRecursive = 0;
  }
  if (result.count("vcd-r")) {
    clc::vcdRecursive = safeStoull(result["vcd-r"].as<std::string>());
  }

  if (result.count("vcd-unroll")) {
    clc::vcdUnroll =
        safeStoull(result["vcd-unroll"].as<std::string>());
    messageErrorIf(clc::vcdUnroll == 0,
                   "vcd-unroll must be greater than 0");
  }

  if (result.count("clk")) {
    clc::clk = result["clk"].as<std::string>();
  }

  if (result.count("vcd")) {
    clc::parserType = "vcd";
    clc::traceFiles.push_back(result["vcd"].as<std::string>());
    messageErrorIf(!std::filesystem::exists(clc::traceFiles[0]),
                   "Can not find trace file '" + clc::traceFiles[0] +
                       "'");
  } else if (result.count("csv")) {
    clc::parserType = "csv";
    clc::traceFiles.push_back(result["csv"].as<std::string>());
    messageErrorIf(!std::filesystem::exists(clc::traceFiles[0]),
                   "Can not find trace file '" + clc::traceFiles[0] +
                       "'");
  }

  if (result.count("vcd-dir")) {
    clc::parserType = "vcd";
    messageErrorIf(!std::filesystem::is_directory(
                       result["vcd-dir"].as<std::string>()),
                   "Can not find directory '" +
                       result["vcd-dir"].as<std::string>() + "'");
    for (const auto &entry : std::filesystem::directory_iterator(
             result["vcd-dir"].as<std::string>())) {
      if (entry.path().extension() == ".vcd") {
        clc::traceFiles.push_back(entry.path().u8string());
      }
    }
    messageErrorIf(clc::traceFiles.empty(),
                   "No vcd trace found in: " +
                       result["vcd-dir"].as<std::string>());
    // D-033: path order, not the directory's (unspecified) order
    std::sort(clc::traceFiles.begin(), clc::traceFiles.end());
  } else if (result.count("csv-dir")) {
    messageErrorIf(!std::filesystem::is_directory(
                       result["csv-dir"].as<std::string>()),
                   "Can not find directory '" +
                       result["csv-dir"].as<std::string>() + "'");
    for (const auto &entry : std::filesystem::directory_iterator(
             result["csv-dir"].as<std::string>())) {
      clc::parserType = "csv";
      if (entry.path().extension() == ".csv") {
        clc::traceFiles.push_back(entry.path().u8string());
      }
    }
    messageErrorIf(clc::traceFiles.empty(),
                   "No csv trace found in: " +
                       result["csv-dir"].as<std::string>());
    // D-033: path order, not the directory's (unspecified) order
    std::sort(clc::traceFiles.begin(), clc::traceFiles.end());
  }

  if (result.count("reset")) {
    clc::reset = result["reset"].as<std::string>();
  }

  if (result.count("sva")) {
    messageErrorIf(
        result.count("spotltl") || result.count("psl"),
        "sva and spotltl/psl options are mutually exclusive");
    clc::outputLang = Language::SVA;
  }

  if (result.count("sva-assert")) {
    messageErrorIf(
        result.count("spotltl") || result.count("psl"),
        "sva-assert can't be used with spotltl/psl options");
    clc::svaAssert = true;
    clc::outputLang = Language::SVA;
  }

  if (result.count("psl")) {
    messageErrorIf(
        result.count("spotltl") || result.count("sva"),
        "psl and spotltl/sva options are mutually exclusive");
    clc::outputLang = Language::PSL;
  }

  if (result.count("spotltl")) {
    messageErrorIf(
        result.count("psl") || result.count("sva"),
        "spotltl and psl/sva options are mutually exclusive");
    clc::outputLang = Language::SpotLTL;
  }

  clc::genConfig = result.count("generate-config");
  if (result.count("conf")) {
    clc::configFile = result["conf"].as<std::string>();
    messageErrorIf(
        !clc::genConfig && !std::filesystem::exists(clc::configFile),
        "Can not find config file '" + clc::configFile + "'");
  }

  if (result.count("max-ass")) {
    clc::maxAss = result["max-ass"].as<size_t>();
  }
  if (result.count("min-frank")) {
    clc::minFrank = result["min-frank"].as<double>();
    messageErrorIf(clc::minFrank > 1.f || clc::minFrank < 0.f,
                   "min-frank must be between 0 and 1");
  }

  if (result.count("sample-by-con")) {
    messageErrorIf(!result.count("max-ass"),
                   "'sample-by-con' must be used with 'max-ass'");
    clc::sampleByCon = 1;
  }

  if (result.count("ddd")) {
    clc::dumpDebugData = 1;
    std::string tmp_path = result["ddd"].as<std::string>();
    messageErrorIf(!std::filesystem::exists(tmp_path),
                   "the provided ddd path does not exists");
    messageErrorIf(
        !std::filesystem::is_directory(tmp_path),
        "the provided ddd path does not lead to a directory");

    tmp_path += "/ddd";
    if (!std::filesystem::exists(tmp_path)) {
      std::filesystem::create_directory(tmp_path);
    }
    if (!std::filesystem::exists(tmp_path + "/.run_info")) {
      //create the .run_info file
      std::ofstream ri_of(tmp_path + "/.run_info");
      ri_of << 1;
    }
    std::ifstream ri_if(tmp_path + "/.run_info");
    std::string runInfoData = "";
    messageErrorIf(!std::getline(ri_if, runInfoData),
                   "Corrupted ddd");
    ri_if.close();
    int run_id = safeStoull(runInfoData);
    messageErrorIf(run_id == 0, "Corrupted ddd");

    clc::debugDataPath = tmp_path + "/run" + std::to_string(run_id);
    messageErrorIf(std::filesystem::exists(clc::debugDataPath),
                   "Corrupted ddd");
    std::filesystem::create_directory(clc::debugDataPath);

    ddd::createDebugDB();

    //update the run_info
    std::ofstream ri_of(tmp_path + "/.run_info");
    ri_of << ++run_id;
  }

  if (result.count("dump-vac-ass")) {
    clc::dumpVacAss = result["dump-vac-ass"].as<std::string>();
  }

  if (result.count("keep-vac-ass")) {
    clc::keepVacAss = 1;
  }
  if (result.count("skip-invalid-props")) {
    clc::skipInvalidProps = true;
  }
  clc::harmVersion = HARM_VERSION;
  if (result.count("dump-prop-table")) {
    clc::dumpPropTable = result["dump-prop-table"].as<std::string>();
  }

  if (result.count("dump-assertion-info")) {
    clc::dumpAssertionInfo = result["dump-assertion-info"].as<std::string>();
  }
  if (result.count("dump-coi-report")) {
    clc::dumpCoiReport = result["dump-coi-report"].as<std::string>();
  }
  if (result.count("reduce")) {
    clc::reduce = result["reduce"].as<std::string>();
    messageErrorIf(clc::reduce != "syntactic" && clc::reduce != "equiv" &&
                       clc::reduce != "implies",
                   "--reduce must be 'syntactic', 'equiv' or 'implies', got '" +
                       clc::reduce + "'");
    messageErrorIf(clc::reduce != "syntactic" && !expression::smt::available(),
                   "--reduce " + clc::reduce +
                       " needs Z3: build HARM with -DHARM_WITH_Z3=ON");
  }
  if (result.count("keep")) {
    clc::keep = result["keep"].as<std::string>();
    messageErrorIf(clc::keep != "stronger" && clc::keep != "weaker" &&
                       clc::keep != "ranked",
                   "--keep must be 'stronger', 'weaker' or 'ranked', got '" +
                       clc::keep + "'");
    messageErrorIf(clc::reduce != "implies", "--keep needs --reduce implies");
  }
  if (result.count("trace-end")) {
    clc::traceEnd = result["trace-end"].as<std::string>();
    messageErrorIf(clc::traceEnd != "harm" && clc::traceEnd != "sva",
                   "--trace-end must be 'harm' or 'sva', got '" + clc::traceEnd +
                       "'");
  }
  if (result.count("dump-implications")) {
    clc::dumpImplications = result["dump-implications"].as<std::string>();
    messageErrorIf(clc::reduce != "implies",
                   "--dump-implications needs --reduce implies");
  }
  if (result.count("atom-premises")) {
    clc::atomPremises = true;
    messageErrorIf(clc::reduce != "implies", "--atom-premises needs --reduce implies");
  }
  if (result.count("deadline")) {
    clc::deadline = result["deadline"].as<double>();
    messageErrorIf(clc::deadline < 0, "--deadline must be at least 0");
    clc::mineDeadline = 0.75 * clc::deadline;
  }
  if (result.count("mine-deadline")) {
    clc::mineDeadline = result["mine-deadline"].as<double>();
    messageErrorIf(clc::mineDeadline < 0, "--mine-deadline must be at least 0");
  }
  if (result.count("implies-workers")) {
    clc::impliesWorkers = result["implies-workers"].as<size_t>();
    messageErrorIf(clc::reduce != "implies", "--implies-workers needs --reduce implies");
    messageErrorIf(clc::impliesWorkers == 0, "--implies-workers must be at least 1");
  }
  if (result.count("implies-max-pairs")) {
    clc::impliesMaxPairs = result["implies-max-pairs"].as<size_t>();
    messageErrorIf(clc::reduce != "implies", "--implies-max-pairs needs --reduce implies");
  }
  if (result.count("atom-premises-max")) {
    clc::atomPremisesMax = result["atom-premises-max"].as<size_t>();
    messageErrorIf(!clc::atomPremises, "--atom-premises-max needs --atom-premises");
  }

  if (result.count("dump-trace-as-csv")) {
    clc::dumpTraceAsCSV =
        result["dump-trace-as-csv"].as<std::string>();
  }

  if (result.count("max-threads")) {
    size_t nt = result["max-threads"].as<size_t>();
    messageErrorIf(nt == 0, "max-threads must be > 0 ");
    messageWarningIf(
        nt > std::thread::hardware_concurrency(),
        "This machine should run " +
            std::to_string(std::thread::hardware_concurrency()) +
            " threads at most");

    clc::maxThreads = nt;
    l3Constants::MAX_THREADS = nt;
    l2Constants::MAX_THREADS = nt;
    l1Constants::MAX_THREADS = nt;
  }
  //this is mostly a debug feature
  if (result.count("test-level")) {
    size_t l = result["test-level"].as<size_t>();
    messageErrorIf(l != 1 && l != 2 && l != 3,
                   "Uknown test level '" + std::to_string(l) + "'");
    if (l == 1) {
      l2Constants::MAX_THREADS = 1;
      l3Constants::MAX_THREADS = 1;
    } else if (l == 2) {
      l3Constants::MAX_THREADS = 1;
      l1Constants::MAX_THREADS = 1;
    } else if (l == 3) {
      l1Constants::MAX_THREADS = 1;
      l2Constants::MAX_THREADS = 1;
    }
  }
  if (result.count("check-only")) {
    clc::checkOnly = true;
    if (result.count("check-file")) {
      clc::checkFile = result["check-file"].as<std::string>();
      messageErrorIf(!std::filesystem::exists(clc::checkFile),
                     "Can not find check file '" + clc::checkFile + "'");
    }
    if (result.count("check-json")) {
      clc::checkJson = result["check-json"].as<std::string>();
    }
  }
  if (result.count("fd") && clc::checkOnly) {
    // H50: each entry of the directory is a fault: a trace file, or a directory whose trace files (recursively) are
    // the fault's traces; sorted by name
    const std::string ext = clc::parserType == "vcd" ? ".vcd" : ".csv";
    std::vector<std::filesystem::path> entries;
    for (const auto &entry : std::filesystem::directory_iterator(result["fd"].as<std::string>())) {
      entries.push_back(entry.path());
    }
    std::sort(entries.begin(), entries.end());
    for (const auto &e : entries) {
      std::vector<std::string> files;
      if (std::filesystem::is_directory(e)) {
        for (const auto &f : std::filesystem::recursive_directory_iterator(e)) {
          if (f.is_regular_file() && f.path().extension() == ext) {
            files.push_back(f.path().u8string());
          }
        }
        std::sort(files.begin(), files.end());
      } else if (e.extension() == ext) {
        files.push_back(e.u8string());
      }
      if (!files.empty()) {
        clc::checkFaults.emplace_back(e.filename().u8string(), files);
      }
    }
  } else if (result.count("fd")) {
    if (clc::parserType == "vcd") {
      for (const auto &entry : std::filesystem::directory_iterator(
               result["fd"].as<std::string>())) {
        if (entry.path().extension() == ".vcd") {
          clc::faultyTraceFiles.push_back(entry.path().u8string());
        }
      }
      //shuffle the faulty traces, to have an immediate potential outlook on the whole fault coverage;
      //sort first (the directory order is unspecified) and use a fixed seed, so that fault ids, and
      //therefore the minimum covering subset, are the same on every run
      std::sort(clc::faultyTraceFiles.begin(),
                clc::faultyTraceFiles.end());
      std::shuffle(clc::faultyTraceFiles.begin(),
                   clc::faultyTraceFiles.end(), std::mt19937{0});

    } else if (clc::parserType == "csv") {
      for (const auto &entry : std::filesystem::directory_iterator(
               result["fd"].as<std::string>())) {
        if (entry.path().extension() == ".csv") {
          clc::faultyTraceFiles.push_back(entry.path().u8string());
        }
      }
      //the directory order is unspecified: sort, so that fault ids are the same on every run
      std::sort(clc::faultyTraceFiles.begin(),
                clc::faultyTraceFiles.end());
    }

    if (result.count("find-min-subset")) {
      clc::findMinSubset = true;
    }
  }

  if (result.count("dont-normalize")) {
    clc::dontNormalize = true;
  }

  messageErrorIf(result.count("ftm") && result.count("fd"),
                 "ftm and fd options are mutually exclusive");

  if (result.count("dont-print-ass")) {
    clc::dontPrintAss = true;
  }

  if (result.count("silent")) {
    clc::silent = true;
    // disable cout
    std::cout.rdbuf(NULL);
  }
  if (result.count("isilent")) {
    clc::isilent = true;
  }
  if (result.count("wsilent")) {
    clc::wsilent = true;
  }
  if (result.count("psilent")) {
    clc::psilent = true;
  }

  if (result.count("dump-stat")) {
    clc::dumpStat = true;
  }

  if (result.count("dump-to")) {
    clc::dumpAssToFile = true;
    clc::dumpPath = result["dump-to"].as<std::string>();
    messageErrorIf(clc::dumpPath.back() == '/' &&
                       !std::filesystem::exists(clc::dumpPath),
                   "Can not find directory path '" + clc::dumpPath +
                       "'");
    clc::dumpAssSplitContexts =
        std::filesystem::is_directory(clc::dumpPath);

    if (!clc::dumpAssSplitContexts &&
        std::filesystem::exists(clc::dumpPath)) {
      std::filesystem::remove(clc::dumpPath);
      std::ofstream fs(clc::dumpPath);
      fs.close();
      //Error if the file is not created
      messageErrorIf(!std::filesystem::exists(clc::dumpPath),
                     "Could not create file '" + clc::dumpPath + "'");
    }
  }

  if (result.count("include-ass")) {
    clc::includeAss = result["include-ass"].as<std::string>();
    messageErrorIf(!std::filesystem::exists(clc::includeAss),
                   "Can not find file '" + clc::includeAss + "'");
  }
  if (result.count("interactive")) {
    clc::intMode = true;
  }
  if (result.count("split-logic")) {
    clc::splitLogic = true;
  }

  if (result.count("force-int")) {
    clc::forceInt = true;
  }

  if (result.count("print-logic-as-int")) {
    clc::printLogicAsInt = true;
  }

  if (result.count("check-dump-eval")) {
    clc::checkDumpEvalDirectory =
        result["check-dump-eval"].as<std::string>();
    if (std::filesystem::exists(clc::checkDumpEvalDirectory)) {
      messageWarning(
          "check-dump-eval directory already exists, removing it");
      messageErrorIf(std::filesystem::remove_all(
                         clc::checkDumpEvalDirectory) == 0,
                     "Can not remove directory '" +
                         clc::checkDumpEvalDirectory + "'");
    }
    messageErrorIf(!std::filesystem::create_directory(
                       clc::checkDumpEvalDirectory),
                   "Can not create directory '" +
                       clc::checkDumpEvalDirectory + "'");
  }
}
/// @brief the declared index of bit position pos (from the right) of a variable: with a declared
/// range [l:r] (D-028) it is r + pos (descending) or r - pos (ascending); otherwise pos
static long declaredIndex(const harm::TracePtr &trace, const std::string &name,
                          size_t pos) {
  long l, r;
  if (trace->getDeclaredRange(name, l, r)) {
    return l >= r ? r + (long)pos : r - (long)pos;
  }
  return (long)pos;
}

void genConfigFile(std::string &configFile,
                   const TraceReaderPtr &tr) {
  messageErrorIf(tr == nullptr,
                 "Trace reader module has not been set!");
  const TracePtr &trace = tr->readTrace();
  std::ofstream ofs(configFile, std::fstream::in | std::fstream::out |
                                    std::fstream::trunc);
  ofs << "<harm>"
      << "\n";
  if (clc::parserType == "vcd" && clc::vcdUnroll) {
    VCDtraceReaderPtr vcdtr =
        std::dynamic_pointer_cast<VCDtraceReader>(tr);
    auto sfn_to_sfn = vcdtr->getScopeFullName_to_SignalsFullName();

    //debug
    //print sfn_to_sfn
    //    for (auto &[scopeName, sfn] : sfn_to_sfn) {
    //      std::cout << scopeName << "\n";
    //      for (auto &name : sfn) {
    //        std::cout << "\t\t\t" << name << "\n";
    //      }
    //}

    auto mapDec = trace->getDeclarationsAsMap();

    for (auto &[scopeName, sfn] : sfn_to_sfn) {
      ofs << "\t<context name=\"" + scopeName + "\">"
          << "\n\n";

      for (auto &name : sfn) {
        if (name == clc::clk) {
          continue;
        }
        const auto &type = mapDec.at(name).first;
        const auto &size = mapDec.at(name).second;
        if (clc::splitLogic && isLogic(type)) {
          for (size_t i = 0; i < size; i++) {
            ofs << "\t\t<prop exp=\"";
            ofs << name + "[" + std::to_string(declaredIndex(trace, name, i)) + "]";
            ofs << "\"";
            ofs << " loc=\"c,dt\"/>"
                << "\n";
          }

        } else if (size == 1) {
          // bool var
          ofs << "\t\t<prop exp=\"";
          ofs << name;
          ofs << "\"";
          ofs << " loc=\"c,dt\"/>"
              << "\n";
        } else {
          ofs << "\t\t<numeric "
                 "clustering=\"K,10Max,0.01WCSS,><,==\" exp=\"";
          ofs << name;
          ofs << "\"";
          ofs << " loc=\"c,dt\"/>"
              << "\n";
        }
      }

      ofs << "\t\t<template dtLimits=\"3D,3W,5A,-0.1E,U\" "
             "exp=\"G({..#1&..}|-> P0)\" /> "
          << "\n\n";
      ofs << "	</context>"
          << "\n";
    }

  } else {

    ofs << "\t<context name=\"default\">"
        << "\n\n";

    for (auto &dec : trace->getDeclarations()) {
      const auto &name = dec.getName();
      if (name == clc::clk) {
        continue;
      }
      const auto &size = dec.getSize();
      const auto &type = dec.getType();

      if (clc::splitLogic && isLogic(type)) {
        for (size_t i = 0; i < size; i++) {
          ofs << "\t\t<prop exp=\"";
          ofs << name + "[" + std::to_string(declaredIndex(trace, name, i)) + "]";
          ofs << "\"";
          ofs << " loc=\"c,dt\"/>"
              << "\n";
        }

      } else if (size == 1) {
        // bool var
        ofs << "\t\t<prop exp=\"";
        ofs << name;
        ofs << "\"";
        ofs << " loc=\"c,dt\"/>"
            << "\n";
      } else {
        ofs << "\t\t<numeric clustering=\"K,10Max,0.01WCSS,><,==\" "
               "exp=\"";
        ofs << name;
        ofs << "\"";
        ofs << " loc=\"c,dt\"/>"
            << "\n";
      }
    }

    ofs << "\n\n"
        << "\n";
    ofs << "\t\t<template dtLimits=\"5D,3W,15A,-0.1E,U\" "
           "exp=\"G({..#1&..}|-> P0)\" /> "
        << "\n";
    ofs << "\n\n"
        << "\n";
    ofs << "\t\t<sort name=\"causality\" "
           "exp=\"1-afct/traceLength\"/>\n";
    ofs << "\t\t<sort name=\"frequency\" "
           "exp=\"atct/traceLength\"/>\n";
    ofs << "	</context>"
        << "\n";
  }

  ofs << "</harm>"
      << "\n";
  ofs << "\n\n"
      << "\n";
  ofs.close();
}
