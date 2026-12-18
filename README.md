# comsol_sim — driftsim

The main simulation project: electron drift in the AlphaChamber (anode plate + two
grids) with Garfield++, using the field map computed in COMSOL. It is one CMake
project with one executable, `driftsim`, which runs in several modes. The design
is in [../docs/FRAMEWORK.md](../docs/FRAMEWORK.md).

**Status:** the framework builds and runs. **Its inputs are empty**: COMSOL
exports, gas table, electrode positions and start points still have to be added.
`driftsim check` lists what is missing.

## Layout

```
comsol_sim/
├── CMakeLists.txt        builds library driftsim_core + executable driftsim
├── main.cpp              entry point: argument parsing and the modes
├── plotGas.cpp           ROOT macro: show a gas table (copied into the build folder)
├── include/              headers (namespace driftsim)
│   ├── Config.hh         config file -> SimConfig, input checks
│   ├── Chamber.hh        ComponentComsol + MediumMagboltz + Sensor + electrodes
│   ├── CreateGasFile.hh  hard-coded gas settings; creates a missing gas table
│   ├── Sources.hh        start points: point, Gaussian cloud, scan grid, SRIM alpha track
│   ├── Transport.hh      one interface for DriftLineRKF / AvalancheMC / AvalancheMicroscopic
│   ├── Classify.hh       end point -> anode / grid1 / grid2 / left area / attached
│   ├── Output.hh         ROOT trees and histograms
│   └── Plotting.hh       field, mesh and drift-line PDFs
├── src/                  implementation of the headers
├── config/chamber.cfg    all settings except the gas; documented line by line
├── config/chamber_legacy.cfg  old config that still sets the gas (Gas.* keys)
├── comsol_data/          INPUT: COMSOL exports          (see comsol_data/README.md)
└── gas_data/             INPUT: gas table, SRIM table   (see gas_data/README.md)
```

## Input files

| File | Folder | Config key | Needed for |
|---|---|---|---|
| `mesh.mphtxt` | `comsol_data/` | `Field.Mesh` | all modes |
| `dielectrics.dat` | `comsol_data/` | `Field.Dielectrics` | all modes |
| `potential.txt` | `comsol_data/` | `Field.Potential` | all modes |
| `wp_anode.txt`, `wp_grid1.txt`, `wp_grid2.txt` | `comsol_data/` | `Electrode.<label>.WeightingPotential` | signals (`Signal.Enable`) |
| `ar_95_ch4_5.gas` | `gas_data/` | `kFile` in CreateGasFile.hh, or `--gas-file` | all drift modes; **created automatically if missing** |
| SRIM table | `gas_data/` | `Alpha.SrimFile` | `alpha` |

These **values** in `config/chamber.cfg` are also still empty (marked `TODO`):
`Electrode.<label>.Z` (plane positions), `Source.Point`, `Scan.X/Y/Z`, `Alpha.Position`.

## Build

```bash
source /home/chris/garfield/garfield-install/share/Garfield/setupGarfield.sh
cd comsol_sim
cmake --preset default            # configures into ../build/comsol_sim
cmake --build --preset default
```

The build folder lives **outside** `comsol_sim/` (`drift_sim_garfield/build/comsol_sim`),
so copying or cloning the project to another machine never takes a
machine-specific build along. CMake refuses a build folder inside `comsol_sim/`.
Without presets: `cmake -S . -B ../build/comsol_sim`.

## Run

```bash
../build/comsol_sim/driftsim check                 # what is missing?
../build/comsol_sim/driftsim gas                   # only create the gas table (if missing)
../build/comsol_sim/driftsim field                 # field map: ranges, V / |E| / mesh plots
../build/comsol_sim/driftsim single                # Source.NElectrons electrons from Source.Point
../build/comsol_sim/driftsim cloud                 # Gaussian cloud (Cloud.Sigma) around Source.Point
../build/comsol_sim/driftsim scan                  # start grid -> transparency map
../build/comsol_sim/driftsim alpha                 # alpha tracks from SRIM, Run.NEvents events
```

| Option | Meaning |
|---|---|
| `-c FILE` | another config file (default `config/chamber.cfg`) |
| `-b` | batch: no windows, PDFs are still written |
| `--set Key=Value` | override a config key; repeat as needed |
| `--gas-file PATH` | gas table to use (relative to the working directory), replaces the hard-coded `kFile`; created first if it does not exist |
| `--force` | recompute the gas table even if the file exists (overwrites it) |

Example: one electron with each engine from the same point:

```bash
for e in RKF MC Microscopic; do
  ../build/comsol_sim/driftsim single -b --set Transport.Engine=$e \
      --set "Source.Point=0 0 2.5" --set Output.File=output/single_$e.root
done
```

