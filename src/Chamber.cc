// Chamber.cc — set up field map, gas and sensor from the configuration.
#include "Chamber.hh"

#include <cmath>
#include <exception>
#include <iostream>

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

bool Chamber::Build() {
  // Order matters: the gas must exist before it is attached to the field map,
  // and weighting potentials can only be added to an initialised map.
  if (!LoadGas()) return false;
  if (!LoadField()) return false;
  if (!LoadWeightingPotentials()) return false;
  return SetupSensor();
}

// -----------------------------------------------------------------------------
// Field map: comsol_data/{mesh.mphtxt, dielectrics.dat, potential.txt}
// -----------------------------------------------------------------------------
bool Chamber::LoadField() {
  // Optional: import only a sub-volume of a large model (before Initialise!).
  if (m_cfg.useImportRange) {
    const auto& r = m_cfg.importRange;
    m_field.SetImportRange(r[0], r[1], r[2], r[3], r[4], r[5]);
  }
  try {
    // Unit "" = read "% Length unit:" from the COMSOL header (usually mm).
    if (!m_field.Initialise(m_cfg.fieldPath(m_cfg.meshFile),
                            m_cfg.fieldPath(m_cfg.dielectricsFile),
                            m_cfg.fieldPath(m_cfg.potentialFile),
                            m_cfg.lengthUnit)) {
      cerr << "Chamber: ComponentComsol::Initialise failed.\n";
      return false;
    }
  } catch (const exception& e) {
    cerr << "Chamber: could not load the field map: " << e.what() << "\n";
    return false;
  }

  // Symmetries of the model. For a unit cell of the grids use mirror
  // periodicity in x and y (as in Garfield's Examples/Comsol/gem.C).
  if (m_cfg.mirrorX) m_field.EnableMirrorPeriodicityX();
  if (m_cfg.mirrorY) m_field.EnableMirrorPeriodicityY();
  if (m_cfg.mirrorZ) m_field.EnableMirrorPeriodicityZ();
  if (m_cfg.periodicX) m_field.EnablePeriodicityX();
  if (m_cfg.periodicY) m_field.EnablePeriodicityY();
  if (m_cfg.tetTree) m_field.EnableTetrahedralTreeForElementSearch();

  // The lowest-permittivity material in dielectrics.dat (the gas) is the
  // drift medium; attach the Magboltz gas to it.
  m_field.SetGas(&m_gas);
  m_field.PrintRange();
  m_field.PrintMaterials();
  return true;
}

// -----------------------------------------------------------------------------
// Gas: gas_data/<name>.gas (made with ../test/gas_sim_test)
// -----------------------------------------------------------------------------
bool Chamber::LoadGas() {
  const string file = m_cfg.inputPath(m_cfg.gasFile);
  if (!m_gas.LoadGasFile(file)) {
    cerr << "Chamber: could not load gas table " << file << "\n";
    return false;
  }
  // The gas table was computed at one pressure/temperature. Changing them here
  // only makes sense for small corrections; regenerate the table otherwise.
  if (!isnan(m_cfg.pressure) &&
      abs(m_cfg.pressure - m_gas.GetPressure()) > 1.e-3 * m_gas.GetPressure()) {
    cerr << "Chamber: WARNING Gas.Pressure = " << m_cfg.pressure
              << " Torr differs from the gas table (" << m_gas.GetPressure()
              << " Torr). Using the config value.\n";
    m_gas.SetPressure(m_cfg.pressure);
  }
  if (!isnan(m_cfg.temperature)) m_gas.SetTemperature(m_cfg.temperature);

  // Ion mobility, needed only for ion drift (signals with Signal.Ions = true).
  // Plain file names are looked up in $GARFIELD_INSTALL/share/Garfield/Data.
  if (!m_cfg.ionMobilityFile.empty() &&
      !m_gas.LoadIonMobility(m_cfg.ionMobilityFile)) {
    cerr << "Chamber: could not load ion mobility " << m_cfg.ionMobilityFile
              << " (is setupGarfield.sh sourced?)\n";
    return false;
  }
  m_gas.PrintGas();
  return true;
}

// -----------------------------------------------------------------------------
// Weighting potentials: comsol_data/wp_<label>.txt, one per electrode.
// Same mesh as potential.txt; electrode <label> at 1 V, all others at 0 V.
// -----------------------------------------------------------------------------
bool Chamber::LoadWeightingPotentials() {
  m_hasWeighting = !m_cfg.electrodes.empty();
  for (const auto& e : m_cfg.electrodes) {
    if (e.weightingFile.empty()) {
      m_hasWeighting = false;
      continue;
    }
    try {
      if (!m_field.SetWeightingPotential(m_cfg.fieldPath(e.weightingFile), e.label)) {
        cerr << "Chamber: weighting potential for " << e.label << " failed.\n";
        return false;
      }
    } catch (const exception& ex) {
      if (m_cfg.signalEnable) {
        cerr << "Chamber: " << ex.what() << "\n";
        return false;
      }
      // Without signals a missing weighting potential is not an error.
      m_hasWeighting = false;
    }
  }
  if (m_cfg.signalEnable && !m_hasWeighting) {
    cerr << "Chamber: Signal.Enable = true but not every electrode has a "
                 "weighting potential.\n";
    return false;
  }
  return true;
}

// -----------------------------------------------------------------------------
// Sensor: the drift area and the read-out electrodes.
// -----------------------------------------------------------------------------
bool Chamber::SetupSensor() {
  m_sensor.AddComponent(&m_field);
  if (m_hasWeighting) {
    for (const auto& e : m_cfg.electrodes) m_sensor.AddElectrode(&m_field, e.label);
  }
  if (m_cfg.signalEnable) {
    m_sensor.SetTimeWindow(m_cfg.signalTStart, m_cfg.signalTStep, m_cfg.signalNSteps);
  }
  // Electrons leaving this box stop with StatusLeftDriftArea.
  // Without Sensor.Area the bounding box of the field map is used.
  bool ok = false;
  if (m_cfg.useSensorArea) {
    const auto& a = m_cfg.sensorArea;
    ok = m_sensor.SetArea(a[0], a[1], a[2], a[3], a[4], a[5]);
  } else {
    ok = m_sensor.SetArea(true);
  }
  if (!ok) cerr << "Chamber: could not set the sensor area.\n";
  return ok;
}

void Chamber::GetArea(double& xmin, double& ymin, double& zmin, double& xmax,
                      double& ymax, double& zmax) {
  m_sensor.GetArea(xmin, ymin, zmin, xmax, ymax, zmax);
}

}  // namespace driftsim
