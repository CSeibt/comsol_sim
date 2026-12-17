// main.cpp — driftsim: electron drift in the AlphaChamber (anode + 2 grids).
//
// Usage
//   driftsim <mode> [-c config] [-b] [--gas-file PATH] [--force] [--set Key=Value ...]
//
// Modes
//   check   print the config and list missing input files / values (no Garfield run)
//   gas     only create the gas table (Gas.File or --gas-file) from the Gas.* keys
//   field   load the field map, print ranges, plot V, |E|, mesh       -> needs comsol_data/*
//   single  drift Source.NElectrons electrons from Source.Point         -> + gas table
//   cloud   Gaussian cloud around Source.Point (Cloud.Sigma)
//   scan    grid of start points (Scan.*) -> transparency map P(collecting electrode)
//   alpha   alpha tracks from a SRIM table (Alpha.*), Run.NEvents events
//
// Options
//   -c FILE        config file (default: <project>/config/chamber.cfg)
//   -b             batch mode: no canvases on screen, PDFs are still written
//   --set K=V      override a config key, may be repeated
//   --gas-file P   gas table to use (relative to the working directory); replaces
//                  Gas.File. If it does not exist it is created first (Magboltz,
//                  minutes) from Gas.Composition, Gas.Pressure, Gas.Field*, ...
//   --force        recompute the gas table even if the file exists (overwrites it)
//
// Input files (paths set in the config; see comsol_data/README.md):
//   comsol_data/mesh.mphtxt, dielectrics.dat, potential.txt   field map (all modes)
//   comsol_data/wp_<label>.txt                                 weighting potentials (signals)
//   gas_data/<gas>.gas                                         Magboltz gas table
//                                                              (created if missing)
//   gas_data/<srim>.txt                                        SRIM table (alpha mode)
#include <TApplication.h>
#include <TROOT.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Chamber.hh"
#include "Classify.hh"
#include "Config.hh"
#include "CreateGasFile.hh"
#include "Garfield/Random.hh"
#include "Garfield/Sensor.hh"
#include "Output.hh"
#include "Plotting.hh"
#include "Sources.hh"
#include "Transport.hh"

using namespace driftsim;