### Gas table

Every mode except `check` needs a Magboltz gas table. The gas is **hard-coded** in the
**"GAS SETTINGS" block at the top of [include/CreateGasFile.hh](include/CreateGasFile.hh)**
(`gasdefaults::kFile`, `kComposition`, `kPressure`, `kTemperature`, `kFieldMin`, ...);
`config/chamber.cfg` does not set it. Edit the block and rebuild to change the gas. If
the table file (`kFile`, or `--gas-file PATH`) does not exist, `driftsim` creates it
**before** the run from these values. Later runs reuse the file. A loaded table keeps
its own pressure and temperature. The field grid needs at least 2 points.

For a different measurement gas without rebuilding,
[config/chamber_legacy.cfg](config/chamber_legacy.cfg) keeps the old config with all
`Gas.*` keys (`Gas.File`, `Gas.Composition`, `Gas.Pressure`, `Gas.Temperature`,
`Gas.FieldMin/Max/Points/Log`, `Gas.Collisions`, `Gas.PenningRate/PenningGas`). Copy
its Gas section into `chamber.cfg`, or use it with `-c`; any key set there wins over
the hard-coded value. Its other sections are not kept in sync with `chamber.cfg`.

```bash
../build/comsol_sim/driftsim gas                                   # create gas_data/ar_93_co2_7.gas if missing
../build/comsol_sim/driftsim gas --gas-file gas_data/arco2_2atm.gas --set Gas.Pressure=1520
../build/comsol_sim/driftsim gas --force                           # recompute an existing table
../build/comsol_sim/driftsim single --gas-file /path/to/other.gas  # use another table (created if missing)
```

Computing a table takes about 20 s per field point and 1e7 collisions (measured
here). The default (20 points, `Gas.Collisions = 10`) can therefore take around an
hour. Run `driftsim gas` once, separately, before the simulations.

To look at a table, use the ROOT macro [plotGas.cpp](plotGas.cpp). CMake copies it into
the build folder. It shows the drift velocity, the diffusion coefficients, the Townsend
coefficient and the attachment coefficient against E on screen, and saves nothing:

```bash
cd ../build/comsol_sim
root -l plotGas.cpp                                 # the hard-coded table (kFile)
root -l 'plotGas.cpp("gas_data/ar_95_ch4_5.gas")'   # another table (relative to comsol_sim/)
root -l 'plotGas.cpp("", "IonMobility_Ar+_Ar.txt")' # also the ion drift velocity
```

Relative input paths are resolved against `comsol_sim/`, so `driftsim` runs from any
directory. `Output.File` is relative to the working directory (default
`output/driftsim.root`). The PDFs go next to it.

## Output

`Output.File` (ROOT):

- `electrons` tree: start/end point and time, Garfield `status`, `electrode`
  (index in `Electrode.Labels`, or −1 left area, −2 attached, −3 unclassified,
  −4 error), `pathLength`, `weight`
- `hDriftTime`, `hEndXY`: drift time and end position on `Electrode.Collecting`
- `scan` mode: `hScanAll`, `hScanCollected`, `hTransparency` = P(collected | x₀, y₀)
- `alpha` mode: `clusters` tree (SRIM clusters)
- signals: `signal_<label>_evt<N>`, induced current in fC/ns
- `driftlines` tree, if `Transport.StoreDriftLines = true`
- `config`: the full config text plus `--set` overrides

At the end of a run the terminal shows the fraction of electrons on each electrode.

Quick look:

```bash
root -l output/driftsim.root
root [1] electrons->Draw("t1-t0", "electrode==0")      // drift time to the anode
root [2] electrons->Draw("y1:x1", "electrode==0", "colz")
```

## Choosing the engine (`Transport.Engine`)

| Engine | Use for | Note |
|---|---|---|
| `RKF` | drift lines, drift-time maps, fast scans | no diffusion: every electron from the same point takes the same path |
| `MC` | charge clouds, alpha tracks | diffusion from the gas table; supports weights |
| `Microscopic` | transparency close to grid wires, cross-checks | collision by collision, slow |

## Tested so far

The code was run end to end on the Garfield GEM example data
(`Examples/Comsol`) as a stand-in for the chamber, in all modes and with all three
engines, including signals and the SRIM alpha track. These runs only test the code
path: the GEM geometry and its fields up to 38 kV/cm have nothing to do with the
chamber and exceed the current gas table.

## To do

- multithreading for large clouds (`AvalancheMC::AddElectron` + `ResumeAvalanche`)
- material colours in the mesh plot once `dielectrics.dat` is known
- analysis macros for the output trees
- voltage scans (several COMSOL exports, one run each)
