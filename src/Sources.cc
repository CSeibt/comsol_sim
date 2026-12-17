// Sources.cc — start points for the drift.
#include "Sources.hh"

#include <cmath>
#include <iostream>

#include "Garfield/Random.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/TrackSrim.hh"
#include "Garfield/ViewDrift.hh"

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

vector<StartPoint> PointSource(const SimConfig& cfg) {
  StartPoint p;
  p.x = cfg.point[0];
  p.y = cfg.point[1];
  p.z = cfg.point[2];
  return vector<StartPoint>(cfg.nElectrons, p);
}

vector<StartPoint> GaussianCloud(const SimConfig& cfg) {
  vector<StartPoint> pts(cfg.nElectrons);
  for (auto& p : pts) {
    p.x = Garfield::RndmGaussian(cfg.point[0], cfg.cloudSigma[0]);
    p.y = Garfield::RndmGaussian(cfg.point[1], cfg.cloudSigma[1]);
    p.z = Garfield::RndmGaussian(cfg.point[2], cfg.cloudSigma[2]);
  }
  return pts;
}

vector<StartPoint> ScanGrid(const SimConfig& cfg) {
  // Bin centres of an nx x ny grid, so the points match the TH2D of the output.
  const auto nx = static_cast<size_t>(cfg.scanX[2]);
  const auto ny = static_cast<size_t>(cfg.scanY[2]);
  const double dx = (cfg.scanX[1] - cfg.scanX[0]) / nx;
  const double dy = (cfg.scanY[1] - cfg.scanY[0]) / ny;
  vector<StartPoint> pts;
  pts.reserve(nx * ny * cfg.scanRepeats);
  for (size_t i = 0; i < nx; ++i) {
    for (size_t j = 0; j < ny; ++j) {
      StartPoint p;
      p.x = cfg.scanX[0] + (i + 0.5) * dx;
      p.y = cfg.scanY[0] + (j + 0.5) * dy;
      p.z = cfg.scanZ;
      for (size_t k = 0; k < cfg.scanRepeats; ++k) pts.push_back(p);
    }
  }
  return pts;
}

// -----------------------------------------------------------------------------

AlphaSource::AlphaSource(const SimConfig& cfg, Garfield::Sensor& sensor)
    : m_cfg(cfg), m_track(make_unique<Garfield::TrackSrim>(&sensor)) {}

AlphaSource::~AlphaSource() = default;

bool AlphaSource::Init() {
  const string file = m_cfg.inputPath(m_cfg.srimFile);
  if (!m_track->ReadFile(file)) {
    cerr << "AlphaSource: could not read SRIM table " << file << "\n";
    return false;
  }
  m_track->SetKineticEnergy(m_cfg.alphaEnergy);
  m_track->SetTargetClusterSize(m_cfg.alphaClusterSize);
  if (!isnan(m_cfg.workFunction)) m_track->SetWorkFunction(m_cfg.workFunction);
  if (!isnan(m_cfg.fanoFactor)) m_track->SetFanoFactor(m_cfg.fanoFactor);
  m_track->Print();
  return true;
}

void AlphaSource::EnablePlotting(Garfield::ViewDrift* view) {
  m_track->EnablePlotting(view);
}

void AlphaSource::DisablePlotting() { m_track->DisablePlotting(); }

vector<StartPoint> AlphaSource::NewEvent(vector<ClusterInfo>& clusters) {
  clusters.clear();
  double dx = m_cfg.alphaDir[0], dy = m_cfg.alphaDir[1], dz = m_cfg.alphaDir[2];
  if (m_cfg.alphaIsotropic) Garfield::RndmDirection(dx, dy, dz);

  const auto& p = m_cfg.alphaPos;
  if (!m_track->NewTrack(p[0], p[1], p[2], 0., dx, dy, dz)) {
    cerr << "AlphaSource: track generation failed.\n";
    return {};
  }
  vector<StartPoint> pts;
  for (const auto& c : m_track->GetClusters()) {
    clusters.push_back({c.x, c.y, c.z, c.t, c.n, c.energy, c.kinetic});
    // One weighted electron per cluster. For studies of the cloud spread,
    // replace this by c.n unweighted electrons (slow!), see docs/FRAMEWORK.md.
    StartPoint s;
    s.x = c.x;
    s.y = c.y;
    s.z = c.z;
    s.t = c.t;
    s.weight = static_cast<size_t>(max(c.n, 1));
    pts.push_back(s);
  }
  return pts;
}

}  // namespace driftsim
