// Plotting.hh — field, mesh and drift line pictures.
//
// The plots are saved as PDF next to the output file:
// <Output.File without .root>_<name>.pdf. In interactive mode (no -b) the
// canvases also stay open until ROOT is quit.
// The viewing plane is xz through the middle of the sensor area in y
// (drift direction z is vertical).
#pragma once

#include <memory>
#include <string>

#include "Config.hh"

namespace Garfield {
class ViewDrift;
}

namespace driftsim {

class Chamber;

/// Potential and |E| maps, the mesh, and a z-profile of |E|.
void PlotField(Chamber& ch, const SimConfig& cfg);

/// Print min/max |E| along z through the area centre (gas-table range check).
void ReportFieldRange(Chamber& ch, std::size_t nSamples = 1000);

/// Collects drift lines and draws them over the mesh.
class DriftPlot {
 public:
  explicit DriftPlot(const SimConfig& cfg);
  ~DriftPlot();
  Garfield::ViewDrift* View() { return m_view.get(); }
  /// Draw the collected drift lines on top of the mesh and save the PDF.
  void Draw(Chamber& ch, const std::string& name);

 private:
  const SimConfig& m_cfg;
  std::unique_ptr<Garfield::ViewDrift> m_view;
};

/// <Output.File without extension>_<name>.pdf
std::string PlotFileName(const SimConfig& cfg, const std::string& name);

}  // namespace driftsim