namespace {

const std::vector<std::string> kModes = {"check", "gas",  "field", "single",
                                         "cloud", "scan", "alpha"};

void Usage() {
  std::cout << "Usage: driftsim <mode> [-c config] [-b] [--gas-file PATH] [--force]\n"
               "                [--set Key=Value ...]\n"
               "Modes: check | gas | field | single | cloud | scan | alpha\n"
               "  gas          only create the gas table, no simulation\n"
               "  --gas-file   gas table to use; created first if it does not exist\n"
               "  --force      recompute the gas table even if it exists\n"
               "Default config: " DRIFTSIM_PROJECT_DIR "/config/chamber.cfg\n";
}

/// Print the problems; returns true if one of them is fatal.
bool ReportIssues(const std::vector<InputIssue>& issues) {
  bool fatal = false;
  for (const auto& i : issues) {
    std::cout << (i.fatal ? "  [MISSING] " : "  [note]    ") << i.what << "\n";
    fatal |= i.fatal;
  }
  if (issues.empty()) std::cout << "  all inputs present.\n";
  return fatal;
}

/// Drift a list of start points as one event; fills output and counters.
void DriftEvent(long event, const std::vector<StartPoint>& pts, Transport& tr,
                Chamber& ch, const SimConfig& cfg, Output& out, EndCounter& count) {
  // Classify one result and store it (shared by both paths below).
  auto record = [&](long id, DriftResult& r) {
    Classify(cfg, r);
    count.Add(r);
    out.FillElectron(event, id, r);
  };

  if (tr.UsesBatches()) {
    // Multithreaded (MC/Microscopic, Transport.Threads != 1): Garfield drifts
    // all electrons at once. The result order differs from `pts`, so `id` is
    // just a running number; x0..t0 in each result give the true start.
    std::cout << "  event " << event << ": drifting " << pts.size()
              << " electrons on " << (cfg.threads == 0 ? std::string("all")
                                                       : std::to_string(cfg.threads))
              << " threads\n";
    auto results = tr.DriftElectrons(pts);
    for (std::size_t i = 0; i < results.size(); ++i) record(static_cast<long>(i), results[i]);
  } else {
    // One by one, with a progress line every 10 %.
    const std::size_t step = std::max<std::size_t>(1, pts.size() / 10);
    for (std::size_t i = 0; i < pts.size(); ++i) {
      const auto& p = pts[i];
      DriftResult r = tr.DriftElectron(p.x, p.y, p.z, p.t, p.weight);
      record(static_cast<long>(i), r);
      if ((i + 1) % step == 0) {
        std::cout << "  event " << event << ": " << i + 1 << "/" << pts.size() << "\r"
                  << std::flush;
      }
    }
    std::cout << "\n";
  }

  // Ions from the same ionisation points (slow; only for signals). They
  // start at the input points, so they do not depend on the result order.
  if (cfg.signalEnable && cfg.signalIons) {
    for (const auto& p : pts) tr.DriftIon(p.x, p.y, p.z, p.t, p.weight);
  }
  out.FillSignals(event, ch.GetSensor());
}

/// Run one mode. `forceGas`: recompute the gas table even if it exists.
int Run(const std::string& mode, SimConfig& cfg, bool forceGas) {
  // ---- 1. inputs -----------------------------------------------------------
  std::cout << "Checking inputs for mode '" << mode << "':\n";
  const bool fatal = ReportIssues(CheckInputs(cfg, mode));
  if (mode == "check") return fatal ? 1 : 0;
  if (fatal) {
    std::cerr << "Missing inputs, stopping. Run 'driftsim check' for an overview.\n";
    return 1;
  }

  // ---- gas table: use the existing file or create it (CreateGasFile.hh) -----
  // Mode "gas" stops here; all other modes need the table for the chamber.
  if (!EnsureGasFile(cfg, forceGas)) return 1;
  if (mode == "gas") return 0;

  if (cfg.seed != 0) Garfield::Random::SetSeed(cfg.seed);

  // ---- 2. detector ---------------------------------------------------------
  Chamber chamber(cfg);
  if (!chamber.Build()) return 1;
  ReportFieldRange(chamber);

  if (mode == "field") {
    if (cfg.plot) PlotField(chamber, cfg);
    return 0;
  }

  // ---- 3. sources ------------------------------------------------------------
  Transport transport(cfg, chamber.GetSensor());
  Output out(cfg, mode);
  if (!out.Open()) return 1;
  EndCounter count(cfg);
  std::cout << "Transport engine: " << transport.EngineName() << "\n";

  // Drawing thousands of drift lines is slow and unreadable: plot small runs only.
  constexpr std::size_t kMaxPlotted = 500;
  std::unique_ptr<DriftPlot> plot;
  bool plotted = false;
  auto maybePlot = [&](std::size_t n) {
    if (!cfg.plot || n > kMaxPlotted) return;
    plot = std::make_unique<DriftPlot>(cfg);
    transport.EnablePlotting(plot->View());
  };

  if (mode == "single" || mode == "cloud" || mode == "scan") {
    const auto pts = mode == "single"  ? PointSource(cfg)
                     : mode == "cloud" ? GaussianCloud(cfg)
                                       : ScanGrid(cfg);
    maybePlot(pts.size());
    DriftEvent(0, pts, transport, chamber, cfg, out, count);
  } else if (mode == "alpha") {
    AlphaSource alpha(cfg, chamber.GetSensor());
    if (!alpha.Init()) return 1;
    std::vector<ClusterInfo> clusters;
    for (std::size_t ev = 0; ev < cfg.nEvents; ++ev) {
      const auto pts = alpha.NewEvent(clusters);
      if (ev == 0) {  // draw the first track only
        maybePlot(pts.size());
        if (plot) alpha.EnablePlotting(plot->View());
      }
      out.FillClusters(static_cast<long>(ev), clusters);
      DriftEvent(static_cast<long>(ev), pts, transport, chamber, cfg, out, count);
      if (ev == 0 && plot) {
        plot->Draw(chamber, "driftlines");
        // Later events are not plotted. Keep `plot` alive: the canvas still
        // shows its drift lines, and the drift classes must not point to it.
        transport.DisablePlotting();
        alpha.DisablePlotting();
        plotted = true;
      }
    }
  }

  if (plot && !plotted) plot->Draw(chamber, "driftlines");
  transport.DisablePlotting();
  count.Print();
  out.Close();
  return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 2 || !std::strcmp(argv[1], "-h") || !std::strcmp(argv[1], "--help")) {
    Usage();
    return argc < 2 ? 1 : 0;
  }
  const std::string mode = argv[1];
  if (std::find(kModes.begin(), kModes.end(), mode) == kModes.end()) {
    std::cerr << "Unknown mode '" << mode << "'.\n";
    Usage();
    return 1;
  }

  std::string cfgFile = DRIFTSIM_PROJECT_DIR "/config/chamber.cfg";
  std::vector<std::string> overrides;
  bool batch = false;
  bool forceGas = false;
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "-c" && i + 1 < argc) {
      cfgFile = argv[++i];
    } else if (a == "--set" && i + 1 < argc) {
      overrides.emplace_back(argv[++i]);
    } else if (a == "--gas-file" && i + 1 < argc) {
      // Paths on the command line are relative to the working directory, so
      // make it absolute before it replaces Gas.File (which is relative to
      // the project). As an override it is also recorded in the output file.
      const auto path = std::filesystem::absolute(argv[++i]).lexically_normal();
      overrides.push_back("Gas.File=" + path.string());
    } else if (a == "--force") {
      forceGas = true;
    } else if (a == "-b") {
      batch = true;
    } else {
      std::cerr << "Unknown argument '" << a << "'.\n";
      Usage();
      return 1;
    }
  }

  SimConfig cfg;
  try {
    cfg = LoadConfig(cfgFile, overrides);
  } catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
  }
  cfg.batch = batch;
  PrintConfig(cfg);

  // Interactive canvases need a TApplication; in batch mode only PDFs are written.
  std::unique_ptr<TApplication> app;
  const bool interactive = !batch && cfg.plot && mode != "check" && mode != "gas";
  if (interactive) {
    int fakeArgc = 1;
    app = std::make_unique<TApplication>("driftsim", &fakeArgc, argv);
  } else {
    gROOT->SetBatch(true);
  }

  int rc = 1;
  try {
    rc = Run(mode, cfg, forceGas);
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    rc = 1;
  }

  if (interactive && rc == 0) {
    std::cout << "Close the ROOT window (File > Quit ROOT) to exit.\n";
    app->Run(kTRUE);
  }
  return rc;
}
