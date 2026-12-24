# Procedural facilities and amenities

Orion R61–R63 cover the offline [layout](../tools/orion_environment.py), the [runtime contract](../include/orion/Environment.h) and [models](../src/orion/Environment.cpp). Projects provide survey inputs, local vocabulary, supported ground, material choices and a GeometryAudit. No location identifiers take part in placement.

## Input and references

Pass stable source keys, projected Shapely points or footprints and tags to `layout`. Supply the final metre elevation grid (rows south, columns east), route polygons for orientation and exclusion geometry for all areas that must stay clear. Pass a project alias dictionary for ambiguous sport names. This implementation consumes these OpenStreetMap tagging references:

- [Parks](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dpark), [playgrounds](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dplayground) and [individual play equipment](https://wiki.openstreetmap.org/wiki/Key:playground) distinguish site outlines from fixtures.
- [Pitches](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dpitch), [sport](https://wiki.openstreetmap.org/wiki/Key:sport), [skateboarding](https://wiki.openstreetmap.org/wiki/Tag%3Asport%3Dskateboard), [skate parks](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dskate_park) and [surface](https://wiki.openstreetmap.org/wiki/Key:surface) inform layout and finish.
- [Bus stops](https://wiki.openstreetmap.org/wiki/Tag:highway%3Dbus_stop), [benches](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dbench), [bins](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dwaste_basket), [picnic tables](https://wiki.openstreetmap.org/wiki/Picnic_table) and [cycle parking](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dbicycle_parking) select furniture. Mapped [bus stations](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dbus_station) retain their individual stand layout. A stop needs positive evidence for its shelter or seating. A stop position on a vehicle route is excluded.

These references describe data semantics. All dimensions in SIZES, colours, line patterns and thresholds below are visual modelling assumptions. No construction, accessibility, playground safety or competition standard was used. The geometry checks do not certify real equipment.

## Constrained sites

- A [playground point](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dplayground) inside a mapped [recreation ground](https://wiki.openstreetmap.org/wiki/Tag:landuse%3Drecreation_ground) can support one inferred spinner. Require a clear 3 m radius inside the site, at most 1 m from the point, with no overlap with mapped facilities. Do not manufacture a perimeter or change the terrain. Exclude private and prohibited sites.
- Keep a [bowls](https://wiki.openstreetmap.org/wiki/Tag:sport%3Dbowls) green as unstriped turf. An unsigned pitch shape alone cannot establish the sport.
- Supply pedestrian route envelopes separately from hard exclusions. When a mapped bin or rack cannot fit outside a paved area, follow the actual boundary within 3.4 m of the source. Keep the back 80 mm inside the edge and reserve 2 m of clear passing space in front, extending 100 mm past both ends. Validate that reservation against other objects and hard exclusions. Retain the original review if this fails.
- For an isolated picnic table over 6 m from a path, retry at 4, 5 and 6 m with the same relief limit on the rendered terrain. Retain the source identifier and mark any displacement as adjusted. These are model assumptions.

## Fitting and review

- Sort by source key. Fit mapped objects first. Check the full rectangle against boundaries, existing solids and excluded surfaces. Try eight bearings at radii up to 3.4 m if necessary. The stop sign faces the nearby road edge. A mapped bench faces the path when a nearby edge is available.
- For roadside stops supply the raised footway layer as `walks`. Include paths, footways and roads in the exclusion index. From the nearest carriageway edge cast an 8 m ray away from traffic, using the outward direction even for points mapped inside the carriageway. Prefer a pavement, then a separate path. Reject another road, strips narrower than 0.75 m, starts over 3 m from the kerb, incomplete runs and rear edges over 7 m from the source. A station stand or point with no suitable edge uses the general placement rule.
- If the raised walk has no clear flag position, try the rear of a separate path farther out on the same ray. For an obstructed roadside bench retry at 0.1 m intervals from 1.4 to 5 m either way. Sample the supporting mesh at those candidate footprints using four-cell corner averages and the terrain triangle diagonal. Apply the original relief limit without changing survey elevations.
- At bus stations a nearby inferred shelter or bench cannot fulfil another stand’s positive tag. Keep the fitted flag fixed. When the bay direction fails, search within 6 m for a pedestrian edge reachable without crossing a carriageway, sampling along its tangent every 0.5 m. Face the path and try a full shelter before a shallow 3 × 0.85 m model. This depth is an inferred visual choice. Both models reserve their complete footprints and keep the path clear.
- Align the front of the flag, shelter and any stop bench with the same rear edge. Try 0.04, 0.12 and 0.24 m clearances and slide along the edge to avoid obstructions. Require both ends and the centre of the frontage to be within 0.30 m of the walk and reject intersecting footprints. Keep the full walking strip clear. If the strip exists but no clear candidate fits, report the missing fixture. `stops_at_walk` counts flags placed by this rule. The inferred waiting pad extends the convex hull of the group by 0.36 m, clipped to the map, exclusions and prior pads. Raised walks receive a matching platform. Separate paths receive a ground-level concrete finish. These tolerances are modelling choices, independent of jurisdiction.
- Reserve 0.45 m around point exclusions and 0.22 m between new solids. Reject a footprint when the sampled elevation range exceeds 0.16 m plus 10.5% of its longer dimension. These are fit tolerances. Test the perimeter every half metre or less and include the centre. Suppress unsupported objects and record the source and reason for review.
- Process smaller sites first to retain nested facilities. Clip obstacles and earlier sites, preserve components of at least 4 square metres and fit equipment in the largest component. Explicit play equipment takes precedence over inferred swings, slides, spinners and climbing frames. Use mapped finishes where supported. Fallbacks are rubber for play, concrete for skate, asphalt for tennis or basketball, and turf otherwise.
- Detect skate bowls only within skate areas. Use the 75th percentile elevation as the deck estimate. Require at least six connected square metres more than 0.45 m lower, enclosed by the site, with a drop of at least 0.75 m. Reserve the basin plus 0.8 m. Approximate coping along a closed contour 0.25 m below the deck. Smooth only the inferred lip. Never flatten the terrain. Other clear areas may receive a ramp, rail or box.
- Fit sport markings to a contained oriented rectangle, trying 98%, 94%, 90%, 85% and 80% of envelope size down to 6 by 10 m. Tennis has a net, soccer has goals, rugby union has posts, and basketball has hoops. A multi-sport tag selects skate first, then the first supported ball sport. Unknown sports retain their finish and get a review item.
- A park containing a playground can receive one missing bench and bin near an actual path. A picnic table also needs at least 5,000 square metres of park. Skip inaccessible parks, existing equivalents within 5 m of the park, paths more than 24 m from play and positions outside the clear 0.8–4 m path margin.
- Recheck solid intersections and bounds before export. A malformed record or overlapping solid aborts generation. GeometryAudit lists adjustments, confirmed depressions and manual review items. See FacilityLayout, RecreationGeometry and AmenityPlacement in the geometry fixtures and core tests.

## Text format

Each line contains `kind x z a b width depth origin source`. A solid or marking has a centre, unit width axis, perpendicular depth axis (-b, a) and positive dimensions in metres. A finish stores three XZ points instead. The source is a single survey key. Origin indicates evidence quality. `mapped` preserves an explicit position or surface, `adjusted` records a nearby alternative for a mapped object, and `inferred` denotes a generated detail. These categories describe placement evidence, not measured confidence probabilities. Even mapped objects use generic models.

Read once with `readEnvironment`. Rasterise finishes or clip them to the host terrain. Supply the same height sampler to `Facility::mesh` and `Facility::barriers`. Install barriers before navigation and render each fitting only in its owning tile. The meshes are static scenery with approximate collision, without equipment animation or skating physics.

## Electricity distribution

R65 uses [orion_power.py](../tools/orion_power.py). Supply named support points with an explicit transformer flag, ordered overhead support references, station polygons and equipment points in local XZ metres. The project selects the sources and default height. Only consecutive supported nodes can form a span. Reverse duplicates coalesce. A missing or blocked support breaks the chain. The dominant direction of the incident segments orients the crossarm. Where an isolated surface peak of 8–15 m lies within the central three by three metre samples and at most four surrounding samples in a seven by seven window approach it within 2 m, use the peak. Else use the project estimate.

The environment reader retains six numbers, origin and source per record. Electricity uses the following layouts.

| Kind | First pair | Second pair | Last pair |
|---|---|---|---|
| pole, pole_transformer | base XZ | unit crossarm direction | width 2.4 m and attachment height 6–18 m |
| conductor | first pole XZ | last pole XZ | midpoint sag in metres and wire count 3 |
| transformer, substation | centre XZ | unit width direction | 1.6 × 1.2 or 2.4 × 1.6 m |
| palisade, service_gate | midpoint XZ | unit edge direction | length and thickness 0.15 m |

The reader resolves both ends against unique pole centres after loading all records. It rejects duplicate spans and missing supports. Align the outer conductors to avoid crossing at a reversal. For a span of 2–300 m, start with a sag of 2.5% of its length capped at 3 m. Subtract `4 × sag × t × (1 − t)` from the chord at fractional distance t. Sample all three tracks at each terrain triangle crossing and at intervals of at most one metre, reducing sag to leave 4.55 m above the terrain including a 5 cm rounding margin. Omit the span if less than 3 cm of sag fits. These are scenery estimates. The check covers terrain only and does not establish electrical safety.

A mapped transformer within a yard replaces its default cabinet. Preserve reserved geometry, omit conflicting equipment and report the position. Infer a closed service gate on the nearest available edge of at least 2 m facing the road network. Fence only available edges. Keep support and ground equipment barriers resident independently of tile streaming. Conductors are visual only. All physical dimensions, colours, wire counts and fittings are procedural estimates.

### Crown fitting

Pass inferred crown bases and tops, the final grid, the utility records and a monotone radius estimate to `clear_crowns`. The radius must cover all visible branches, leaf planes and wind displacement. The fitter resolves all three sagging paths and mounted connections in three dimensions. Sampled spheres cover each segment at intervals up to 0.2 m with 0.11 m padding for sampling and rounding. Respect project clearance at exposed terminals and wires. Reserve the physical envelopes of poles and enclosed cabinets separately. Use a height search only where an envelope conflicts, leaving clear trees intact. Report each shorter crown and any return that cannot accommodate even 1.5 m of inferred growth under `tree.power`. This pass is for inferred vegetation only.

## Transmission scenery

Pass a source-keyed tower table, ordered routes, voltage profiles and rectangular XZ bounds to `orion_power.transmission`. The importer preserves both endpoints of intersecting spans, including external towers. Missing references break the chain. It estimates unloaded sag at 3.5% of plan length, capped at 24% of the lower support height. This is a scenery approximation.

Write the tuples as space-separated lines, towers first. The stream passed to `transmissionMesh` uses two record forms.

| Record | Fields in order |
| --- | --- |
| T | Numeric source ID, X, Z, tower height, maximum half-arm reach in metres |
| S | Numeric route ID, first and last support IDs, voltage in kV, strands per phase, midspan sag in metres |

The builder samples each foot and derives the crossarm direction from adjacent spans. Each tower has three pairs of suspended strings. Six phase paths follow parabolas and the earth wire uses 80% of their sag. The detailed mesh separates one to four strands per phase. The distant mesh uses a single thicker tube per phase and fewer braces. The clipping interval is evaluated on each complete wire, with the cut end tapered into the boundary. No external tower or navigation obstacle is emitted. The reader rejects unknown records, repeated spans, missing supports and invalid dimensions.
