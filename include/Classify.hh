// Classify.hh — where did an electron end up?
//
// Electrons that run into a meshed conductor (grid wire) stop at its surface
// with StatusLeftDriftMedium; electrons reaching an electrode that is only a
// boundary of the COMSOL model (often the anode plate) stop with
// StatusLeftDriftArea. In both cases the end z is compared with the electrode planes
// from the config (Electrode.<label>.Z / .Tol). The result is
//   >= 0   index into SimConfig::electrodes (0 = first label, e.g. anode)
//   < 0    one of the EndCode values below
// This uses only the geometry in the config, not COMSOL domain numbers, and
// works the same for all transport engines.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "Config.hh"
#include "Transport.hh"

namespace driftsim {

enum EndCode : int {
  kLeftArea = -1,      ///< left the sensor area (side walls, outside the cell)
  kAttached = -2,      ///< attached to an electronegative gas molecule
  kUnclassified = -3,  ///< stopped in a conductor that matches no electrode plane
  kError = -4,         ///< engine failure, too many steps, ...
};

/// Classify one result (also stores it in r.electrode).
int Classify(const SimConfig& cfg, DriftResult& r);

/// Name of a classification code ("anode", "attached", ...).
std::string EndName(const SimConfig& cfg, int code);

/// Counts per outcome, weighted by the electron weight.
class EndCounter {
 public:
  explicit EndCounter(const SimConfig& cfg);
  void Add(const DriftResult& r);
  double Total() const { return m_total; }
  double Count(int code) const;
  void Print() const;

 private:
  const SimConfig& m_cfg;
  std::vector<double> m_electrode;  ///< per electrode
  std::array<double, 4> m_other{};  ///< per EndCode (-1..-4)
  double m_total = 0.;
};

}  // namespace driftsim
