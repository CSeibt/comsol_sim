// Output.cc — ROOT trees and histograms.
#include "Output.hh"

#include <TFile.h>
#include <TH1D.h>
#include <TH2D.h>
#include <TObjString.h>
#include <TTree.h>

#include <filesystem>
#include <iostream>

#include "Garfield/Sensor.hh"

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

Output::Output(const SimConfig& cfg, const string& mode)
    : m_cfg(cfg), m_mode(mode) {}

Output::~Output() {
  if (m_file) Close();
}

bool Output::Open() {
  const filesystem::path p(m_cfg.outputFile);
  if (p.has_parent_path()) filesystem::create_directories(p.parent_path());
  m_file.reset(TFile::Open(m_cfg.outputFile.c_str(), "RECREATE"));
  if (!m_file || m_file->IsZombie()) {
    cerr << "Output: cannot open " << m_cfg.outputFile << "\n";
    m_file.reset();
    return false;
  }

  m_electrons = new TTree("electrons", "drifted electrons");
  m_electrons->Branch("event", &m_e.event);
  m_electrons->Branch("id", &m_e.id);
  m_electrons->Branch("x0", &m_e.x0);
  m_electrons->Branch("y0", &m_e.y0);
  m_electrons->Branch("z0", &m_e.z0);
  m_electrons->Branch("t0", &m_e.t0);
  m_electrons->Branch("x1", &m_e.x1);
  m_electrons->Branch("y1", &m_e.y1);
  m_electrons->Branch("z1", &m_e.z1);
  m_electrons->Branch("t1", &m_e.t1);
  m_electrons->Branch("status", &m_e.status);
  m_electrons->Branch("electrode", &m_e.electrode);
  m_electrons->Branch("pathLength", &m_e.pathLength);
  m_electrons->Branch("weight", &m_e.weight);

  if (m_cfg.storeDriftLines) {
    m_driftlines = new TTree("driftlines", "drift line points");
    m_driftlines->Branch("event", &m_d.event);
    m_driftlines->Branch("id", &m_d.id);
    m_driftlines->Branch("x", &m_d.x);
    m_driftlines->Branch("y", &m_d.y);
    m_driftlines->Branch("z", &m_d.z);
    m_driftlines->Branch("t", &m_d.t);
  }
  if (m_mode == "alpha") {
    m_clusters = new TTree("clusters", "SRIM clusters");
    m_clusters->Branch("event", &m_c.event);
    m_clusters->Branch("x", &m_c.x);
    m_clusters->Branch("y", &m_c.y);
    m_clusters->Branch("z", &m_c.z);
    m_clusters->Branch("t", &m_c.t);
    m_clusters->Branch("n", &m_c.n);
    m_clusters->Branch("energy", &m_c.energy);
    m_clusters->Branch("kinetic", &m_c.kinetic);
  }

  // Ranges are not known in advance: xmin = xmax lets ROOT pick them
  // from the first entries (automatic binning).
  m_collecting = m_cfg.electrodeIndex(m_cfg.collectingElectrode);
  m_hDriftTime = new TH1D("hDriftTime",
                          ("drift time to " + m_cfg.collectingElectrode +
                           ";t_{1} - t_{0} [ns];electrons").c_str(),
                          200, 0., 0.);
  m_hEndXY = new TH2D("hEndXY",
                      ("end point on " + m_cfg.collectingElectrode +
                       ";x [cm];y [cm]").c_str(),
                      100, 0., 0., 100, 0., 0.);
  if (m_mode == "scan") BookScan();

  m_file->cd();
  TObjString text(ConfigText(m_cfg).c_str());
  m_file->WriteObject(&text, "config");
  return true;
}

void Output::BookScan() {
  const int nx = static_cast<int>(m_cfg.scanX[2]);
  const int ny = static_cast<int>(m_cfg.scanY[2]);
  m_hScanAll = new TH2D("hScanAll", "started;x_{0} [cm];y_{0} [cm]", nx,
                        m_cfg.scanX[0], m_cfg.scanX[1], ny, m_cfg.scanY[0],
                        m_cfg.scanY[1]);
  m_hScanCollected = new TH2D(
      "hScanCollected",
      ("reached " + m_cfg.collectingElectrode + ";x_{0} [cm];y_{0} [cm]").c_str(), nx,
      m_cfg.scanX[0], m_cfg.scanX[1], ny, m_cfg.scanY[0], m_cfg.scanY[1]);
}

void Output::FillElectron(long event, long id, const DriftResult& r) {
  m_e = {event, id, r.x0, r.y0, r.z0, r.t0, r.x1, r.y1, r.z1, r.t1,
         r.pathLength, r.status, r.electrode, r.weight};
  m_electrons->Fill();

  const double w = static_cast<double>(r.weight);
  if (r.electrode == m_collecting) {
    m_hDriftTime->Fill(r.t1 - r.t0, w);
    m_hEndXY->Fill(r.x1, r.y1, w);
  }
  if (m_hScanAll) {
    m_hScanAll->Fill(r.x0, r.y0, w);
    if (r.electrode == m_collecting) m_hScanCollected->Fill(r.x0, r.y0, w);
  }
  if (m_driftlines && !r.path.empty()) {
    m_d.event = event;
    m_d.id = id;
    m_d.x.clear(); m_d.y.clear(); m_d.z.clear(); m_d.t.clear();
    for (const auto& q : r.path) {
      m_d.x.push_back(q[0]);
      m_d.y.push_back(q[1]);
      m_d.z.push_back(q[2]);
      m_d.t.push_back(q[3]);
    }
    m_driftlines->Fill();
  }
}

void Output::FillClusters(long event, const vector<ClusterInfo>& clusters) {
  if (!m_clusters) return;
  for (const auto& c : clusters) {
    m_c = {event, c.x, c.y, c.z, c.t, c.energy, c.kinetic, c.n};
    m_clusters->Fill();
  }
}

void Output::FillSignals(long event, Garfield::Sensor& sensor) {
  if (!m_cfg.signalEnable) return;
  m_file->cd();
  const double t0 = m_cfg.signalTStart;
  const double t1 = t0 + m_cfg.signalNSteps * m_cfg.signalTStep;
  for (const auto& e : m_cfg.electrodes) {
    const string name = "signal_" + e.label + "_evt" + to_string(event);
    TH1D h(name.c_str(), (e.label + ";t [ns];i [fC/ns]").c_str(),
           static_cast<int>(m_cfg.signalNSteps), t0, t1);
    for (size_t i = 0; i < m_cfg.signalNSteps; ++i) {
      h.SetBinContent(static_cast<int>(i) + 1, sensor.GetSignal(e.label, i));
    }
    h.Write();
  }
  sensor.ClearSignal();
}

void Output::Close() {
  if (!m_file) return;
  m_file->cd();
  if (m_hScanAll) {
    auto* h = static_cast<TH2D*>(m_hScanCollected->Clone("hTransparency"));
    h->SetTitle(("P(" + m_cfg.collectingElectrode + ");x_{0} [cm];y_{0} [cm]").c_str());
    h->Divide(m_hScanAll);
  }
  m_file->Write();
  m_file->Close();
  cout << "Output written to " << m_cfg.outputFile << "\n";
  m_file.reset();
}

}  // namespace driftsim
