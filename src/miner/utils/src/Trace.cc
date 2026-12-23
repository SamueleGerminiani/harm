#include <algorithm>
#include <fstream>

#include "Trace.hh"
#include "expUtils/ExpType.hh"
#include "formula/atom/Variable.hh"
#include "globals.hh"
#include "message.hh"
#include "minerUtils.hh"

namespace harm {

using namespace expression;

Trace::Trace(std::vector<VarDeclaration> &variables, size_t length)
    : _length(length), _variables(variables) {

  for (VarDeclaration &dt : _variables) {
    _varName2size[dt.getName()] = dt.getSize();
    _varName2Type[dt.getName()] = dt.getType();
    if (dt.hasRange()) {
      _varName2range[dt.getName()] = {dt.getLeft(), dt.getRight()};
    }
  }

  //allocate the three lanes of a logic sub-trace
  _logicTrace = new ULogic *[3]{nullptr, nullptr, nullptr};

  allocateTrace(variables);
  allocatePointers(variables);
}

Trace::~Trace() {

  //delete sub-trace only if allocated

  if (_floatTrace != nullptr) {
    delete[] _floatTrace;
  }
  if (_booleanTrace != nullptr) {
    delete[] _booleanTrace;
  }
  if (_intTrace != nullptr) {
    delete[] _intTrace;
  }
  if (_logicTrace != nullptr) {
    delete[] _logicTrace[0];
    delete[] _logicTrace[1];
    delete[] _logicTrace[2];
    delete _logicTrace;
  }
  if (_stringTrace != nullptr) {
    delete[] _stringTrace;
  }
}

std::string Trace::printTrace(size_t start, size_t n) {

  std::stringstream ss;
  size_t maxNumberOfLeadingCharsVarname = 0;
  for (auto &[vn, t] : _varName2Type) {
    maxNumberOfLeadingCharsVarname =
        std::max(maxNumberOfLeadingCharsVarname, vn.size());
  }

  for (auto &[vn, t] : _varName2Type) {
    ss << std::string(maxNumberOfLeadingCharsVarname - vn.size(), ' ')
       << vn << ": ";
    if (t == ExpType::Bool) {
      auto v = getBooleanVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << v->evaluate(i) << " ";
      }
      ss << "\n";
    } else if (t == ExpType::Float) {
      auto v = getFloatVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << v->evaluate(i) << " ";
      }
      ss << "\n";
    } else if (t == ExpType::UInt) {
      auto v = getIntVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << (UInt)v->evaluate(i) << " ";
      }
      ss << "\n";
    } else if (t == ExpType::SInt) {
      auto v = getIntVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << (SInt)v->evaluate(i) << " ";
      }
      ss << "\n";
    } else if (isLogic(t)) {
      LogicVariablePtr v = getLogicVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << (v->evaluate(i)).toString() << " ";
      }
      ss << "\n";
    } else if (t == ExpType::String) {
      auto v = getFloatVariable(vn);
      for (size_t i = start; i < start + n && i < _length; i++) {
        ss << v->evaluate(i) << " ";
      }
      ss << "\n";
    }
  }
  return ss.str();
}

size_t Trace::getLength() const { return _length; }

void Trace::allocateTrace(std::vector<VarDeclaration> &variables) {
  size_t floatVarCounter = 0;
  size_t strVarCounter = 0;
  size_t logVarCounter = 0;
  size_t bolVarCounter = 0;
  size_t intVarCounter = 0;

  for (VarDeclaration var : variables) {
    if (var.getType() == ExpType::Float) {
      ++floatVarCounter;
    } else if (var.getType() == ExpType::Bool) {
      ++bolVarCounter;
    } else if (isInt(var.getType())) {
      // number of values in a Int
      size_t valuesInside = _val4Int / var.getSize();
      // number of N bits integers to represent all
      // the values of this variable
      size_t tmpSize = (_length + valuesInside - 1) / valuesInside;
      intVarCounter += tmpSize;
    } else if (isLogic(var.getType())) {
      size_t valuesInside = _val4Logic / var.getSize();
      size_t tmpSize = (_length + valuesInside - 1) / valuesInside;
      logVarCounter += tmpSize;
    } else if (var.getType() == ExpType::String) {
      ++strVarCounter;
    } else {
      messageError("Unknown var type");
    }
  }

  if (floatVarCounter > 0) {
    _floatTrace = new double[_length * floatVarCounter]{0};
  }
  if (strVarCounter > 0) {
    _stringTrace = new String[_length * strVarCounter]{""};
  }
  if (logVarCounter > 0) {
    _logicTrace[0] = new ULogic[logVarCounter]{0};
    _logicTrace[1] = new ULogic[logVarCounter]{0};
    _logicTrace[2] = new ULogic[logVarCounter]{0};
  }
  if (bolVarCounter > 0) {
    _booleanTrace =
        new unsigned[((_length + 31) >> 5) * bolVarCounter]{false};
  }
  if (intVarCounter > 0) {
    _intTrace = new UInt[intVarCounter]{0};
  }
}

