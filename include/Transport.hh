// Transport.hh — one interface for the three Garfield drift engines.
//
//   RKF          DriftLineRKF          mean drift line, no diffusion, fast
//   MC           AvalancheMC           drift with diffusion (gas table), weights
//   Microscopic  AvalancheMicroscopic  collision by collision (cross sections), slow
//
// All engines use DriftElectron (no gas gain in an ionization chamber).
//
// Multithreading (Transport.Threads): MC and Microscopic can drift a batch of
// electrons on several threads. DriftElectrons() then hands all start points
// to Garfield at once (AddElectron + ResumeAvalanche/ResumeDrifting) instead of
// drifting them one by one. Threads = 1 keeps the one-by-one path; RKF always
// uses it (DriftLineRKF has no multithreading).
#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Config.hh"
#include "Sources.hh"

namespace Garfield {
class AvalancheMC;
class AvalancheMicroscopic;
class DriftLineRKF;
class Sensor;
class ViewDrift;
}  // namespace Garfield

namespace driftsim {

/// Result of one drifted electron, independent of the engine.
struct DriftResult {
  double x0 = 0., y0 = 0., z0 = 0., t0 = 0.;  ///< start [cm, ns]
  double x1 = 0., y1 = 0., z1 = 0., t1 = 0.;  ///< end   [cm, ns]
  int status = 0;            ///< Garfield status code (GarfieldConstants.hh)
  int electrode = 0;         ///< filled by Classify (see Classify.hh)
  double pathLength = 0.;    ///< [cm]; 0 if the engine does not provide it
  std::size_t weight = 1;
  std::vector<std::array<double, 4>> path;  ///< (x,y,z,t), only if StoreDriftLines
  bool ok = false;           ///< engine call succeeded
};

class Transport {
 public:
  enum class Engine { RKF, MC, Microscopic };

  Transport(const SimConfig& cfg, Garfield::Sensor& sensor);
  ~Transport();

  Engine GetEngine() const { return m_engine; }
  std::string EngineName() const;

  /// Drift one electron (weight w) from (x, y, z) at time t.
  DriftResult DriftElectron(double x, double y, double z, double t, std::size_t w = 1);

  /// Drift all start points of one event. Multithreaded in batches for MC and
  /// Microscopic if Transport.Threads != 1, otherwise one by one.
  /// The order of the results is NOT the order of `pts` in the batch path;
  /// every result carries its own start point (x0..t0) and weight.
  std::vector<DriftResult> DriftElectrons(const std::vector<StartPoint>& pts);

  /// True if DriftElectrons() uses the multithreaded batch path.
  bool UsesBatches() const { return m_batch; }

  /// Drift the positive ion created at the same point (for ion signals).
  /// Uses DriftLineRKF; needs Gas.IonMobility.
  bool DriftIon(double x, double y, double z, double t, std::size_t w = 1);

  /// Draw drift lines into this view (call before drifting).
  void EnablePlotting(Garfield::ViewDrift* view);
  /// Stop drawing (must be called before the ViewDrift is destroyed).
  void DisablePlotting();

 private:
  const SimConfig& m_cfg;
  Engine m_engine;
  std::unique_ptr<Garfield::DriftLineRKF> m_rkf;
  std::unique_ptr<Garfield::AvalancheMC> m_mc;
  std::unique_ptr<Garfield::AvalancheMicroscopic> m_micro;
  std::unique_ptr<Garfield::DriftLineRKF> m_ionDrift;  ///< for Signal.Ions
  bool m_batch = false;  ///< MC/Microscopic with Transport.Threads != 1

  /// Transport one batch on the Garfield worker threads, append the results.
  void DriftBatch(const std::vector<StartPoint>& pts, std::size_t begin,
                  std::size_t end, std::vector<DriftResult>& out);
};

}  // namespace driftsim
