// Output.hh — ROOT output file (Output.File).
//
// Contents
//   TTree electrons   event id x0 y0 z0 t0 x1 y1 z1 t1 status electrode pathLength weight
//   TTree driftlines  event id n x[n] y[n] z[n] t[n]      (only with StoreDriftLines)
//   TTree clusters    event x y z t n energy kinetic       (alpha mode)
//   TH1D  hDriftTime  drift time of electrons reaching Electrode.Collecting [ns]
//   TH2D  hEndXY      end position on Electrode.Collecting [cm]
//   TH2D  hScanAll / hScanCollected / hTransparency   (scan mode)
//   TH1D  signal_<label>_evt<N>   induced current [fC/ns = uA] (Signal.Enable)
//   TObjString config full config text used, incl. --set overrides
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Config.hh"
#include "Sources.hh"
#include "Transport.hh"

class TFile;
class TTree;
class TH1D;
class TH2D;

namespace Garfield {
class Sensor;
}

namespace driftsim {

class Output {
 public:
  Output(const SimConfig& cfg, const std::string& mode);
  ~Output();

  bool Open();
  void FillElectron(long event, long id, const DriftResult& r);
  void FillClusters(long event, const std::vector<ClusterInfo>& clusters);
  /// Store the induced signals of this event and clear the sensor.
  void FillSignals(long event, Garfield::Sensor& sensor);
  /// Write everything and close the file.
  void Close();

 private:
  void BookScan();

  const SimConfig& m_cfg;
  std::string m_mode;
  std::unique_ptr<TFile> m_file;
  TTree* m_electrons = nullptr;   // owned by m_file
  TTree* m_driftlines = nullptr;
  TTree* m_clusters = nullptr;
  TH1D* m_hDriftTime = nullptr;
  TH2D* m_hEndXY = nullptr;
  TH2D* m_hScanAll = nullptr;
  TH2D* m_hScanCollected = nullptr;
  int m_collecting = -1;

  // tree buffers
  struct {
    long event, id;
    double x0, y0, z0, t0, x1, y1, z1, t1, pathLength;
    int status, electrode;
    unsigned long weight;
  } m_e{};
  struct {
    long event, id;
    std::vector<double> x, y, z, t;
  } m_d;
  struct {
    long event;
    double x, y, z, t, energy, kinetic;
    int n;
  } m_c{};
};

}  // namespace driftsim
