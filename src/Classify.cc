// Classify.cc — end point classification and counting.
#include "Classify.hh"

#include <cmath>
#include <iomanip>
#include <iostream>

#include "Garfield/GarfieldConstants.hh"

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

int Classify(const SimConfig& cfg, DriftResult& r) {
  int code = kError;
  if (r.status == Garfield::StatusAttached) {
    code = kAttached;
  } else if (r.status == Garfield::StatusLeftDriftArea ||
             r.status == Garfield::StatusLeftDriftMedium ||
             r.status == Garfield::StatusHitPlane) {
    // An electrode can be a meshed conductor (-> LeftDriftMedium) or just a
    // boundary of the COMSOL model, e.g. the anode plate (-> LeftDriftArea,
    // because the field map ends there). Check the electrode planes for both
    // and take the closest one within tolerance.
    code = r.status == Garfield::StatusLeftDriftArea ? kLeftArea : kUnclassified;
    double best = 1.e30;
    for (size_t i = 0; i < cfg.electrodes.size(); ++i) {
      const auto& e = cfg.electrodes[i];
      if (isnan(e.z)) continue;
      const double d = abs(r.z1 - e.z);
      if (d < e.tol && d < best) {
        best = d;
        code = static_cast<int>(i);
      }
    }
  }
  r.electrode = code;
  return code;
}

string EndName(const SimConfig& cfg, int code) {
  if (code >= 0 && code < static_cast<int>(cfg.electrodes.size())) {
    return cfg.electrodes[code].label;
  }
  switch (code) {
    case kLeftArea: return "left area";
    case kAttached: return "attached";
    case kUnclassified: return "unclassified";
    default: return "error";
  }
}

EndCounter::EndCounter(const SimConfig& cfg)
    : m_cfg(cfg), m_electrode(cfg.electrodes.size(), 0.) {}

void EndCounter::Add(const DriftResult& r) {
  const double w = static_cast<double>(r.weight);
  m_total += w;
  if (r.electrode >= 0 && r.electrode < static_cast<int>(m_electrode.size())) {
    m_electrode[r.electrode] += w;
  } else if (r.electrode < 0 && r.electrode >= kError) {
    m_other[-r.electrode - 1] += w;
  }
}

double EndCounter::Count(int code) const {
  if (code >= 0) {
    return code < static_cast<int>(m_electrode.size()) ? m_electrode[code] : 0.;
  }
  return code >= kError ? m_other[-code - 1] : 0.;
}

void EndCounter::Print() const {
  cout << "---------------- end points ----------------\n";
  auto line = [&](int code) {
    const double n = Count(code);
    cout << "  " << setw(13) << left << EndName(m_cfg, code)
              << right << setw(12) << n << "   " << fixed
              << setprecision(2) << setw(6)
              << (m_total > 0. ? 100. * n / m_total : 0.) << " %\n"
              << defaultfloat;
  };
  for (size_t i = 0; i < m_electrode.size(); ++i) line(static_cast<int>(i));
  for (int c = kLeftArea; c >= kError; --c) line(c);
  cout << "  total (weighted): " << m_total << "\n"
            << "---------------------------------------------\n";
}

}  // namespace driftsim
