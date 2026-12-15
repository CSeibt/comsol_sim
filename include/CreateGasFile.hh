// CreateGasFile.hh — make a Magboltz gas table (*.gas) when none exists.
//
// A gas table holds drift velocity, diffusion, Townsend and attachment
// coefficients over a grid of E-fields, for one mixture, pressure and
// temperature. Computing it runs Magboltz once per field point and takes
// minutes, so it is done once and the file is reused afterwards.
//
// Config keys used (config/chamber.cfg):
//   Gas.File          where the table is read from / written to
//   Gas.Composition   mixture as "name fraction ...", e.g. "Ar 93 CO2 7" (max. 6 gases)
//   Gas.Pressure      [Torr]  (required for creating a table)
//   Gas.Temperature   [K]     (default 293.15)
//   Gas.FieldMin / Gas.FieldMax [V/cm], Gas.FieldPoints, Gas.FieldLog
//   Gas.Collisions    Magboltz collisions in units of 1e7 (more = less noise, slower)
//   Gas.PenningRate, Gas.PenningGas   optional Penning transfer
//
// Entry points
//   driftsim gas [--gas-file PATH] [--force]   only create the table
//   driftsim <drift mode>                       creates it first if it is missing
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Config.hh"

namespace driftsim {

/// Everything Magboltz needs to compute one gas table.
struct GasSpec {
  std::vector<std::pair<std::string, double>> components;  ///< (gas, fraction)
  double pressure = 760.;      ///< [Torr]
  double temperature = 293.15; ///< [K]
  double fieldMin = 100.;      ///< [V/cm]
  double fieldMax = 10000.;    ///< [V/cm]
  std::size_t fieldPoints = 20;
  bool fieldLog = true;        ///< logarithmic spacing of the field points
  int collisions = 10;         ///< Magboltz collisions / 1e7
  double penningRate = 0.;     ///< Penning transfer probability (0 = off)
  std::string penningGas;      ///< component receiving the Penning transfer
};

/// Build the gas definition from the config. Throws std::runtime_error if
/// Gas.Composition or Gas.Pressure is missing or malformed.
GasSpec GasSpecFromConfig(const SimConfig& cfg);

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
