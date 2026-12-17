// Config.cc — reading and checking the run configuration.
#include "Config.hh"

#include <TEnv.h>

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace driftsim {

namespace {

// ---- small helpers around TEnv ------------------------------------------------

std::string Trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

/// Raw value of a key; text after '#' is a comment. "" if the key is missing.
std::string Str(TEnv& env, const std::string& key, const std::string& def = "") {
  std::string v = env.GetValue(key.c_str(), def.c_str());
  const auto hash = v.find('#');
  if (hash != std::string::npos) v = v.substr(0, hash);
  return Trim(v);
}

/// Number; an empty value gives `def` (often NaN = "not set").
double Num(TEnv& env, const std::string& key, double def) {
  const std::string v = Str(env, key);
  if (v.empty()) return def;
  try {
    return std::stod(v);
  } catch (const std::exception&) {
    throw std::runtime_error("Config: key " + key + " is not a number: '" + v + "'");
  }
}

bool Bool(TEnv& env, const std::string& key, bool def) {
  std::string v = Str(env, key);
  if (v.empty()) return def;
  for (auto& c : v) c = std::tolower(c);
  if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
  if (v == "false" || v == "no" || v == "off" || v == "0") return false;
  throw std::runtime_error("Config: key " + key + " is not a boolean: '" + v + "'");
}

std::vector<std::string> Words(const std::string& s) {
  std::istringstream in(s);
  std::vector<std::string> out;
  for (std::string w; in >> w;) out.push_back(w);
  return out;
}

/// Exactly N numbers, or "unset" (returns false) if the value is empty.
template <std::size_t N>
bool Vec(TEnv& env, const std::string& key, std::array<double, N>& out) {
  const auto w = Words(Str(env, key));
  if (w.empty()) return false;
  if (w.size() != N) {
    throw std::runtime_error("Config: key " + key + " needs " + std::to_string(N) +
                             " numbers, got " + std::to_string(w.size()));
  }
  for (std::size_t i = 0; i < N; ++i) out[i] = std::stod(w[i]);
  return true;
}

bool IsSet(double v) { return !std::isnan(v); }
bool IsSet(const std::array<double, 3>& v) {
  return IsSet(v[0]) && IsSet(v[1]) && IsSet(v[2]);
}

std::string Join(const fs::path& base, const std::string& name) {
  if (name.empty()) return "";
  const fs::path p(name);
  return (p.is_absolute() ? p : base / p).lexically_normal().string();
}

}  // namespace

// ---- SimConfig ------------------------------------------------------------------

std::string SimConfig::fieldPath(const std::string& name) const {
  if (name.empty()) return "";
  return Join(fs::path(inputPath(fieldDir)), name);
}

std::string SimConfig::inputPath(const std::string& name) const {
  return Join(fs::path(baseDir), name);
}

int SimConfig::electrodeIndex(const std::string& label) const {
  for (std::size_t i = 0; i < electrodes.size(); ++i) {
    if (electrodes[i].label == label) return static_cast<int>(i);
  }
  return -1;
}

// ---- loading ---------------------------------------------------------------------

SimConfig LoadConfig(const std::string& file,
                     const std::vector<std::string>& overrides) {
  if (!fs::exists(file)) throw std::runtime_error("Config file not found: " + file);

  TEnv env;
  if (env.ReadFile(file.c_str(), kEnvLocal) != 0) {
    throw std::runtime_error("Could not read config file: " + file);
  }
  for (const auto& kv : overrides) {
    const auto eq = kv.find('=');
    if (eq == std::string::npos) {
      throw std::runtime_error("--set needs Key=Value, got '" + kv + "'");
    }
    env.SetValue(Trim(kv.substr(0, eq)).c_str(), Trim(kv.substr(eq + 1)).c_str());
  }

  SimConfig c;
  c.configFile = fs::absolute(file).lexically_normal().string();
  c.overrides = overrides;
  c.baseDir = Str(env, "Project.BaseDir");
  if (c.baseDir.empty()) c.baseDir = DRIFTSIM_PROJECT_DIR;

  // Field map
  c.fieldDir = Str(env, "Field.Dir", "comsol_data");
  c.meshFile = Str(env, "Field.Mesh");
  c.dielectricsFile = Str(env, "Field.Dielectrics");
  c.potentialFile = Str(env, "Field.Potential");
  c.lengthUnit = Str(env, "Field.LengthUnit");
  c.mirrorX = Bool(env, "Field.MirrorX", false);
  c.mirrorY = Bool(env, "Field.MirrorY", false);
  c.mirrorZ = Bool(env, "Field.MirrorZ", false);
  c.periodicX = Bool(env, "Field.PeriodicX", false);
  c.periodicY = Bool(env, "Field.PeriodicY", false);
  c.tetTree = Bool(env, "Field.TetTree", true);
  c.useImportRange = Vec(env, "Field.ImportRange", c.importRange);

  // Electrodes
  for (const auto& label : Words(Str(env, "Electrode.Labels"))) {
    ElectrodeConfig e;
    e.label = label;
    e.z = Num(env, "Electrode." + label + ".Z", std::nan(""));
    e.tol = Num(env, "Electrode." + label + ".Tol", 0.005);
    e.weightingFile = Str(env, "Electrode." + label + ".WeightingPotential");
    c.electrodes.push_back(e);
  }
  c.collectingElectrode = Str(env, "Electrode.Collecting", "anode");

  // Gas
  // Gas: an empty or missing key falls back to gasdefaults (CreateGasFile.hh).
  // Str() returns "" for a key that is present but empty, so the string
  // defaults are applied explicitly. Pressure/temperature stay NaN when empty
  // (= keep the loaded table's values); see GasSpecFromConfig for creation.
  c.gasFile = Str(env, "Gas.File");
  if (c.gasFile.empty()) c.gasFile = gasdefaults::kFile;
  c.ionMobilityFile = Str(env, "Gas.IonMobility");
  c.pressure = Num(env, "Gas.Pressure", std::nan(""));
  c.temperature = Num(env, "Gas.Temperature", std::nan(""));
  c.gasComposition = Str(env, "Gas.Composition");
  if (c.gasComposition.empty()) c.gasComposition = gasdefaults::kComposition;
  c.gasFieldMin = Num(env, "Gas.FieldMin", gasdefaults::kFieldMin);
  c.gasFieldMax = Num(env, "Gas.FieldMax", gasdefaults::kFieldMax);
  c.gasFieldPoints = static_cast<std::size_t>(
      Num(env, "Gas.FieldPoints", static_cast<double>(gasdefaults::kFieldPoints)));
  c.gasFieldLog = Bool(env, "Gas.FieldLog", gasdefaults::kFieldLog);
  c.gasCollisions = static_cast<int>(Num(env, "Gas.Collisions", gasdefaults::kCollisions));
  c.gasPenningRate = Num(env, "Gas.PenningRate", gasdefaults::kPenningRate);
  c.gasPenningGas = Str(env, "Gas.PenningGas", gasdefaults::kPenningGas);

  // Sensor / transport
  c.useSensorArea = Vec(env, "Sensor.Area", c.sensorArea);
  c.engine = Str(env, "Transport.Engine", "MC");
  c.mcDistanceStep = Num(env, "Transport.MC.DistanceStep", 2.e-4);
  c.microInitialEnergy = Num(env, "Transport.Micro.InitialEnergy", 0.1);
  c.enableAttachment = Bool(env, "Transport.Attachment", true);
  c.storeDriftLines = Bool(env, "Transport.StoreDriftLines", false);
  // Threads: 0 = all cores, 1 = single-threaded, n = n threads. Checked here
  // because a negative value would wrap around to a huge unsigned number.
  const double threads = Num(env, "Transport.Threads", 1);
  if (threads < 0 || threads != std::floor(threads)) {
    throw std::runtime_error("Config: Transport.Threads must be an integer >= 0.");
  }
  c.threads = static_cast<unsigned>(threads);

  // Sources
  Vec(env, "Source.Point", c.point);
  c.nElectrons = static_cast<std::size_t>(Num(env, "Source.NElectrons", 1));
  Vec(env, "Cloud.Sigma", c.cloudSigma);
  Vec(env, "Scan.X", c.scanX);
  Vec(env, "Scan.Y", c.scanY);
  c.scanZ = Num(env, "Scan.Z", std::nan(""));
  c.scanRepeats = static_cast<std::size_t>(Num(env, "Scan.Repeats", 10));

  c.srimFile = Str(env, "Alpha.SrimFile");
  c.alphaEnergy = Num(env, "Alpha.Energy", 5.486e6);
  Vec(env, "Alpha.Position", c.alphaPos);
  Vec(env, "Alpha.Direction", c.alphaDir);
  c.alphaIsotropic = Bool(env, "Alpha.Isotropic", false);
  c.alphaClusterSize = static_cast<int>(Num(env, "Alpha.ClusterSize", 500));
  c.workFunction = Num(env, "Alpha.WorkFunction", std::nan(""));
  c.fanoFactor = Num(env, "Alpha.FanoFactor", std::nan(""));
  c.nEvents = static_cast<std::size_t>(Num(env, "Run.NEvents", 1));

  // Signals
  c.signalEnable = Bool(env, "Signal.Enable", false);
  c.signalIons = Bool(env, "Signal.Ions", false);
  c.signalTStart = Num(env, "Signal.TStart", 0.);
  c.signalTStep = Num(env, "Signal.TStep", 1.);
  c.signalNSteps = static_cast<std::size_t>(Num(env, "Signal.NSteps", 1000));

  // Output
  c.outputFile = Str(env, "Output.File", "driftsim.root");
  c.plot = Bool(env, "Output.Plot", true);
  c.seed = static_cast<std::uint64_t>(Num(env, "Random.Seed", 0));
  return c;
}

// ---- checking --------------------------------------------------------------------

std::vector<InputIssue> CheckInputs(const SimConfig& c, const std::string& mode) {
  std::vector<InputIssue> issues;
  auto need = [&](bool ok, const std::string& what, bool fatal = true) {
    if (!ok) issues.push_back({fatal, what});
  };
  auto needFile = [&](const std::string& path, const std::string& key,
                      const std::string& hint, bool fatal = true) {
    if (path.empty()) {
      need(false, key + " is empty. " + hint, fatal);
    } else {
      need(fs::exists(path), "missing file " + path + "  (" + key + "). " + hint, fatal);
    }
  };

  const bool needsTransport = mode != "field";
  const bool all = mode == "check";

  // A missing gas table can always be created: every gas setting has a
  // default in gasdefaults (CreateGasFile.hh). Report which values are not
  // set in the config, so the defaults are used knowingly.
  auto gasDefaultNotes = [&]() {
    if (std::isnan(c.pressure)) {
      std::ostringstream msg;  // stream: prints 2280, not 2280.000000
      msg << "Gas.Pressure not set: a new gas table uses the default "
          << gasdefaults::kPressure << " Torr (CreateGasFile.hh).";
      need(false, msg.str(), false);
    }
  };

  // Mode "gas" only creates the gas table: nothing else is needed.
  if (mode == "gas") {
    gasDefaultNotes();
    return issues;
  }

  // Field map: needed by every mode.
  needFile(c.fieldPath(c.meshFile), "Field.Mesh",
           "Export the mesh from COMSOL as .mphtxt into comsol_data/.");
  needFile(c.fieldPath(c.dielectricsFile), "Field.Dielectrics",
           "Write it by hand, see comsol_data/README.md.");
  needFile(c.fieldPath(c.potentialFile), "Field.Potential",
           "Export V on the mesh nodes from COMSOL into comsol_data/.");

  // Electrodes: positions are needed to classify end points.
  need(!c.electrodes.empty(), "Electrode.Labels is empty (e.g. 'anode grid1 grid2').");
  for (const auto& e : c.electrodes) {
    need(IsSet(e.z), "Electrode." + e.label + ".Z is not set (plane position in cm).",
         needsTransport);
    if (c.signalEnable || all) {
      needFile(c.fieldPath(e.weightingFile),
               "Electrode." + e.label + ".WeightingPotential",
               "Needed for signals: COMSOL run with " + e.label +
                   " = 1 V, all other electrodes 0 V.",
               c.signalEnable);
    }
  }

  // Gas
  // A missing table is not fatal if it can be created from the Gas.* keys;
  // the drift modes then create it before the run (takes minutes).
  const std::string gasPath = c.inputPath(c.gasFile);
  if (!fs::exists(gasPath)) {
    need(false, "gas table " + gasPath + " not found; it will be created from '" +
                    c.gasComposition + "' (Magboltz, takes minutes).", false);
    gasDefaultNotes();
  }
  if (c.signalIons || all) {
    need(!c.ionMobilityFile.empty(),
         "Gas.IonMobility is empty (needed for ion signals).", c.signalIons);
  }

  // Engine
  need(c.engine == "RKF" || c.engine == "MC" || c.engine == "Microscopic",
       "Transport.Engine must be RKF, MC or Microscopic (is '" + c.engine + "').");

  // Sources per mode
  if (mode == "single" || mode == "cloud" || all) {
    need(IsSet(c.point), "Source.Point (x y z in cm) is not set.", !all);
  }
  if (mode == "scan" || all) {
    need(c.scanX[2] >= 1 && c.scanY[2] >= 1 && IsSet(c.scanZ),
         "Scan.X / Scan.Y (min max n) or Scan.Z is not set.", !all);
    need(c.electrodeIndex(c.collectingElectrode) >= 0,
         "Electrode.Collecting '" + c.collectingElectrode +
             "' is not in Electrode.Labels.", !all);
  }
  if (mode == "alpha" || all) {
    needFile(c.inputPath(c.srimFile), "Alpha.SrimFile",
             "SRIM table (Helium in <gas> at the operating pressure) in gas_data/.",
             !all);
    need(IsSet(c.alphaPos), "Alpha.Position (x y z in cm) is not set.", !all);
  }
  return issues;
}

// ---- printing ----------------------------------------------------------------------

void PrintConfig(const SimConfig& c) {
  auto v3 = [](const std::array<double, 3>& a) {
    std::ostringstream s;
    s << a[0] << " " << a[1] << " " << a[2];
    return s.str();
  };
  std::cout << "---------------- configuration ----------------\n"
            << "config file : " << c.configFile << "\n"
            << "base dir    : " << c.baseDir << "\n"
            << "mesh        : " << c.fieldPath(c.meshFile) << "\n"
            << "dielectrics : " << c.fieldPath(c.dielectricsFile) << "\n"
            << "potential   : " << c.fieldPath(c.potentialFile) << "\n"
            << "mirror x/y/z: " << c.mirrorX << c.mirrorY << c.mirrorZ << "\n"
            << "gas file    : " << c.inputPath(c.gasFile) << "\n"
            << "engine      : " << c.engine << "\n"
            << "electrodes  :\n";
  for (const auto& e : c.electrodes) {
    std::cout << "   " << std::setw(8) << e.label << "  z = " << e.z
              << " cm  tol = " << e.tol << " cm  wp = "
              << (e.weightingFile.empty() ? "-" : c.fieldPath(e.weightingFile)) << "\n";
  }
  std::cout << "source point: " << v3(c.point) << "  n = " << c.nElectrons << "\n"
            << "signals     : " << (c.signalEnable ? "on" : "off") << "\n"
            << "output      : " << c.outputFile << "\n"
            << "------------------------------------------------\n";
}

std::string ConfigText(const SimConfig& c) {
  std::ifstream in(c.configFile);
  std::ostringstream s;
  s << in.rdbuf();
  if (!c.overrides.empty()) s << "\n# ---- command-line overrides ----\n";
  for (const auto& kv : c.overrides) s << "# --set " << kv << "\n";
  return s.str();
}

}  // namespace driftsim
