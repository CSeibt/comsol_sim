// Config.hh — run configuration of the drift simulation.
//
// The configuration is a ROOT TEnv file (default: config/chamber.cfg).
// Every key is documented there. Values can be overridden on the command line
// with  --set Key=Value.
//
// Relative file names are resolved like this:
//   Field.*  files   ->  <Project.BaseDir>/<Field.Dir>/<file>     (comsol_data/)
//   Gas.File, Alpha.SrimFile -> <Project.BaseDir>/<file>            (gas_data/...)
//   Output.File      ->  relative to the current working directory
// Project.BaseDir defaults to the source directory of this project
// (compile definition DRIFTSIM_PROJECT_DIR).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "CreateGasFile.hh"  // gasdefaults: gas settings and their defaults

class TEnv;

namespace driftsim {

/// One electrode of the chamber (anode, grid1, grid2, ...).
struct ElectrodeConfig {
  std::string label;           ///< name used by Sensor/ComponentComsol, e.g. "anode"
  double z = std::nan("");     ///< z position of the electrode plane [cm]
  double tol = 0.005;          ///< |z_end - z| below this counts as "ended here" [cm]
  std::string weightingFile;   ///< weighting potential export (empty = no signal)
};

/// Everything the program needs, filled from the TEnv file.
struct SimConfig {
  // ---- general -------------------------------------------------------------
  std::string configFile;      ///< path of the file that was read
  std::vector<std::string> overrides;  ///< --set Key=Value given on the command line
  std::string baseDir;         ///< base for relative input paths
  bool batch = false;          ///< no interactive canvases (set by -b)

  // ---- field map (COMSOL) ----------------------------------------------------
  std::string fieldDir;        ///< folder with the exports (comsol_data)
  std::string meshFile;        ///< mesh.mphtxt
  std::string dielectricsFile; ///< dielectrics.dat
  std::string potentialFile;   ///< potential.txt
  std::string lengthUnit;      ///< "" = take it from the COMSOL header
  bool mirrorX = false, mirrorY = false, mirrorZ = false;
  bool periodicX = false, periodicY = false;
  bool tetTree = true;         ///< faster element search for big meshes
  bool useImportRange = false;
  std::array<double, 6> importRange{};  ///< xmin xmax ymin ymax zmin zmax [cm]

  // ---- electrodes ----------------------------------------------------------
  std::vector<ElectrodeConfig> electrodes;
  std::string collectingElectrode = "anode";  ///< for transparency maps

  // ---- gas -----------------------------------------------------------------
  std::string gasFile = gasdefaults::kFile;  ///< Magboltz gas table (*.gas)
  std::string ionMobilityFile; ///< e.g. IonMobility_Ar+_Ar.txt (Garfield data dir)
  double pressure = std::nan("");    ///< [Torr]; NaN = keep value of gas file
  double temperature = std::nan(""); ///< [K];    NaN = keep value of gas file
  // Used only to create a missing gas table. Defaults: gasdefaults in
  // CreateGasFile.hh (the only place where they are defined).
  /// "Ar 93 CO2 7"; empty = use gasdefaults::kComposition (CreateGasFile.hh)
  std::string gasComposition;
  double gasFieldMin = gasdefaults::kFieldMin;             ///< [V/cm]
  double gasFieldMax = gasdefaults::kFieldMax;             ///< [V/cm]
  std::size_t gasFieldPoints = gasdefaults::kFieldPoints;
  bool gasFieldLog = gasdefaults::kFieldLog;
  int gasCollisions = gasdefaults::kCollisions;            ///< Magboltz collisions / 1e7
  double gasPenningRate = gasdefaults::kPenningRate;       ///< 0 = no Penning transfer
  std::string gasPenningGas = gasdefaults::kPenningGas;

  // ---- sensor & transport ----------------------------------------------------
  bool useSensorArea = false;
  std::array<double, 6> sensorArea{};  ///< xmin ymin zmin xmax ymax zmax [cm]
  std::string engine = "MC";   ///< RKF | MC | Microscopic
  double mcDistanceStep = 2.e-4;     ///< AvalancheMC step [cm]
  double microInitialEnergy = 0.1;   ///< start energy for microscopic tracking [eV]
  bool enableAttachment = true;
  bool storeDriftLines = false;
  unsigned threads = 1;

  // ---- sources ---------------------------------------------------------------
  std::array<double, 3> point{std::nan(""), std::nan(""), std::nan("")};  ///< [cm]
  std::size_t nElectrons = 1;
  std::array<double, 3> cloudSigma{0.01, 0.01, 0.01};  ///< [cm]
  std::array<double, 3> scanX{}, scanY{};  ///< min max n
  double scanZ = std::nan("");
  std::size_t scanRepeats = 10;

  std::string srimFile;
  double alphaEnergy = 5.486e6;  ///< [eV] (Am-241 main line)
  std::array<double, 3> alphaPos{std::nan(""), std::nan(""), std::nan("")};
  std::array<double, 3> alphaDir{0., 0., 1.};  ///< (0,0,0) = isotropic
  bool alphaIsotropic = false;
  int alphaClusterSize = 500;
  double workFunction = std::nan("");  ///< W [eV]; NaN = TrackSrim default
  double fanoFactor = std::nan("");
  std::size_t nEvents = 1;

  // ---- signals ---------------------------------------------------------------
  bool signalEnable = false;
  bool signalIons = false;
  double signalTStart = 0., signalTStep = 1.;  ///< [ns]
  std::size_t signalNSteps = 1000;

  // ---- output ----------------------------------------------------------------
  std::string outputFile = "driftsim.root";
  bool plot = true;
  std::uint64_t seed = 0;

  /// Absolute path of a COMSOL file (Field.Dir + name).
  std::string fieldPath(const std::string& name) const;
  /// Absolute path of a file relative to Project.BaseDir.
  std::string inputPath(const std::string& name) const;
  /// Electrode index by label, -1 if unknown.
  int electrodeIndex(const std::string& label) const;
};

/// Read the TEnv file and apply "Key=Value" overrides. Throws std::runtime_error.
SimConfig LoadConfig(const std::string& file,
                     const std::vector<std::string>& overrides);

/// Problem found while checking the inputs.
struct InputIssue {
  bool fatal;               ///< mode cannot run
  std::string what;         ///< description incl. where the file is expected
};

/// Check that all files and values needed by a mode are there.
/// mode: check | gas | field | single | cloud | scan | alpha
std::vector<InputIssue> CheckInputs(const SimConfig& cfg, const std::string& mode);

/// Print the configuration in readable form.
void PrintConfig(const SimConfig& cfg);

/// Full text of the config file plus the --set overrides (stored in the ROOT output).
std::string ConfigText(const SimConfig& cfg);

}  // namespace driftsim