void Trace::allocatePointers(std::vector<VarDeclaration> &variables) {
  size_t floatVarCounter = 0;
  size_t strVarCounter = 0;
  size_t logVarAccur = 0;
  size_t bolVarCounter = 0;
  size_t intVarAccur = 0;

  for (VarDeclaration var : variables) {
    ExpType type = var.getType();
    if (type == ExpType::Float) {
      _varName2varValues[var.getName()] = reinterpret_cast<uintptr_t>(
          &_floatTrace[_length * floatVarCounter]);
      ++floatVarCounter;
    } else if (type == ExpType::Bool) {
      _varName2varValues[var.getName()] = reinterpret_cast<uintptr_t>(
          &_booleanTrace[((_length + 31) >> 5) * bolVarCounter]);
      ++bolVarCounter;
    } else if (isInt(var.getType())) {
      _varName2varValues[var.getName()] =
          reinterpret_cast<uintptr_t>(&_intTrace[intVarAccur]);
      // number of values in an Int
      size_t _valuesInside = _val4Int / var.getSize();
      // number of n-bit integers to represent all
      // the values of this variable
      size_t tmpSize = (_length + _valuesInside - 1) / _valuesInside;
      intVarAccur += tmpSize;
    } else if (isLogic(var.getType())) {
      if (!_logicVarName2varValues.count(var.getName())) {
        _logicVarName2varValues[var.getName()] = new ULogic *[3];
      }
      _logicVarName2varValues[var.getName()][0] =
          &_logicTrace[0][logVarAccur];
      _logicVarName2varValues[var.getName()][1] =
          &_logicTrace[1][logVarAccur];
      _logicVarName2varValues[var.getName()][2] =
          &_logicTrace[2][logVarAccur];
      size_t _valuesInside = _val4Logic / var.getSize();
      size_t tmpSize = (_length + _valuesInside - 1) / _valuesInside;
      logVarAccur += tmpSize;
    } else if (var.getType() == ExpType::String) {
      _varName2varValues[var.getName()] = reinterpret_cast<uintptr_t>(
          &_stringTrace[_length * strVarCounter]);
      ++strVarCounter;
    } else {
      messageError("Unknown var type");
    }
  }
}

unsigned int *
Trace::getBooleanVariableValues(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::Bool),
      "Can't find boolean variable with name: " + name);
  return reinterpret_cast<unsigned int *>(
      _varName2varValues.at(name));
}

UInt *Trace::getIntVariableValues(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::UInt &&
           _varName2Type.at(name) != expression::ExpType::SInt),
      "Can't find int variable with name: " + name);

  return reinterpret_cast<UInt *>(_varName2varValues.at(name));
}

Float *Trace::getFloatVariableValues(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::Float),
      "Can't find float variable with name: " + name);

  return reinterpret_cast<Float *>(_varName2varValues.at(name));
}

ULogic **
Trace::getLogicVariableValues(const std::string &name) const {
  messageErrorIf(_logicVarName2varValues.count(name) == 0 ||
                     (!isLogic(_varName2Type.at(name))),
                 "Can't find logic variable with name: " + name);

  return _logicVarName2varValues.at(name);
}

String *
Trace::getStringVariableValues(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::String),
      "Can't find string variable with name: " + name);

  return reinterpret_cast<String *>(_varName2varValues.at(name));
}

expression::BooleanVariablePtr
Trace::getBooleanVariable(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::Bool),
      "Can't find boolean variable with name: " + name);

  return generatePtr<expression::BooleanVariable>(
      reinterpret_cast<unsigned int *>(_varName2varValues.at(name)),
      name, _length);
}

expression::IntVariablePtr
Trace::getIntVariable(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::UInt &&
           _varName2Type.at(name) != expression::ExpType::SInt),
      "Can't find int variable with name: " + name);

  size_t size = _varName2size.at(name);
  return generatePtr<expression::IntVariable>(
      reinterpret_cast<UInt *>(_varName2varValues.at(name)), name,
      _varName2Type.at(name), size, _length);
}

expression::LogicVariablePtr
Trace::getLogicVariable(const std::string &name) const {
  messageErrorIf(_logicVarName2varValues.count(name) == 0 ||
                     (!isLogic(_varName2Type.at(name))),
                 "Can't find logic variable with name: " + name);

  size_t size = _varName2size.at(name);
  return generatePtr<expression::LogicVariable>(
      _logicVarName2varValues.at(name), name, _varName2Type.at(name),
      size, _length);
}

expression::FloatVariablePtr
Trace::getFloatVariable(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::Float),
      "Can't find float variable with name: " + name);

  size_t size = _varName2size.at(name);
  return generatePtr<expression::FloatVariable>(
      reinterpret_cast<Float *>(_varName2varValues.at(name)), name,
      _varName2Type.at(name), size, _length);
}

