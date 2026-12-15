# comsol_data — field map input

This folder holds the COMSOL output that `driftsim` reads through
`Garfield::ComponentComsol`. It is empty until the chamber model is exported.
The file names below are the defaults in [../config/chamber.cfg](../config/chamber.cfg)
(keys `Field.*` and `Electrode.<label>.WeightingPotential`). Run
`../build/comsol_sim/driftsim check` to see which ones are still missing.

The reference for formats is the Garfield example
`/home/chris/garfield/garfieldpp/Examples/Comsol/`: `mesh.mphtxt`, `dielectrics.dat`,
`potential.txt`, plus the COMSOL model and LiveLink script in its `Comsol/` subfolder.

## Required files

| File | Content | Used by |
|---|---|---|
| `mesh.mphtxt` | 3D tetrahedral mesh, COMSOL text format | `ComponentComsol::Initialise` (1st arg) |
| `dielectrics.dat` | permittivity per material + domain → material map | `Initialise` (2nd arg) |
| `potential.txt` | `x y z V` at every mesh node, real operating voltages | `Initialise` (3rd arg) |
| `wp_anode.txt` | `x y z V`, anode = 1 V, all other electrodes = 0 V | `SetWeightingPotential(file, "anode")` |
| `wp_grid1.txt` | grid 1 = 1 V, all others = 0 V | `SetWeightingPotential(file, "grid1")` |
| `wp_grid2.txt` | grid 2 = 1 V, all others = 0 V | `SetWeightingPotential(file, "grid2")` |

The weighting-potential files are only needed for induced signals. Drift lines,
drift times and grid transparency need just the first three. If the chamber has a
cathode or another electrode on a fixed potential, it needs a weighting potential
too if you want its signal.

**Every potential file must come from the same mesh as `mesh.mphtxt`.** Garfield
matches each line to the nearest mesh node (k-d tree) and skips points that are
too far from any node.

## Export from COMSOL

### 1. Mesh → `mesh.mphtxt`

Results → Export → **Mesh**, 3D type *COMSOL text* (`mphascii`).

- Garfield reads linear (`tet`) and quadratic (`tet2`) tetrahedra. Quadratic gives
  smoother fields near the grid wires.
- The geometric entity (domain) index of each element is in the file. These
  indices are what `dielectrics.dat` maps to materials.

### 2. Potential → `potential.txt`

Results → Export → **Data**, expression `V`, unit `V`. The Garfield example uses:

```matlab
model.result.export('data1').set('expr', {'V'});
model.result.export('data1').set('resolution', 'custom');
model.result.export('data1').set('lagorder', '2');   % matches 2nd-order mesh nodes
model.result.export('data1').set('fullprec', false); % prefer true for us
```

- Evaluate at the mesh nodes: the `% Nodes:` header count should equal the mesh
  point count in `mesh.mphtxt`.
- Keep the `%` header lines. `% Length unit: mm` is how Garfield learns the units.
- Turn on full precision. Rounded coordinates can push points past the node
  match tolerance.

### 3. Weighting potentials → `wp_<label>.txt`

For each electrode `k`, solve the same geometry with electrode `k` at **1 V**, all
other electrodes at **0 V**, and **no space charge**. Then export `V` exactly as in step 2.
A parametric sweep over an "active electrode" index does this in one study.
Do not remesh between runs.

### 4. Materials → `dielectrics.dat`

Write this file by hand. Format, as parsed by `ComponentComsol::Initialise`:

```
<nMaterials>
<eps_0> <eps_1> ... <eps_{n-1}>        # relative permittivity per material
<nDomains>
<domainIndex> <materialIndex>           # one line per COMSOL domain
...
```

Example from the GEM model (gas, Kapton, metal):

```
3
1 4 1e10
4
1 0
2 1
3 2
4 2
```

Rules:

- The material with the **lowest permittivity** becomes the default drift medium.
  That should be the gas, with `eps = 1`.
- Mark conductors (anode, grid wires or meshes) with a very large permittivity
  (`1e10`). Electrons that enter them stop with status `StatusLeftDriftMedium`;
  that is how grid hits are detected.
- Domains not listed are assigned the last material.
- Look up domain numbers in COMSOL (Geometry → select domains → index).

## Keeping the model small

A full 3D chamber with fine grid wires can produce a very large mesh. Options,
roughly in order of preference:

1. **Unit cell + mirror periodicity.** Model one grid period in x and y over the full
   chamber depth in z, then use `EnableMirrorPeriodicityX/Y()` as in `gem.C`. This
   gives full field detail at the grids for a fraction of the cost. It does not
   capture edge effects at the chamber walls.
2. **`SetImportRange(xmin,xmax,ymin,ymax,zmin,zmax)`**, called before `Initialise`.
   It imports only a sub-volume of a large model.
3. **2D/axisymmetric model.** This does not fit wire grids well; avoid it unless the
   grids can be treated as planes.

## Metadata to record

Add a short `MODEL.md` in this folder for every export:

- COMSOL version, model file name, date
- electrode voltages used for `potential.txt`
- gas, pressure and temperature assumed (if any)
- coordinate system: where z = 0 is, the drift direction, and the z positions of
  the anode, grid 1 and grid 2
- mesh order and node count

The config ([../config/chamber.cfg](../config/chamber.cfg)) needs the electrode z
positions (`Electrode.<label>.Z`, in cm) to classify where electrons end up.
If the anode is only a boundary of the COMSOL model (not a meshed domain),
electrons reaching it stop with `StatusLeftDriftArea`; `driftsim` still counts
them as "anode" when they end within `Electrode.anode.Tol` of its plane.
