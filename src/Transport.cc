// Transport.cc — wraps DriftLineRKF / AvalancheMC / AvalancheMicroscopic.
#include "Transport.hh"

#include <algorithm>
#include <iostream>
#include <stdexcept>

#include "Garfield/AvalancheMC.hh"
#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/DriftLineRKF.hh"
#include "Garfield/GarfieldConstants.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/ViewDrift.hh"

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

namespace {

Transport::Engine ParseEngine(const string& s) {
  if (s == "RKF") return Transport::Engine::RKF;
  if (s == "MC") return Transport::Engine::MC;
  if (s == "Microscopic") return Transport::Engine::Microscopic;
  throw runtime_error("Unknown Transport.Engine '" + s + "'");
}

/// Electrons handed to Garfield per batch in the multithreaded path. Bounds
/// the memory of the result lists and gives a progress message per batch.
constexpr size_t kBatchSize = 10000;

/// Copy start/end (and optionally the full path) of a Garfield particle.
/// Garfield stores the start point as path.front() and the end point as
/// path.back(), also when full drift lines are not stored.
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

/// Convert one Garfield end point of a batch into a DriftResult.
/// The per-call return value of Garfield is not available per electron, so
/// `ok` is derived from the status (abandoned / too many steps = failed).
template <class Particle>
DriftResult FromBatch(const Particle& p, bool storePath) {
  DriftResult r;
  FillFromPath(p, storePath, r);
  r.weight = p.weight;
  r.ok = !Garfield::TransportFailed(p.status);
  return r;
}

}  // namespace

Transport::Transport(const SimConfig& cfg, Garfield::Sensor& sensor)
    : m_cfg(cfg), m_engine(ParseEngine(cfg.engine)) {
  switch (m_engine) {
    case Engine::RKF:
      m_rkf = make_unique<Garfield::DriftLineRKF>(&sensor);
      m_rkf->EnableAvalanche(false);  // ionization chamber: no gain
      if (cfg.signalEnable) m_rkf->EnableSignalCalculation();
      break;
    case Engine::MC:
      m_mc = make_unique<Garfield::AvalancheMC>(&sensor);
      m_mc->SetDistanceSteps(cfg.mcDistanceStep);
      m_mc->EnableAttachment(cfg.enableAttachment);
      m_mc->EnableMultiplication(false);
      m_mc->EnableDriftLines(cfg.storeDriftLines);
      if (cfg.signalEnable) m_mc->EnableSignalCalculation();
      break;
    case Engine::Microscopic:
      m_micro = make_unique<Garfield::AvalancheMicroscopic>(&sensor);
      m_micro->EnableDriftLines(cfg.storeDriftLines);
      m_micro->EnablePathLengthComputation();
      if (cfg.signalEnable) m_micro->EnableSignalCalculation();
      break;
  }

  // Multithreading: Threads = 0 means "all cores" (Garfield's automatic
  // choice), n > 1 means n threads, 1 means the one-by-one path.
  // Garfield distributes a batch of electrons over its own worker threads
  // and gives each thread its own random-number stream.
  if (cfg.threads != 1 && m_engine != Engine::RKF) {
    m_batch = true;
    if (m_mc) m_mc->EnableMultithreading(cfg.threads);
    if (m_micro) m_micro->EnableMultithreading(cfg.threads, false);
  }
  if (cfg.signalEnable && cfg.signalIons) {
    m_ionDrift = make_unique<Garfield::DriftLineRKF>(&sensor);
    m_ionDrift->EnableAvalanche(false);
    m_ionDrift->EnableSignalCalculation();
  }
}

Transport::~Transport() = default;

string Transport::EngineName() const { return m_cfg.engine; }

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
                                     size_t w) {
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
        const size_t n = m_rkf->GetNumberOfDriftLinePoints();
        for (size_t i = 0; i < n; ++i) {
          array<double, 4> q{};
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

vector<DriftResult> Transport::DriftElectrons(const vector<StartPoint>& pts) {
  vector<DriftResult> out;
  out.reserve(pts.size());

  // One-by-one path: RKF, or Transport.Threads = 1.
  if (!m_batch) {
    for (const auto& p : pts) out.push_back(DriftElectron(p.x, p.y, p.z, p.t, p.weight));
    return out;
  }

  // Batch path: split into chunks of kBatchSize, each run on all threads.
  for (size_t begin = 0; begin < pts.size(); begin += kBatchSize) {
    const size_t end = min(pts.size(), begin + kBatchSize);
    DriftBatch(pts, begin, end, out);
    if (pts.size() > kBatchSize) {
      cout << "  drifted " << end << "/" << pts.size() << " electrons\n";
    }
  }
  return out;
}

void Transport::DriftBatch(const vector<StartPoint>& pts, size_t begin,
                           size_t end, vector<DriftResult>& out) {
  // Note: the Resume* calls clear Garfield's result lists at their start, so
  // ClearParticles() only removes leftovers from earlier calls; the start
  // points added here are the only "alive" particles that get transported.
  if (m_mc) {
    m_mc->ClearParticles();
    for (size_t i = begin; i < end; ++i) {
      const auto& p = pts[i];
      m_mc->AddElectron(p.x, p.y, p.z, p.t, p.weight);
    }
    // Electrons only (no holes/ions); multiplication is off, so this is a
    // plain drift with diffusion and attachment.
    m_mc->ResumeAvalanche(true, false);
    for (const auto& e : m_mc->GetElectrons()) {
      out.push_back(FromBatch(e, m_cfg.storeDriftLines));
    }
  } else if (m_micro) {
    m_micro->ClearParticles();
    for (size_t i = begin; i < end; ++i) {
      const auto& p = pts[i];
      // Same start as DriftElectron(): small energy, random direction.
      m_micro->AddElectron(p.x, p.y, p.z, p.t, m_cfg.microInitialEnergy, 0., 0., 0.,
                           p.weight);
    }
    // ResumeDrifting = drift without following secondary electrons,
    // the batch equivalent of DriftElectron().
    m_micro->ResumeDrifting();
    for (const auto& e : m_micro->GetElectrons()) {
      DriftResult r = FromBatch(e, m_cfg.storeDriftLines);
      r.pathLength = e.pathLength;
      out.push_back(move(r));
    }
  }
}

bool Transport::DriftIon(double x, double y, double z, double t, size_t w) {
  if (!m_ionDrift) return false;
  m_ionDrift->SetIonSignalScalingFactor(static_cast<double>(w));
  return m_ionDrift->DriftIon(x, y, z, t);
}

}  // namespace driftsim