expression::StringVariablePtr
Trace::getStringVariable(const std::string &name) const {
  messageErrorIf(
      _varName2varValues.count(name) == 0 ||
          (_varName2Type.at(name) != expression::ExpType::String),
      "Can't find string variable with name: " + name);

  size_t size = _varName2size.at(name);
  return generatePtr<expression::StringVariable>(
      reinterpret_cast<String *>(_varName2varValues.at(name)), name,
      _varName2Type.at(name), size, _length);
}

std::vector<size_t> &Trace::getCuts() { return _cuts; }
void Trace::setCuts(const std::vector<size_t> &cuts) { _cuts = cuts; }

void Trace::markUnknown(const std::string &name, size_t time) {
  auto &v = _unknown[name];
  if (v.empty() || v.back() < time) {
    v.push_back(time);
  }
}

bool Trace::hasUnknown(const std::vector<std::string> &names, size_t from, size_t to) const {
  for (const std::string &n : names) {
    auto it = _unknown.find(n);
    if (it == _unknown.end()) {
      continue;
    }
    auto t = std::lower_bound(it->second.begin(), it->second.end(), from);
    if (t != it->second.end() && *t <= to) {
      return true;
    }
  }
  return false;
}

std::vector<VarDeclaration> Trace::getDeclarations() {
  std::vector<VarDeclaration> ret;

  for (auto v : _variables) {
    ret.emplace_back(v.getName(), _varName2Type.at(v.getName()),
                     _varName2size.at(v.getName()));
  }
  return ret;
}

std::unordered_map<std::string,
                   std::pair<expression::ExpType, size_t>>
Trace::getDeclarationsAsMap() {
  std::unordered_map<std::string,
                     std::pair<expression::ExpType, size_t>>
      ret;

  for (const auto &v : _variables) {
    ret[v.getName()] = std::make_pair(_varName2Type.at(v.getName()),
                                      _varName2size.at(v.getName()));
  }
  return ret;
}

size_t Trace::getVarSize(std::string varName) {
  messageErrorIf(_varName2size.count(varName) == 0,
                 "Did not find variable '" + varName + "'");
  return _varName2size.at(varName);
}
expression::ExpType Trace::getExpType(const std::string &name) {
  return _varName2Type.at(name);
}

void dumpTraceAsCSV(const TracePtr &trace,
                    const std::string &filename,
                    const std::string &clk) {

  auto vars = trace->getDeclarations();
  std::ofstream file(filename);
  std::stringstream ss;
  //sort the variables by name, to improve readability
  std::sort(vars.begin(), vars.end(),
            [](const VarDeclaration &a, const VarDeclaration &b) {
              return a.getName() < b.getName();
            });

  for (auto &v : vars) {
    //skip the clock
    if (v.getName() == clk) {
      continue;
    }
    ss << varTypeToString(v.getType(), v.getSize()) << " "
       << v.getName() << ",";
  }
  std::string header = ss.str();
  ss.str(std::string());
  header.pop_back();
  file << header;
  file << "\n";

  for (size_t i = 0; i < trace->getLength(); i++) {
    for (auto &v : vars) {
      //skip the clock
      if (v.getName() == clk) {
        continue;
      }
      auto vn = v.getName();
      auto t = v.getType();

      if (t == ExpType::Bool) {
        auto v = trace->getBooleanVariable(vn);
        ss << v->evaluate(i) << ",";
      } else if (t == ExpType::Float) {
        auto v = trace->getFloatVariable(vn);
        ss << v->evaluate(i) << ",";
      } else if (t == ExpType::UInt) {
        auto v = trace->getIntVariable(vn);
        ss << (UInt)v->evaluate(i) << ",";
      } else if (t == ExpType::SInt) {
        auto v = trace->getIntVariable(vn);
        ss << (SInt)v->evaluate(i) << ",";
      } else if (isLogic(t)) {
        LogicVariablePtr v = trace->getLogicVariable(vn);
        ss << (v->evaluate(i)).toString() << ",";
      } else if (isString(t)) {
        StringVariablePtr v = trace->getStringVariable(vn);
        ss << v->evaluate(i) << ",";
      } else {
        messageError("Unsupported type");
      }
    } //end for vars

    std::string row = ss.str();
    ss.str(std::string());
    //remove last comma (CR1 C7a-3: only the comma; the last column lost its last character)
    row = row.substr(0, row.size() - 1);
    file << row;
    file << "\n";
  } //end for i

  file << ss.str();
  file.close();
}

std::vector<VarDeclaration> Trace::getVariables() {
  return _variables;
}

bool Trace::getDeclaredRange(const std::string &name, long &left,
                             long &right) const {
  auto it = _varName2range.find(name);
  if (it == _varName2range.end()) {
    return false;
  }
  left = it->second.first;
  right = it->second.second;
  return true;
}
} // namespace harm
