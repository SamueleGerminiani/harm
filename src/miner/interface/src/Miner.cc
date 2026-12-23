#include <algorithm>
#include <future>
#include <thread>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "CSVtraceReader.hh"
#include "Context.hh"
#include "DTLimits.hh"
#include "VCDtraceReader.hh"
#include "temporalParsingUtils.hh"
#include "Location.hh"
#include "expUtils/expUtils.hh"
#include "ContextMiner.hh"
#include "Miner.hh"
#include "PropertyMiner.hh"
#include "PropertyQualifier.hh"
#include "TemplateImplication.hh"
#include "Trace.hh"
#include "TraceReader.hh"
#include "globals.hh"
#include "message.hh"
#include "misc.hh"

namespace harm {

Miner::ModulesConfig::ModulesConfig()
    : contextMiner(nullptr), propertyMiner(nullptr),
      propertyQualifier(nullptr) {
  // ntd
}

Miner::ModulesConfig::~ModulesConfig() {}

Miner::Miner(ModulesConfig &configuration) : _config(configuration) {
  // ntd
}

void Miner::run() {
  messageErrorIf(_config.traceReader == nullptr,
                 "Trace reader module has not been set");
  messageErrorIf(_config.contextMiner == nullptr && !(clc::checkOnly && clc::configFile == ""),
                 "ContextMiner module has not been set");
  messageErrorIf(_config.propertyMiner == nullptr,
                 "No propertyMiner module has been set");
  messageErrorIf(_config.propertyQualifier == nullptr,
                 "No propertyQualifier module has been set");

  messageInfo("Miner started...");

  std::vector<ContextPtr> contexts;

  //1) Read the simulation traces

  const TracePtr &trace = _config.traceReader->readTrace();

  //save the trace length
  hs::traceLength = trace->getLength();

  //2) Read the contexts from the configuration file, store them in 'contexts'
  if (!(clc::checkOnly && clc::configFile == "")) {
    _config.contextMiner->mineContexts(trace, contexts);
  }

  if (clc::checkOnly) {
    checkOnly(contexts, trace);
    return;
  }

  if (clc::dumpPropTable != "") {
    writePropTable(contexts, trace, _config.traceReader->getReadFiles());
  }

  messageInfo("Mining " + std::to_string(contexts.size()) +
              " context" + (contexts.size() > 1 ? "s" : ""));

  for (const ContextPtr &context : contexts) {
    messageWarningIf(context->_templates.empty(),
                     "No templates defined in context '" +
                         context->_name + "'");

    //remove "check" templates from the list and store them in toCheck, they will be handled later
    std::vector<TemplateImplicationPtr> toCheck;
    context->_templates.erase(
        std::remove_if(context->_templates.begin(),
                       context->_templates.end(),
                       [&toCheck](const TemplateImplicationPtr &t) {
                         if (t->getCheck()) {
                           toCheck.push_back(t);
                         }
                         return t->getCheck();
                       }),
        context->_templates.end());

    // time to mine
    dirtyTimerMilliseconds("minerTimer", 1);

    //3) Mine assertions
    _config.propertyMiner->mineProperties(context, trace);

    // store the time to mine of this context
    hs::timeToMine_ms += dirtyTimerMilliseconds("minerTimer", 0);
    messageInfoIf(hs::mineCut, "Deadline: mining cut, " + std::to_string(hs::permutationsDone) + " of " +
                                   std::to_string(hs::permutationsTotal) + " permutations done, " +
                                   std::to_string(hs::templatesNotStarted) + " templates not started (--mine-deadline)");

    //4) Qualify the mined temporal assertions (additionally print and dump)
    _config.propertyQualifier->qualify(*context, trace);

    // handle "check" templates
    for (const TemplateImplicationPtr &t : toCheck) {
      t->check(context->_name);
    }
  }

  if (clc::checkDumpEvalDirectory != "") {
    // D-030: map every dumped file back to its assertion
    std::ofstream out(clc::checkDumpEvalDirectory + "/index.json");
    out << "{\n  \"version\": \"1\",\n  \"assertions\": [\n";
    for (size_t i = 0; i < hs::checkDumpEvalIndex.size(); i++) {
      out << hs::checkDumpEvalIndex[i]
          << (i + 1 < hs::checkDumpEvalIndex.size() ? ",\n" : "\n");
    }
    out << "  ]\n}\n";
  }

  handleStatistics();
}

namespace {
/// H50: one trace file read on its own, with the command line's trace settings (as a fault trace)
TracePtr readTraceFile(const std::string &file) {
  messageErrorIf(!std::filesystem::exists(file), "Can not find '" + file + "'");
  if (clc::parserType == "vcd") {
    VCDTraceReaderConfig vcdConfig = {
        clc::clk, clc::selectedScope, clc::vcdUnroll, clc::vcdRecursive, clc::forceInt,
    };
    VCDtraceReader tr(file, vcdConfig);
    return static_cast<TraceReader &>(tr).readTrace();
  }
  CSVtraceReader tr(file, clc::forceInt);
  return static_cast<TraceReader &>(tr).readTrace();
}

/// H50: the verdict over several files: fails if one fails, else unknown, else holds, else vacuous
std::string overall(const std::vector<CheckOutcome> &os, size_t from, size_t to) {
  bool f = false, u = false, h = false;
  for (size_t i = from; i < to; i++) {
    f |= os[i].verdict == "fails";
    u |= os[i].verdict == "unknown";
    h |= os[i].verdict == "holds";
  }
  return f ? "fails" : u ? "unknown" : h ? "holds" : "vacuous";
}

std::string outcomeJson(const std::string &file, const CheckOutcome &o) {
  std::string ff = o.firstFailStart < 0 ? "null"
                                        : "{\"start\": " + std::to_string(o.firstFailStart) +
                                              ", \"end\": " + std::to_string(o.firstFailEnd) + "}";
  return "{\"file\": " + jsonString(file) + ", \"verdict\": " + jsonString(o.verdict) +
         ", \"first_fail\": " + ff + ", \"failing\": " + std::to_string(o.failing) +
         ", \"unknown\": " + std::to_string(o.unknown) + ", \"pending\": " + std::to_string(o.pending) +
         ", \"ant_hits\": " + std::to_string(o.antHits) + "}";
}
} // namespace

void Miner::checkOnly(const std::vector<ContextPtr> &contexts, const TracePtr &trace) {
  // the assertions: the check templates of every context, then --check-file's lines (context "default")
  std::vector<std::pair<std::string, TemplateImplicationPtr>> items;
  for (const ContextPtr &context : contexts) {
    for (const TemplateImplicationPtr &t : context->_templates) {
      if (t->getCheck()) {
        // a new template from the assertion's text, as for the fault check (the configuration's templates do not
        // follow changeTrace: their evaluation stays on the first trace)
        items.emplace_back(context->_name, hparser::parseTemplateImplication(t->getAssertionStr(), trace,
                                                                             DTLimits(), false));
      }
    }
  }
  if (clc::checkFile != "") {
    std::ifstream in(clc::checkFile);
    std::string line;
    while (std::getline(in, line)) {
      line.erase(0, line.find_first_not_of(" \t\r"));
      line.erase(line.find_last_not_of(" \t\r") + 1);
      if (line.empty() || line[0] == '#') {
        continue;
      }
      items.emplace_back("default", hparser::parseTemplateImplication(line, trace, DTLimits(), false));
    }
  }
  messageWarningIf(items.empty(), "--check-only: no assertions to check");

  // the files: golden (as read for the merged trace), then each fault's
  std::vector<std::string> files;
  std::vector<size_t> lengths;
  for (const auto &f : _config.traceReader->getReadFiles()) {
    files.push_back(f.first);
  }
  const size_t nGolden = files.size();
  for (const auto &fault : clc::checkFaults) {
    files.insert(files.end(), fault.second.begin(), fault.second.end());
  }
  messageInfo("Checking " + std::to_string(items.size()) + " assertions on " + std::to_string(nGolden) +
              " trace files" +
              (clc::checkFaults.empty() ? "" : " and " + std::to_string(clc::checkFaults.size()) + " faults (" +
                                                   std::to_string(files.size() - nGolden) + " files)"));

  // one file at a time (the next one read while this one is checked; the VCD scanner is not reentrant), the
  // assertions split in contiguous chunks, one per thread; each template is moved to the file's trace
  const size_t prevl1Val = l1Constants::MAX_THREADS;
  l1Constants::MAX_THREADS = 1;
  const size_t nThreads = std::max<size_t>(1, clc::maxThreads);
  std::vector<std::pair<size_t, size_t>> chunks;
  for (size_t c = 0; c < nThreads; c++) {
    size_t b = c * items.size() / nThreads, e = (c + 1) * items.size() / nThreads;
    if (b < e) {
      chunks.emplace_back(b, e);
    }
  }
  std::vector<std::vector<CheckOutcome>> out(items.size(), std::vector<CheckOutcome>(files.size()));
  const auto prevI = clc::isilent, prevW = clc::wsilent;
  clc::isilent = 1;
  clc::wsilent = 1;
  auto readAsync = [&files](size_t j) {
    return std::async(std::launch::async, [&files, j]() { return readTraceFile(files[j]); });
  };
  std::future<TracePtr> next;
  if (!files.empty()) {
    next = readAsync(0);
  }
  for (size_t j = 0; j < files.size(); j++) {
    TracePtr ft = next.get();
    if (j + 1 < files.size()) {
      next = readAsync(j + 1);
    }
    lengths.push_back(ft->getLength());
    auto work = [&](size_t c) {
      for (size_t i = chunks[c].first; i < chunks[c].second; i++) {
        items[i].second->changeTrace(ft);
        out[i][j] = items[i].second->checkOnTrace();
      }
    };
    if (chunks.size() == 1) {
      work(0);
    } else {
      std::vector<std::thread> workers;
      for (size_t c = 0; c < chunks.size(); c++) {
        workers.emplace_back(work, c);
      }
      for (auto &w : workers) {
        w.join();
      }
    }
  }
  clc::isilent = prevI;
  clc::wsilent = prevW;
  l1Constants::MAX_THREADS = prevl1Val;

  // the faults' file ranges in 'files'
  std::vector<std::pair<size_t, size_t>> faultRange;
  size_t at = nGolden;
  for (const auto &fault : clc::checkFaults) {
    faultRange.emplace_back(at, at + fault.second.size());
    at += fault.second.size();
  }

  if (clc::checkJson != "") {
    std::ofstream js(clc::checkJson);
    messageErrorIf(!js.is_open(), "Could not open file '" + clc::checkJson + "' for writing");
    js << "{\n  \"format\": \"harm-check\", \"version\": \"1\", \"harm\": " << jsonString(clc::harmVersion)
       << ",\n  \"golden\": [";
    for (size_t j = 0; j < nGolden; j++) {
      js << (j ? ", " : "") << "{\"file\": " << jsonString(files[j]) << ", \"length\": " << lengths[j] << "}";
    }
    js << "],\n  \"faults\": [";
    for (size_t k = 0; k < clc::checkFaults.size(); k++) {
      js << (k ? ",\n    " : "\n    ") << "{\"name\": " << jsonString(clc::checkFaults[k].first)
         << ", \"files\": [";
      for (size_t j = faultRange[k].first; j < faultRange[k].second; j++) {
        js << (j > faultRange[k].first ? ", " : "") << "{\"file\": " << jsonString(files[j])
           << ", \"length\": " << lengths[j] << "}";
      }
      js << "]}";
    }
    js << (clc::checkFaults.empty() ? "" : "\n  ") << "],\n  \"assertions\": [";
    for (size_t i = 0; i < items.size(); i++) {
      const std::string g = overall(out[i], 0, nGolden);
      js << (i ? "," : "") << "\n    {\"index\": " << i << ", \"context\": " << jsonString(items[i].first)
         << ", \"text\": " << jsonString(items[i].second->getAssertionStr()) << ",\n     \"golden\": {\"verdict\": "
         << jsonString(g) << ", \"files\": [";
      for (size_t j = 0; j < nGolden; j++) {
        js << (j ? ", " : "") << "\n       " << outcomeJson(files[j], out[i][j]);
      }
      js << "]}";
      if (!clc::checkFaults.empty()) {
        std::vector<std::string> kills;
        js << ",\n     \"faults\": [";
        for (size_t k = 0; k < clc::checkFaults.size(); k++) {
          const std::string v = overall(out[i], faultRange[k].first, faultRange[k].second);
          if (v == "fails" && g != "fails") {
            kills.push_back(clc::checkFaults[k].first);
          }
          js << (k ? ", " : "") << "\n       {\"name\": " << jsonString(clc::checkFaults[k].first)
             << ", \"verdict\": " << jsonString(v) << ", \"files\": [";
          for (size_t j = faultRange[k].first; j < faultRange[k].second; j++) {
            js << (j > faultRange[k].first ? ", " : "") << outcomeJson(files[j], out[i][j]);
          }
          js << "]}";
        }
        js << "],\n     \"kills\": [";
        for (size_t k = 0; k < kills.size(); k++) {
          js << (k ? ", " : "") << jsonString(kills[k]);
        }
        js << "]";
      }
      js << "}";
    }
    js << "\n  ]\n}\n";
  } else {
    for (size_t i = 0; i < items.size(); i++) {
      std::cout << overall(out[i], 0, nGolden) << "\t" << items[i].second->getAssertionStr() << "\n";
    }
  }
}

namespace {
/// a domain id as written in loc: a, c, ac, dt, or the restricted domain's number
std::string domainName(int id) {
  switch (id) {
  case (int)Location::Ant:
    return "a";
  case (int)Location::Con:
    return "c";
  case (int)Location::AntCon:
    return "ac";
  case (int)Location::DecTree:
    return "dt";
  default:
    return std::to_string(id);
  }
}

std::string domainList(std::vector<int> ids) {
  std::sort(ids.begin(), ids.end()); // a, c, ac, dt, then the numbered domains
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  std::string r = "[";
  for (size_t i = 0; i < ids.size(); i++) {
    r += (i ? ", " : "") + jsonString(domainName(ids[i]));
  }
  return r + "]";
}
} // namespace

void Miner::writePropTable(const std::vector<ContextPtr> &contexts,
                           const TracePtr &trace,
                           const std::vector<std::pair<std::string, size_t>> &files) {
  // H15, D-031: prop-table v1
  std::ofstream out(clc::dumpPropTable);
  messageErrorIf(!out.is_open(), "Could not open file '" +
                                     clc::dumpPropTable +
                                     "' for writing");
  const size_t length = trace->getLength();
  const std::vector<size_t> &cuts = trace->getCuts();

  out << "{\n  \"format\": \"prop-table\", \"version\": \"1\", \"harm\": "
      << jsonString(clc::harmVersion) << ",\n";
  if (clc::parserType == "vcd") {
    out << "  \"sampling\": {\"input\": \"vcd\", \"clock\": "
        << jsonString(clc::clk)
        << ", \"edge\": \"posedge\", \"values\": \"preponed\"},\n";
  } else {
    out << "  \"sampling\": {\"input\": \"csv\"},\n";
  }
  out << "  \"length\": " << length << ",\n";

  // one sub-trace per file read, in merge order
  out << "  \"traces\": [";
  size_t first = 0;
  for (size_t i = 0; i < files.size(); i++) {
    out << (i ? ", " : "") << "{\"file\": " << jsonString(files[i].first)
        << ", \"first\": " << first
        << ", \"last\": " << first + files[i].second - 1 << "}";
    first += files[i].second;
  }
  out << "],\n";
  // the trace's cuts: the end of each sub-trace and, with --reset, of each reset interval
  out << "  \"segments\": [";
  first = 0;
  for (size_t i = 0; i < cuts.size(); i++) {
    out << (i ? ", " : "") << "[" << first << ", " << cuts[i] << "]";
    first = cuts[i] + 1;
  }
  out << "],\n  \"contexts\": [";

  for (size_t ci = 0; ci < contexts.size(); ci++) {
    const Context &ctx = *contexts[ci];
    // one entry per text, in configuration order, with the union of the domains
    std::vector<std::string> texts;
    std::unordered_map<std::string, std::pair<size_t, std::vector<int>>> byText;
    for (size_t i = 0; i < ctx._loadedProps.size(); i++) {
      std::string text = prop2String(ctx._loadedProps[i].prop);
      auto it = byText.find(text);
      if (it == byText.end()) {
        texts.push_back(text);
        byText[text] = {i, ctx._loadedProps[i].domains};
      } else {
        auto &d = it->second.second;
        d.insert(d.end(), ctx._loadedProps[i].domains.begin(),
                 ctx._loadedProps[i].domains.end());
      }
    }
    out << (ci ? ",\n" : "\n") << "    {\"name\": " << jsonString(ctx._name)
        << ",\n     \"propositions\": [";
    for (size_t id = 0; id < texts.size(); id++) {
      const auto &[index, domains] = byText.at(texts[id]);
      const auto &lp = ctx._loadedProps[index];
      auto origin = ctx._origin.find(texts[id]);
      std::string values(length, '0');
      for (size_t t = 0; t < length; t++) {
        if (lp.prop->evaluate(t)) {
          values[t] = '1';
        }
      }
      out << (id ? ",\n" : "\n") << "      {\"id\": " << id
          << ", \"text\": " << jsonString(texts[id])
          << ", \"domains\": " << domainList(domains)
          << ", \"source\": "
          << (lp.numeric.empty() ? "\"prop\"" : "\"numeric\"");
      if (!lp.numeric.empty()) {
        out << ", \"numeric\": " << jsonString(lp.numeric);
      }
      out << ", \"origin\": "
          << (origin == ctx._origin.end() ? "null"
                                          : jsonString(origin->second))
          << ", \"values\": \"" << values << "\"}";
    }
    out << "],\n     \"unexpanded_numerics\": [";
    for (size_t i = 0; i < ctx._unexpandedNumerics.size(); i++) {
      out << (i ? ", " : "") << "{\"text\": "
          << jsonString(ctx._unexpandedNumerics[i].first)
          << ", \"domains\": "
          << domainList(ctx._unexpandedNumerics[i].second) << "}";
    }
    out << "]}";
  }
  out << "\n  ]\n}\n";
}

void Miner::handleStatistics() {
  std::cout << "========================================="
            << "\n";
  if (hs::name != "") {
    std::cout << "Name: " << hs::name << "\n";
  }
  std::cout << "Time to mine: " << (double)hs::timeToMine_ms / 1000.f
            << "s"
            << "\n";
  std::cout << "Number of assertions: " << hs::nAssertions << "\n";
  std::cout << "Trace length: " << hs::traceLength << "\n";
  if (!clc::faultyTraceFiles.empty()) {
    std::cout << "Number of faults: " << clc::faultyTraceFiles.size()
              << "\n";
    std::cout << "Faults covered: " << hs::nOfCovFaults << " ("
              << ((double)hs::nOfCovFaults / (double)hs::nFaults) *
                     100.f
              << "%)"
                 "\n";
    std::cout << "Covering subset: " << hs::nFaultCovSubset << "\n";
  }
  std::cout << "========================================="
            << "\n";

  if (clc::dumpStat) {
    std::string filename = "stat_out_" + hs::name + ".csv";
    bool exists = std::filesystem::exists(filename);
    //append if file exists, otherwise create new
    std::ofstream of(filename, exists ? std::ofstream::app
                                      : std::ofstream::trunc);
    if (!exists) {
      of << "Name; Trace length;Time to mine (s);N assertions;N "
            "faults; Fault "
            "coverage (%);Cov. Subset";
      of << "\n";
    }
    of << (hs::name == "" ? "?" : hs::name) << ";" << hs::traceLength
       << ";" << (double)hs::timeToMine_ms / 1000.f << ";"
       << hs::nAssertions << ";" << hs::nFaults << ";"
       << ((double)hs::nOfCovFaults / (double)hs::nFaults) * 100.f
       << ";" << hs::nFaultCovSubset << ";";

    of << "\n";
    of.close();
  }
}

} // namespace harm
