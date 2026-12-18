// CreateGasFile.hh — make a Magboltz gas table (*.gas) when none exists.
//
// A gas table holds drift velocity, diffusion, Townsend and attachment
// coefficients over a grid of E-fields, for one mixture, pressure and
// temperature. Computing it runs Magboltz once per field point and takes
// minutes, so it is done once and the file is reused afterwards.
//
// Entry points
//   driftsim gas [--gas-file PATH] [--force]   only create the table
//   driftsim <drift mode>                       creates it first if it is missing
#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace driftsim {

// =============================================================================
//   GAS SETTINGS — the measurement gas, edit here
// =============================================================================
// config/chamber.cfg does not set the gas, so these values are used. Rebuild
// after editing. A Gas.* key added to the config (see config/chamber_legacy.cfg),
// --set or --gas-file still wins over the value here.
// These are the only place in the code where the gas values are defined:
// Config.hh/.cc and GasSpec below take them from here.
/// A gas mixture: list of (Magboltz gas name, fraction) pairs, e.g.
/// {{"Ar", 93.}, {"CO2", 7.}}. Fractions are relative (Magboltz normalises
/// them), so percent or parts both work. Magboltz allows at most 6 gases.
using GasMixture = std::vector<std::pair<std::string, double>>;

namespace gasdefaults {

/// Gas table to load / create (Gas.File), relative to the project dir.
inline constexpr const char* kFile = "gas_data/ar_95_ch4_5.gas";

/// Mixture (Gas.Composition): one {name, fraction} pair per gas, max. 6 gases.
/// Add or remove lines to change the number of components.
inline const GasMixture kComposition = {
    {"Ar", 95.},
    {"CH4", 5.},
};

/// Pressure [Torr] (Gas.Pressure). Standard here: 1050 mbar = 787.5651 Torr.
/// Only used when CREATING a table: when loading one with Gas.Pressure empty,
/// the table keeps its own pressure. A warning is printed when it is used.
inline constexpr double kPressure = 1050. * 0.750062;   // 1050 mbar to Torr = 787.5651 Torr

/// Temperature [K] (Gas.Temperature); same rule as kPressure.
inline constexpr double kTemperature = 293.15;

/// E-field grid of the table [V/cm] (Gas.FieldMin/FieldMax/FieldPoints/FieldLog).
/// Must cover the |E| range printed by `driftsim field`.
inline constexpr double kFieldMin = 10.;   // must be > 0 (log grid)
inline constexpr double kFieldMax = 1.5e3;  // 1500 V/cm
inline constexpr std::size_t kFieldPoints = 20;
inline constexpr bool kFieldLog = true;  ///< logarithmic spacing of the points

/// Magboltz collisions per field point, in units of 1e7 (Gas.Collisions).
/// More = smoother tables but slower (~20 s per point and 1e7 here).
inline constexpr int kCollisions = 10;

/// Penning transfer (Gas.PenningRate, Gas.PenningGas): probability 0..1
/// (0 = off) and the receiving gas ("" = all components).
inline constexpr double kPenningRate = 0.;
inline constexpr const char* kPenningGas = "";

}  // namespace gasdefaults
// =============================================================================

struct SimConfig;  // Config.hh (only used by reference here)

/// Everything Magboltz needs to compute one gas table (defaults: gasdefaults).
struct GasSpec {
  GasMixture components = gasdefaults::kComposition;  ///< (gas, fraction)
  double pressure = gasdefaults::kPressure;        ///< [Torr]
  double temperature = gasdefaults::kTemperature;  ///< [K]
  double fieldMin = gasdefaults::kFieldMin;        ///< [V/cm]
  double fieldMax = gasdefaults::kFieldMax;        ///< [V/cm]
  std::size_t fieldPoints = gasdefaults::kFieldPoints;
  bool fieldLog = gasdefaults::kFieldLog;          ///< logarithmic spacing
  int collisions = gasdefaults::kCollisions;       ///< Magboltz collisions / 1e7
  double penningRate = gasdefaults::kPenningRate;  ///< Penning probability (0 = off)
  std::string penningGas = gasdefaults::kPenningGas;  ///< receiving component
};

/// Build the gas definition from the config; empty keys take the values from
/// gasdefaults (pressure/temperature with a warning). Throws std::runtime_error
/// if a value is malformed.
GasSpec GasSpecFromConfig(const SimConfig& cfg);

/// The mixture in config syntax, e.g. "Ar 95 CH4 5" (for messages).
std::string FormatComposition(const GasMixture& mix);

/// Short description, e.g. "Ar/CO2 93/7, 2280 Torr, 293.15 K, 100-10000 V/cm (20 pts)".
std::string Describe(const GasSpec& spec);

/// Run Magboltz and write the table to `path` (parent folders are created).
/// Returns false if Magboltz or writing the file fails.
bool CreateGasFile(const GasSpec& spec, const std::string& path);

/// Make sure the gas table of the config exists: return true at once if it
/// does, otherwise create it from the Gas.* keys. With `force` an existing
/// file is recomputed and overwritten.
bool EnsureGasFile(const SimConfig& cfg, bool force = false);

}  // namespace driftsim
