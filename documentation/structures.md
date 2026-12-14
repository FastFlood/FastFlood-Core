# Structures and their loads

You can place levees, flood walls, buildings, bridges and imported 3D objects on the map. The models then run around
them. After a run, you can compute the loads of water or wind on every face of a structure. In the program this is
**Home > Structures**. In scripts and Python it is the tools `StructuresToBarriers`, `StructuresToElevation`,
`StructureLoads` and `StructureModel`.

![A levee, a flood wall, a building and a bridge on the map; the loads of a flood on the walls of the building](image/structures/loads_panel.png)

## Placing structures

| Kind | Drawn as | Dimensions |
| --- | --- | --- |
| Levee | a line | crest height above the ground, crest width, side slope (horizontal : vertical) |
| Wall | a line | height, thickness |
| Building | an outline | height |
| Bridge | a line (the deck) | clearance of the deck underside above the ground at its ends, deck thickness and width, pier spacing, pier size, round or square piers |
| 3D object | a point | a `.obj`, `.glb` or `.gltf` file, a rotation (clockwise), a scale, and whether the file has z up (CAD) or y up (glTF). The middle of the object goes on the point and its lowest point on the ground. |

The structures form the layer *Structures*. Its features carry the dimensions as attributes, so you can also edit them
in the attribute table, load them from a file, or make them in a script. The 3D view shows them standing on the terrain.
A bridge deck floats at its clearance, using the attribute `base_height`, which any vector layer can use for shapes
above the ground.

## In the models

With **Use in the next runs** on, the flood, landslide, wind and tsunami models get what blocks the flow as barriers.
These are lines and polygons with a height above the ground (the `-barriers` option):

- **Levees and walls** block along their line, in every cell the line crosses, so a wall thinner than a cell still holds.
- **Buildings** block over their outline.
- **Bridges** block with their piers only. Each pier is a short line across the deck, so a pier narrower than a cell
  still holds its cell (with coarse cells this overestimates the blockage). The deck is above the flow.
- **Imported objects** block with the parts that stand on the ground: the parts whose lowest point is within 0.5 m of
  it. An imported bridge therefore blocks with its piers, not its deck.

When there are also adaptation measures with barriers, both go into one file. The tool **StructuresToElevation** gives
the elevation with the structures raised on it, for the dynamic models and tools that take an elevation map.

## Loads

**Compute the loads** reads the results of a run next to every face of every structure. Every face is split into
triangles of a quarter cell or less, so the loads follow the water line and the wind profile.

**Water** (floods, coastal floods, tsunamis, debris flows with their density):

- **Hydrostatic pressure** ρ g (η − z) below the water surface η.
- **Hydrodynamic pressure** ½ ρ C<sub>d</sub> u<sub>n</sub><sup>2</sup> on the wetted faces that the flow runs against
  (FEMA P-55, ASCE 7 chapter 5). C<sub>d</sub> is 2.0 for walls and square piers and 1.2 for round piers.
- **Uplift** of a submerged deck, from the pressure on its underside.
- **The impact of one floating object** per face: 1000 lb (4.45 kN) stopped in 0.03 s, π W u / (2 g Δt). This is a
  point load and is not added to the totals.
- **Where the water comes from.** The depth and velocity can be maps of their largest values (the velocity as x and y,
  or a speed taken as against every face, the worst case). They can also be the frames of a dynamic run (the folder
  with `history.json`), which gives the forces in time.

**Wind**: the dynamic pressure ½ ρ V(z)<sup>2</sup> at the height of every part of a face. The wind comes from the
layers of a FastWind run or a wind field (a folder with `_vx_<h>m` / `_vy_<h>m` or `u_<h>m` / `v_<h>m` maps), or from a
speed at 10 m and a direction with a power-law profile. The pressure coefficients are those of a closed building,
simplified from EN 1991-1-4 §7.2: +0.8 windward, −0.5 leeward, −0.7 on the sides and roofs.

**The results:**

- **Per face:** the force vector, the largest and the mean pressure, the loaded area and the impact.
- **Per structure:** the resultant, the sliding force (horizontal) and the overturning moment about its base, and for a
  dynamic run, the forces in time and when they peak.
- **In the panel:** a bar chart of the force per face, a chart of the forces in time, and a table.
- **On the map and in 3D:** the layer *faces* shows every face as a panel colored by its largest pressure.
- **Files:** `loads.csv` (per face), `loads_time.csv` (per frame), and `loads.glb` (the structures as a 3D model colored
  by pressure, for Blender or a web viewer).

These are screening estimates for design checks, not a structural analysis. They take the flow next to the structure
from the run, which saw the structure only as raised ground.

## Verification

`test/test_structures.cc` checks the following:

- Every mesh is closed and faces outwards: its volume is that of the solid, for walls, trapezoidal levees and L-shaped
  buildings drawn clockwise or counter-clockwise.
- In still water 2 m deep, every wall of a 10 m house gets ½ ρ g h² B = 196 kN, within 2%, and the walls cancel out.
- Flow at 2 m/s, 1 m deep, gives a drag of 40 kN on the upstream wall, within 3%, and an impact of 47.5 kN.
- A fully submerged deck is lifted by its weight of water, within 3%. Half submerged, by half of it.
- 20 m/s on a 10 m cube gives (0.8 + 0.5) q A horizontally and 0.7 q A of roof uplift, within 2%. A wind profile loads
  it less.
- A bridge blocks with three piers at the right places and heights. An imported bridge blocks with its pier part only.
- Over a series of frames, the peak of the series is the largest frame.
