// Transport.cc — wraps DriftLineRKF / AvalancheMC / AvalancheMicroscopic.
#include "Transport.hh"

#include <iostream>
#include <stdexcept>

#include "Garfield/AvalancheMC.hh"
#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/DriftLineRKF.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/ViewDrift.hh"

namespace driftsim {

namespace {

Transport::Engine ParseEngine(const std::string& s) {
  if (s == "RKF") return Transport::Engine::RKF;
  if (s == "MC") return Transport::Engine::MC;
  if (s == "Microscopic") return Transport::Engine::Microscopic;
  throw std::runtime_error("Unknown Transport.Engine '" + s + "'");
}

/// Copy start/end (and optionally the full path) of a Garfield particle.
template <class Particle>
void FillFromPath(const Particle& p, bool storePath, DriftResult& r) {
  if (p.path.empty()) return;
  const auto& a = p.path.front();
  const auto& b = p.path.back();
  r.x0 = a.x; r.y0 = a.y; r.z0 = a.z; r.t0 = a.t;
  r.x1 = b.x; r.y1 = b.y; r.z1 = b.z; r.t1 = b.t;
  r.status = p.status;
  if (storePath) {
    for (const auto& q : p.path) r.path.push_back({q.x, q.y, q.z, q.t});
  }
}

}  // namespace

Transport::Transport(const SimConfig& cfg, Garfield::Sensor& sensor)
    : m_cfg(cfg), m_engine(ParseEngine(cfg.engine)) {
  switch (m_engine) {
    case Engine::RKF:
      m_rkf = std::make_unique<Garfield::DriftLineRKF>(&sensor);
      m_rkf->EnableAvalanche(false);  // ionization chamber: no gain
      if (cfg.signalEnable) m_rkf->EnableSignalCalculation();
      break;
    case Engine::MC:
      m_mc = std::make_unique<Garfield::AvalancheMC>(&sensor);
      m_mc->SetDistanceSteps(cfg.mcDistanceStep);
      m_mc->EnableAttachment(cfg.enableAttachment);
      m_mc->EnableMultiplication(false);
      m_mc->EnableDriftLines(cfg.storeDriftLines);
      if (cfg.signalEnable) m_mc->EnableSignalCalculation();
      // TODO: for large clouds, use AddElectron(...) for all electrons plus
      // ResumeAvalanche() with EnableMultithreading(cfg.threads).
      break;
    case Engine::Microscopic:
      m_micro = std::make_unique<Garfield::AvalancheMicroscopic>(&sensor);
      m_micro->EnableDriftLines(cfg.storeDriftLines);
      m_micro->EnablePathLengthComputation();
      if (cfg.signalEnable) m_micro->EnableSignalCalculation();
      break;
  }
  if (cfg.signalEnable && cfg.signalIons) {
    m_ionDrift = std::make_unique<Garfield::DriftLineRKF>(&sensor);
    m_ionDrift->EnableAvalanche(false);
    m_ionDrift->EnableSignalCalculation();
  }
}

Transport::~Transport() = default;

std::string Transport::EngineName() const { return m_cfg.engine; }

void Transport::EnablePlotting(Garfield::ViewDrift* view) {
  if (m_rkf) m_rkf->EnablePlotting(view);
  if (m_mc) m_mc->EnablePlotting(view);
  // Plot every 10th collision only; full collision paths are very large.
  if (m_micro) m_micro->EnablePlotting(view, 10);
}

void Transport::DisablePlotting() {
  if (m_rkf) m_rkf->DisablePlotting();
  if (m_mc) m_mc->DisablePlotting();
  if (m_micro) m_micro->DisablePlotting();
}

DriftResult Transport::DriftElectron(double x, double y, double z, double t,
                                     std::size_t w) {
  DriftResult r;
  r.x0 = x; r.y0 = y; r.z0 = z; r.t0 = t;
  r.weight = w;

  switch (m_engine) {
    case Engine::RKF: {
      // RKF has no weight argument; scale the induced signal instead.
      m_rkf->SetElectronSignalScalingFactor(static_cast<double>(w));
      r.ok = m_rkf->DriftElectron(x, y, z, t);
      m_rkf->GetEndPoint(r.x1, r.y1, r.z1, r.t1, r.status);
      r.pathLength = m_rkf->GetPathLength();
      if (m_cfg.storeDriftLines) {
        const std::size_t n = m_rkf->GetNumberOfDriftLinePoints();
        for (std::size_t i = 0; i < n; ++i) {
          std::array<double, 4> q{};
          m_rkf->GetDriftLinePoint(i, q[0], q[1], q[2], q[3]);
          r.path.push_back(q);
        }
      }
      break;
    }
    case Engine::MC: {
      r.ok = m_mc->DriftElectron(x, y, z, t, w);
      const auto& el = m_mc->GetElectrons();
      if (!el.empty()) FillFromPath(el.front(), m_cfg.storeDriftLines, r);
      break;
    }
    case Engine::Microscopic: {
      // Initial energy ~0.1 eV, random direction; secondaries are not followed.
      r.ok = m_micro->DriftElectron(x, y, z, t, m_cfg.microInitialEnergy,
                                    0., 0., 0., w);
      const auto& el = m_micro->GetElectrons();
      if (!el.empty()) {
        FillFromPath(el.front(), m_cfg.storeDriftLines, r);
        r.pathLength = el.front().pathLength;
      }
      break;
    }
  }
  return r;
}

bool Transport::DriftIon(double x, double y, double z, double t, std::size_t w) {
  if (!m_ionDrift) return false;
  m_ionDrift->SetIonSignalScalingFactor(static_cast<double>(w));
  return m_ionDrift->DriftIon(x, y, z, t);
}

}  // namespace driftsim
