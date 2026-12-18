// plotGas.cpp — ROOT macro: show the transport parameters of a Magboltz gas table.
//
// Shows (on screen only, nothing is saved), as a function of the E-field:
//   1. electron drift velocity
//   2. electron diffusion coefficients (longitudinal and transverse)
//   3. Townsend coefficient (gain; should be ~0 in an ionization chamber)
//   4. attachment coefficient (electron loss on the way to the anode)
// plus the ion drift velocity if an ion mobility file is given.
//
// CMake copies this file into the build folder (../build/comsol_sim/), so it
// can be run from there or from comsol_sim/. Needs the Garfield environment:
//   source /home/chris/garfield/garfield-install/share/Garfield/setupGarfield.sh
//
// Usage
//   root -l plotGas.cpp                                   the hard-coded gas table (*)
//   root -l 'plotGas.cpp("gas_data/ar_93_co2_7.gas")'     a given table
//   root -l 'plotGas.cpp("", "IonMobility_Ar+_Ar.txt")'   also the ion drift velocity
// Relative paths are resolved against comsol_sim/ (like the config does).
// (*) Gas.File from config/chamber.cfg if it is set there, otherwise kFile from
//     the GAS SETTINGS block in include/CreateGasFile.hh (same rule as driftsim).

// Garfield headers and library. $GARFIELD_INSTALL is set by setupGarfield.sh;
// the library is found through LD_LIBRARY_PATH (set by the same script).
R__ADD_INCLUDE_PATH($GARFIELD_INSTALL/include)
R__LOAD_LIBRARY(libGarfield)

#include <TCanvas.h>
#include <TEnv.h>
#include <TROOT.h>
#include <TString.h>
#include <TSystem.h>

#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/ViewMedium.hh"

using namespace std;

namespace plotgas {

// Project directory (comsol_sim/). CMake writes the real path into the copy in
// the build folder; in the source copy the placeholder stays, and the macro's
// own folder is used instead (which then is comsol_sim/ itself).
string ProjectDir() {
  const string configured = "@DRIFTSIM_PROJECT_DIR@";
  if (configured.find('@') == string::npos) return configured;
  return gSystem->GetDirName(__FILE__).Data();
}

// Resolve a path like the framework does: absolute paths stay, relative ones
// are taken relative to the project directory.
string Resolve(const string& path) {
  if (path.empty() || gSystem->IsAbsoluteFileName(path.c_str())) return path;
  return ProjectDir() + "/" + path;
}

// Gas table named in config/chamber.cfg (key Gas.File), or "" if the config
// cannot be read or the key is empty.
string GasFileFromConfig() {
  const string cfg = ProjectDir() + "/config/chamber.cfg";
  if (gSystem->AccessPathName(cfg.c_str())) return "";  // true = not found
  TEnv env;
  env.ReadFile(cfg.c_str(), kEnvLocal);
  TString file = env.GetValue("Gas.File", "");
  return file.Strip(TString::kBoth).Data();
}

// Hard-coded gas table: the value of gasdefaults::kFile in
// include/CreateGasFile.hh, or "" if it cannot be found. Read from the header
// text (not #included), so the macro needs no include path of the project and
// always matches the header as it is now, even before a rebuild.
string GasFileFromHeader() {
  ifstream in(ProjectDir() + "/include/CreateGasFile.hh");
  if (!in) return "";
  ostringstream text;
  text << in.rdbuf();
  // Matches e.g.:  inline constexpr const char* kFile = "gas_data/x.gas";
  const regex re(R"re(kFile\s*=\s*"([^"]*)")re");  // custom delimiter: the pattern contains )"
  smatch m;
  const string s = text.str();
  return regex_search(s, m, re) ? m[1].str() : "";
}

}  // namespace plotgas

// Entry point (same name as the file, so "root plotGas.cpp" runs it).
//   gasFile:     gas table; "" = Gas.File from config/chamber.cfg, if set
//                there, else the hard-coded kFile (CreateGasFile.hh)
//   ionMobility: ion mobility file from the Garfield data folder; "" = none
void plotGas(const char* gasFile = "", const char* ionMobility = "") {
  // --- which gas table --------------------------------------------------------
  string file = gasFile;
  if (file.empty()) file = plotgas::GasFileFromConfig();
  if (file.empty()) file = plotgas::GasFileFromHeader();
  if (file.empty()) {
    cerr << "plotGas: no gas file given, none in config/chamber.cfg and no kFile "
            "found in include/CreateGasFile.hh.\n";
    return;
  }
  file = plotgas::Resolve(file);

  // --- load it ----------------------------------------------------------------
  // Static: the views below keep a pointer to the medium, and the canvases stay
  // open after this function returns, so the medium must outlive it.
  static Garfield::MediumMagboltz gas;
  // Check first: Garfield throws (and ROOT aborts) when the file is missing.
  if (gSystem->AccessPathName(file.c_str()) || !gas.LoadGasFile(file)) {
    cerr << "plotGas: cannot read " << file
         << " (create it with: driftsim gas).\n";
    return;
  }
  const bool ions = ionMobility && *ionMobility;
  if (ions && !gas.LoadIonMobility(ionMobility)) {
    cerr << "plotGas: cannot load ion mobility " << ionMobility << ".\n";
  }
  // Short summary of the table. (PrintGas() would also list the ~200
  // Magboltz excitation levels stored in the file.)
  const auto grid = gas.GetFieldGrid();  // [0] = E-fields [V/cm]
  const auto& ef = grid[0];
  cout << "\nplotGas: " << file << "\n"
       << "  gas          " << gas.GetName() << "\n"
       << "  pressure     " << gas.GetPressure() << " Torr\n"
       << "  temperature  " << gas.GetTemperature() << " K\n";
  if (!ef.empty()) {
    cout << "  field grid   " << ef.front() << " - " << ef.back() << " V/cm, "
         << ef.size() << " points\n";
  }
  cout << endl;

  // --- plot ---------------------------------------------------------------------
  // One canvas with the four electron parameters. Each pad gets its own view,
  // because a view draws into the pad that was set last.
  const TString title = TString::Format("Gas table: %s", gSystem->BaseName(file.c_str()));
  auto* c = new TCanvas("cGas", title, 1200, 900);
  c->Divide(2, 2);

  static Garfield::ViewMedium vVel, vDiff, vTown, vAtt;
  Garfield::ViewMedium* views[] = {&vVel, &vDiff, &vTown, &vAtt};
  for (int i = 0; i < 4; ++i) {
    views[i]->SetMedium(&gas);
    views[i]->SetCanvas(static_cast<TPad*>(c->cd(i + 1)));
    gPad->SetLogx();  // the tables are usually on a log field grid
  }
  vVel.PlotElectronVelocity();
  vDiff.PlotElectronDiffusion();
  vTown.PlotElectronTownsend();
  vAtt.PlotElectronAttachment();
  c->Update();

  // Ion drift velocity in its own canvas, only if a mobility file was loaded.
  if (ions) {
    auto* cIon = new TCanvas("cIon", "Ion drift velocity", 700, 500);
    static Garfield::ViewMedium vIon;
    vIon.SetMedium(&gas);
    vIon.SetCanvas(cIon);
    gPad->SetLogx();
    vIon.PlotIonVelocity();
    cIon->Update();
  }
}
