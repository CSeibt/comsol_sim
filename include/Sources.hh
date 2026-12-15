// Sources.hh — where the electrons start.
//
//   PointSource     Source.NElectrons electrons at Source.Point
//   GaussianCloud   Source.NElectrons electrons, Gaussian around Source.Point
//                   with widths Cloud.Sigma
//   ScanGrid        Scan.X x Scan.Y grid at height Scan.Z, Scan.Repeats per point
//   AlphaSource     alpha track from a SRIM table (Alpha.*), one start point per
//                   SRIM cluster carrying its electron count as weight
//
// Input for AlphaSource: a SRIM stopping table "Helium in <gas>", computed for
// the gas mixture and density at the operating pressure, in gas_data/.
#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "Config.hh"

namespace Garfield {
class Sensor;
class TrackSrim;
class ViewDrift;
}  // namespace Garfield

namespace driftsim {

/// Start of one (possibly weighted) electron.
struct StartPoint {
  double x = 0., y = 0., z = 0., t = 0.;  ///< [cm], [ns]
  std::size_t weight = 1;                 ///< number of real electrons it represents
};

std::vector<StartPoint> PointSource(const SimConfig& cfg);
std::vector<StartPoint> GaussianCloud(const SimConfig& cfg);
std::vector<StartPoint> ScanGrid(const SimConfig& cfg);

/// SRIM cluster as stored in the output (tree "clusters").
struct ClusterInfo {
  double x, y, z, t;   ///< position [cm], time [ns]
  int n;               ///< electrons in the cluster
  double energy;       ///< energy deposited [eV]
  double kinetic;      ///< alpha energy when the cluster was made [eV]
};

class AlphaSource {
 public:
  AlphaSource(const SimConfig& cfg, Garfield::Sensor& sensor);
  ~AlphaSource();
  /// Read the SRIM table. False if it cannot be read.
  bool Init();
  /// Generate one alpha track. Fills the clusters and returns the start points.
  std::vector<StartPoint> NewEvent(std::vector<ClusterInfo>& clusters);
  void EnablePlotting(Garfield::ViewDrift* view);
  void DisablePlotting();

 private:
  const SimConfig& m_cfg;
  std::unique_ptr<Garfield::TrackSrim> m_track;
};

}  // namespace driftsim
