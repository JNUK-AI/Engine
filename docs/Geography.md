# Offline geography tools

Prepare terrain and features outside the [editor and player](../README.md). The project selects and licenses its sources, defines the coordinate frame and decides which unresolved features to review. Orion provides the geometry operations and validation reports.

## Terrain and validation

Projects can import [orion_geography](../tools/orion_geography.py) from the tools directory to assemble one-metre elevation rasters and grade road corridors. See [the input conventions](../ARCHITECTURE.md#offline-terrain-preparation) and [synthetic examples](../tests/test_terrain.py). [Building, roof and vegetation tools](../ARCHITECTURE.md#offline-feature-preparation) share those coordinate conventions. [Feature fixtures](../tests/test_features.py) show how to supply outlines, roof hints and vegetation masks. The editor and player have no geographic package dependencies.

[Geometry validation](../ARCHITECTURE.md#geometry-validation) records repairs, survey confirmations and unresolved issues in JSON. The companion CSV lists just the outstanding issues. The TerrainImport, FeatureImport and Geometry-prefixed integration tests skip when their optional dependencies are absent. To run them after a dev build using the same Python interpreter as CMake, run

```sh
python3 -m pip install --target build/geo numpy rasterio "shapely>=2.1"
PYTHONPATH="$PWD/build/geo" ctest --preset headless -R '^(TerrainImport|FeatureImport|Geometry[A-Za-z]+)[.]'
```

## Buildings and frontages

[Building façades](../tools/orion_buildings.py) match labelled points and outlines to fitted footprints. Supply class names, bay widths in metres, directed walls and ground access lines. The planner returns bay counts, candidate door positions and unresolved matches for review. Projects choose their own materials and details. Use `facade_names` to select a source name for a classified footprint. [MeshBuilder](../include/orion/MeshBuilder.h) offers `lettering` to centre and fit vector text on an upright panel.

For a measured or artist-authored wall, construct [Elevation](../include/orion/MeshBuilder.h) with the ground-level origin and a horizontal reading direction. Use `grid` for framed lights, `panel` for raised trim, `bow` for a curved wall with optional lettering and `cover` for a pitched slab. Compose these in metres and call `release()` to obtain the mesh. The project owns placement, reference data, clearance and collisions.

For buildings with several tenants, `tenant_frontages` fits disjoint spans to approach-facing walls. [StorefrontStyle](../include/orion/MeshBuilder.h) controls the display, sill, glazing, colours and awning. Call `storefront` with an entrance position, reading direction, span and name. Set `StorefrontStyle::display` to a `StorefrontDisplay` value such as `salon`, `pharmacy`, `parcels`, `garments` or `flowers` to fit merchandise or fittings to each pane. Use its sign-only option to retain existing doors and windows.

## Roads and facilities

[Priority junctions](../tools/orion_junctions.py) resolve incoming minor arms at T-junctions and crossroads. Supply route ranks, permitted travel, protected nodes, driving side and paint dimensions. Unclear priority and missing space appear in the geometry report.

[Procedural facilities](Environment.md) fit playgrounds, skate bowls, sports pitches and mapped amenities to surveyed ground. The importer records placement evidence, repairs and review items.

[Roundabout controls](../tools/orion_roundabouts.py) use road connectivity, travel directions and project-supplied dimensions to fit entry markings and island signs. The import audit checks the resulting geometry.

For shared roads, pass both directed centreline edges to [lane_features](../tools/orion_roads.py). Carry the upper bits of each returned mask into [LaneNode::shared](../include/orion/Vehicle.h) with `flags >> 3`. Call `SharedTraffic::admit` once per tick after drivers have checked signals and hazards. Use `LaneNetwork::sharedRoutes` for repeatable traffic near an observer. The [stop placement helper](../tools/orion_roadside.py) traces a signal approach to its first separated lane.

[Traffic calming](../tools/orion_calming.py) fits mapped single-lane narrowings, resolves directional priority and checks inferred pedestrian openings. Supply local road policy, controls and walking evidence from the host project.
