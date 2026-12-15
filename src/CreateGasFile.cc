// CreateGasFile.cc — generate a Magboltz gas table from the Gas.* config keys.
#include "CreateGasFile.hh"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include "Garfield/MediumMagboltz.hh"

namespace fs = std::filesystem;

namespace driftsim {

GasSpec GasSpecFromConfig(const SimConfig& cfg) {
  GasSpec s;

  // Gas.Composition: alternating names and fractions, "Ar 93 CO2 7".
  std::istringstream in(cfg.gasComposition);
  std::string name;
  while (in >> name) {
    double fraction = 0.;
    if (!(in >> fraction)) {
      throw std::runtime_error("Gas.Composition: no fraction after '" + name +
                               "' (expected e.g. 'Ar 93 CO2 7').");
    }
    s.components.emplace_back(name, fraction);
  }
  if (s.components.empty()) {
    throw std::runtime_error("Gas.Composition is empty (e.g. 'Ar 93 CO2 7').");
  }
  if (s.components.size() > 6) {
    throw std::runtime_error("Gas.Composition: Magboltz allows at most 6 gases.");
  }

  // The pressure has no safe default: a table at the wrong pressure gives
  // wrong drift velocities without any warning.
  if (std::isnan(cfg.pressure)) {
    throw std::runtime_error("Gas.Pressure [Torr] must be set to create a gas table.");
  }
  s.pressure = cfg.pressure;
  if (!std::isnan(cfg.temperature)) s.temperature = cfg.temperature;

  s.fieldMin = cfg.gasFieldMin;
  s.fieldMax = cfg.gasFieldMax;
  s.fieldPoints = cfg.gasFieldPoints;
  s.fieldLog = cfg.gasFieldLog;
  s.collisions = cfg.gasCollisions;
  s.penningRate = cfg.gasPenningRate;
  s.penningGas = cfg.gasPenningGas;

  if (!(s.fieldMin > 0. && s.fieldMax > s.fieldMin) || s.fieldPoints < 1) {
    throw std::runtime_error("Gas.FieldMin/FieldMax/FieldPoints: need 0 < min < max and n >= 1.");
  }
  if (s.collisions < 1) throw std::runtime_error("Gas.Collisions must be >= 1.");
  return s;
}

std::string Describe(const GasSpec& s) {
  std::ostringstream names, fractions;
  for (std::size_t i = 0; i < s.components.size(); ++i) {
    names << (i ? "/" : "") << s.components[i].first;
    fractions << (i ? "/" : "") << s.components[i].second;
  }
  std::ostringstream out;
  out << names.str() << " " << fractions.str() << ", " << s.pressure << " Torr, "
      << s.temperature << " K, " << s.fieldMin << "-" << s.fieldMax << " V/cm ("
      << s.fieldPoints << " pts, " << (s.fieldLog ? "log" : "linear") << "), "
      << s.collisions << "e7 collisions";
  if (s.penningRate > 0.) out << ", Penning " << s.penningRate << " (" << s.penningGas << ")";
  return out.str();
}

bool CreateGasFile(const GasSpec& s, const std::string& path) {
  // SetComposition takes exactly six (name, fraction) pairs; pad unused ones.
  std::vector<std::pair<std::string, double>> c = s.components;
  c.resize(6, {"", 0.});

  Garfield::MediumMagboltz gas;
  if (!gas.SetComposition(c[0].first, c[0].second, c[1].first, c[1].second,
                          c[2].first, c[2].second, c[3].first, c[3].second,
                          c[4].first, c[4].second, c[5].first, c[5].second)) {
    std::cerr << "CreateGasFile: Magboltz does not accept the composition "
                 "(check the gas names in Gas.Composition).\n";
    return false;
  }
  gas.SetPressure(s.pressure);
  gas.SetTemperature(s.temperature);
  gas.SetFieldGrid(s.fieldMin, s.fieldMax, s.fieldPoints, s.fieldLog);
  if (s.penningRate > 0.) {
    // lambda = 0: the Penning electron is produced at the excitation point.
    const bool ok = s.penningGas.empty()
                        ? gas.EnablePenningTransfer(s.penningRate, 0.)
                        : gas.EnablePenningTransfer(s.penningRate, 0., s.penningGas);
    if (!ok) {
      std::cerr << "CreateGasFile: could not enable Penning transfer.\n";
      return false;
    }
  }

  std::cout << "CreateGasFile: computing gas table\n    " << Describe(s)
            << "\n    -> " << path << "\n"
            << "    This runs Magboltz for every field point and can take several minutes.\n";
  const auto t0 = std::chrono::steady_clock::now();
  gas.GenerateGasTable(s.collisions);
  const auto sec = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::steady_clock::now() - t0).count();

  const fs::path p(path);
  if (p.has_parent_path()) fs::create_directories(p.parent_path());
  if (!gas.WriteGasFile(path)) {
    std::cerr << "CreateGasFile: could not write " << path << "\n";
    return false;
  }
  std::cout << "CreateGasFile: wrote " << path << " (" << sec << " s)\n";
  return true;
}

bool EnsureGasFile(const SimConfig& cfg, bool force) {
  const std::string path = cfg.inputPath(cfg.gasFile);
  if (path.empty()) {
    std::cerr << "EnsureGasFile: Gas.File is empty (set it or pass --gas-file PATH).\n";
    return false;
  }
  if (fs::exists(path) && !force) {
    std::cout << "Gas table found: " << path << "\n";
    return true;
  }
  if (fs::exists(path)) std::cout << "Gas table exists, recomputing (--force): " << path << "\n";
  else std::cout << "Gas table not found, creating it: " << path << "\n";

  try {
    return CreateGasFile(GasSpecFromConfig(cfg), path);
  } catch (const std::exception& e) {
    std::cerr << "EnsureGasFile: " << e.what() << "\n";
    return false;
  }
}

}  // namespace driftsim
