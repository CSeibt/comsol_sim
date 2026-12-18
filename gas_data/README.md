# gas_data — gas tables and SRIM tables

Inputs for the gas and the primary ionization. The gas table is hard-coded in the
GAS SETTINGS block of [../include/CreateGasFile.hh](../include/CreateGasFile.hh); the
SRIM path is set in [../config/chamber.cfg](../config/chamber.cfg).

| File | Config key | Needed by | How to make it |
|---|---|---|---|
| `ar_95_ch4_5.gas` (or another `*.gas`) | `kFile` in CreateGasFile.hh / `--gas-file` | all drift modes | Magboltz gas table. **Created automatically** by `driftsim` if missing (`driftsim gas` creates it only), from the hard-coded gas settings |
| SRIM table, e.g. `alpha_in_arco2_3atm.txt` | `Alpha.SrimFile` | `alpha` mode | SRIM "Stopping/Range Tables", ion He, target = the gas mixture at the operating density, saved as text |

## Gas table

- Its gas mixture, pressure and temperature must be the chamber's. A loaded
  table keeps its own pressure and temperature.
- All gas settings are the named constants at the top of
  [../include/CreateGasFile.hh](../include/CreateGasFile.hh); `chamber.cfg` does not
  set them. [../config/chamber_legacy.cfg](../config/chamber_legacy.cfg) has the
  old `Gas.*` keys for a different gas without rebuilding (a key set there wins).
- The table's E-field range must cover the fields in the chamber.
  `driftsim field` prints min/max |E| along the chamber axis. Outside the table
  Garfield extrapolates, and drift velocity, diffusion and especially
  attachment become unreliable.
- The hard-coded gas is Ar/CH₄ 95/5 at 1050 mbar (787.6 Torr) and 293.15 K,
  10–1500 V/cm (20 log-spaced points). For another gas, give the new table its
  own name (`kFile` or `--gas-file`) so the old one is not reused.
- An existing file is never checked against the gas settings: if you change the
  mixture, use a new file name or `--force`.
- The `Microscopic` engine does not use the table's transport values. It
  computes them from Magboltz cross sections of the table's gas composition.

## SRIM table

- The table that ships with Garfield (`Examples/Srim/Alpha_in_Ar.txt`) is for
  pure argon at 1 atm (1.78 mg/cm³). It is fine for testing the code but wrong
  for Ar/CO₂ at 3 atm. Compute a new one.
- `TrackSrim` groups electrons into clusters of `Alpha.ClusterSize`. Each cluster is
  drifted as **one weighted electron**: all of its electrons share one path and one
  fate (attached or not). For cloud-spread or attachment studies, use smaller clusters.
