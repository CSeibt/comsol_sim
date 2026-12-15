// Chamber.hh — the detector: COMSOL field map + gas + Sensor + electrodes.
//
// Input files (see comsol_data/README.md and gas_data/README.md):
//   comsol_data/mesh.mphtxt        COMSOL mesh            (Field.Mesh)
//   comsol_data/dielectrics.dat    materials per domain   (Field.Dielectrics)
//   comsol_data/potential.txt      V at the mesh nodes    (Field.Potential)
//   comsol_data/wp_<label>.txt     weighting potentials   (Electrode.<label>.WeightingPotential)
//   gas_data/<gas>.gas             Magboltz gas table     (Gas.File)
//
// Construction is two-step so that problems can be reported instead of thrown:
//   Chamber ch(cfg);  if (!ch.Build()) return 1;
#pragma once

#include <memory>
#include <string>

#include "Config.hh"
#include "Garfield/ComponentComsol.hh"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/Sensor.hh"

namespace driftsim {

class Chamber {
 public:
  explicit Chamber(const SimConfig& cfg) : m_cfg(cfg) {}
  Chamber(const Chamber&) = delete;
  Chamber& operator=(const Chamber&) = delete;

  /// Load the field map and gas, set up the sensor. False on failure.
  bool Build();

  Garfield::ComponentComsol& Field() { return m_field; }
  Garfield::MediumMagboltz& Gas() { return m_gas; }
  Garfield::Sensor& GetSensor() { return m_sensor; }
  const SimConfig& Config() const { return m_cfg; }

  /// True if weighting potentials were loaded for every electrode.
  bool HasWeightingPotentials() const { return m_hasWeighting; }

  /// Bounding box of the drift region (sensor area or field-map range) [cm].
  void GetArea(double& xmin, double& ymin, double& zmin, double& xmax,
               double& ymax, double& zmax);

 private:
  bool LoadField();
  bool LoadGas();
  bool LoadWeightingPotentials();
  bool SetupSensor();

  const SimConfig& m_cfg;
  Garfield::ComponentComsol m_field;
  Garfield::MediumMagboltz m_gas;
  Garfield::Sensor m_sensor;
  bool m_hasWeighting = false;
};

}  // namespace driftsim
