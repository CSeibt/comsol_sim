// Plotting.cc — field and drift-line plots (patterned after Examples/Comsol/gem.C).
#include "Plotting.hh"

#include <TCanvas.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>

#include "Chamber.hh"
#include "Garfield/ViewDrift.hh"
#include "Garfield/ViewFEMesh.hh"
#include "Garfield/ViewField.hh"

// Source files only (never in headers, where it would leak into every file
// that includes them, ROOT and Garfield included). Checked: no driftsim name
// clashes with a std name.
using namespace std;

namespace driftsim {

string PlotFileName(const SimConfig& cfg, const string& name) {
  filesystem::path p(cfg.outputFile);
  if (p.has_parent_path()) filesystem::create_directories(p.parent_path());
  p.replace_extension();
  return p.string() + "_" + name + ".pdf";
}

namespace {

struct Area {
  double xmin, ymin, zmin, xmax, ymax, zmax;
  double yMid() const { return 0.5 * (ymin + ymax); }
};

Area GetArea(Chamber& ch) {
  Area a{};
  ch.GetArea(a.xmin, a.ymin, a.zmin, a.xmax, a.ymax, a.zmax);
  return a;
}

/// Mesh of the xz plane through the area centre; materials coloured.
Garfield::ViewFEMesh* MakeMeshView(Chamber& ch, TCanvas* c, const Area& a) {
  // Leaked on purpose: the canvas keeps drawing objects owned by the view.
  auto* mesh = new Garfield::ViewFEMesh(&ch.Field());
  mesh->SetCanvas(c);
  mesh->SetArea(a.xmin, a.ymin, a.zmin, a.xmax, a.ymax, a.zmax);
  mesh->SetPlane(0, -1, 0, 0, a.yMid(), 0);  // xz plane, normal along -y
  mesh->SetFillMesh(true);
  // TODO: choose colours per material index once dielectrics.dat is known,
  //       e.g. mesh->SetColor(1, kGray) for the metal.
  mesh->EnableAxes();
  return mesh;
}

}  // namespace

void PlotField(Chamber& ch, const SimConfig& cfg) {
  const Area a = GetArea(ch);

  auto* field = new Garfield::ViewField(&ch.GetSensor());
  field->SetPlane(0, -1, 0, 0, a.yMid(), 0);
  field->SetArea(a.xmin, a.zmin, a.xmax, a.zmax);

  auto* cV = new TCanvas("cPotential", "potential", 700, 700);
  cV->SetLeftMargin(0.16);
  field->SetCanvas(cV);
  field->PlotContour("v");
  cV->SaveAs(PlotFileName(cfg, "potential").c_str());

  auto* cE = new TCanvas("cField", "|E|", 700, 700);
  cE->SetLeftMargin(0.16);
  cE->SetRightMargin(0.16);
  field->SetCanvas(cE);
  field->Plot("e", "colz");
  cE->SaveAs(PlotFileName(cfg, "efield").c_str());

  // |E| along z through the area centre: shows the drift and gap fields.
  auto* cP = new TCanvas("cProfile", "|E| along z", 700, 500);
  field->SetCanvas(cP);
  const double xc = 0.5 * (a.xmin + a.xmax);
  field->PlotProfile(xc, a.yMid(), a.zmin, xc, a.yMid(), a.zmax, "e", false);
  cP->SaveAs(PlotFileName(cfg, "efield_profile").c_str());

  auto* cM = new TCanvas("cMesh", "mesh", 700, 700);
  MakeMeshView(ch, cM, a)->Plot();
  cM->SaveAs(PlotFileName(cfg, "mesh").c_str());
}

void ReportFieldRange(Chamber& ch, size_t n) {
  const Area a = GetArea(ch);
  const double xc = 0.5 * (a.xmin + a.xmax);
  double emin = 1.e30, emax = 0.;
  size_t bad = 0;
  for (size_t i = 0; i <= n; ++i) {
    const double z = a.zmin + (a.zmax - a.zmin) * i / n;
    double ex = 0., ey = 0., ez = 0.;
    Garfield::Medium* m = nullptr;
    int status = 0;
    ch.GetSensor().ElectricField(xc, a.yMid(), z, ex, ey, ez, m, status);
    if (status != 0) {  // inside a conductor or outside the map
      ++bad;
      continue;
    }
    const double e = sqrt(ex * ex + ey * ey + ez * ez);
    emin = min(emin, e);
    emax = max(emax, e);
  }
  cout << "|E| along z at (x, y) = (" << xc << ", " << a.yMid() << "):  min "
            << emin << " V/cm, max " << emax << " V/cm  (" << bad << " of " << n + 1
            << " points not in gas)\n"
            << "-> the gas table (Gas.File) must cover this range, otherwise "
               "Garfield extrapolates.\n";
}

DriftPlot::DriftPlot(const SimConfig& cfg)
    : m_cfg(cfg), m_view(make_unique<Garfield::ViewDrift>()) {}

DriftPlot::~DriftPlot() = default;

void DriftPlot::Draw(Chamber& ch, const string& name) {
  const Area a = GetArea(ch);
  auto* c = new TCanvas(("c_" + name).c_str(), name.c_str(), 800, 800);
  auto* mesh = MakeMeshView(ch, c, a);
  mesh->Plot();
  // Overlay the drift lines on the mesh, using its plane and area.
  m_view->SetCanvas(mesh->GetCanvas());
  m_view->MatchView(*mesh);
  m_view->Plot(true, false);
  c->SaveAs(PlotFileName(m_cfg, name).c_str());
}

}  // namespace driftsim
