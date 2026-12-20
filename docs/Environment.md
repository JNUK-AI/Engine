# Procedural facilities and amenities

Orion R61–R63 cover the offline [layout](../tools/orion_environment.py), the [runtime contract](../include/orion/Environment.h) and [models](../src/core/Environment.cpp). Projects provide survey inputs, local vocabulary, supported ground, material choices and a GeometryAudit. No location identifiers take part in placement.

## Input and references

Pass stable source keys, projected Shapely points or footprints and tags to `layout`. Supply the final metre elevation grid (rows south, columns east), route polygons for orientation and exclusion geometry for all areas that must stay clear. Pass a project alias dictionary for ambiguous sport names. This implementation consumes these OpenStreetMap tagging references:

- [Parks](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dpark), [playgrounds](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dplayground) and [individual play equipment](https://wiki.openstreetmap.org/wiki/Key:playground) distinguish site outlines from fixtures.
- [Pitches](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dpitch), [sport](https://wiki.openstreetmap.org/wiki/Key:sport), [skateboarding](https://wiki.openstreetmap.org/wiki/Tag%3Asport%3Dskateboard), [skate parks](https://wiki.openstreetmap.org/wiki/Tag:leisure%3Dskate_park) and [surface](https://wiki.openstreetmap.org/wiki/Key:surface) inform layout and finish.
- [Bus stops](https://wiki.openstreetmap.org/wiki/Tag:highway%3Dbus_stop), [benches](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dbench), [bins](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dwaste_basket), [picnic tables](https://wiki.openstreetmap.org/wiki/Picnic_table) and [cycle parking](https://wiki.openstreetmap.org/wiki/Tag:amenity%3Dbicycle_parking) select furniture. A stop needs positive evidence for its shelter or seating. A stop position on a vehicle route is excluded.

These references describe data semantics. All dimensions in SIZES, colours, line patterns and thresholds below are visual modelling assumptions. No construction, accessibility, playground safety or competition standard was used. The geometry checks do not certify real equipment.

## Fitting and review

- Sort by source key. Fit mapped objects first. Check the full rectangle against boundaries, existing solids and excluded surfaces. Try eight bearings at radii up to 3.4 m if necessary. The stop sign faces the nearby road edge. A mapped bench faces the path when a nearby edge is available.
- Reserve 0.45 m around point exclusions and 0.22 m between new solids. Reject a footprint when the sampled elevation range exceeds 0.16 m plus 10.5% of its longer dimension. These are fit tolerances. Test the perimeter every half metre or less and include the centre. Suppress unsupported objects and record the source and reason for review.
- Process smaller sites first to retain nested facilities. Clip obstacles and earlier sites, preserve components of at least 4 square metres and fit equipment in the largest component. Explicit play equipment takes precedence over inferred swings, slides, spinners and climbing frames. Use mapped finishes where supported. Fallbacks are rubber for play, concrete for skate, asphalt for tennis or basketball, and turf otherwise.
- Detect skate bowls only within skate areas. Use the 75th percentile elevation as the deck estimate. Require at least six connected square metres more than 0.45 m lower, enclosed by the site, with a drop of at least 0.75 m. Reserve the basin plus 0.8 m. Approximate coping along a closed contour 0.25 m below the deck. Smooth only the inferred lip. Never flatten the terrain. Other clear areas may receive a ramp, rail or box.
- Fit sport markings to a contained oriented rectangle, trying 98%, 94%, 90%, 85% and 80% of envelope size down to 6 by 10 m. Tennis has a net, soccer has goals, rugby union has posts, and basketball has hoops. A multi-sport tag selects skate first, then the first supported ball sport. Unknown sports retain their finish and get a review item.
- A park containing a playground can receive one missing bench and bin near an actual path. A picnic table also needs at least 5,000 square metres of park. Skip inaccessible parks, existing equivalents within 5 m of the park, paths more than 24 m from play and positions outside the clear 0.8–4 m path margin.
- Recheck solid intersections and bounds before export. A malformed record or overlapping solid aborts generation. GeometryAudit lists adjustments, confirmed depressions and manual review items. See FacilityLayout, RecreationGeometry and AmenityPlacement in the geometry fixtures and core tests.

## Text format

Each line contains `kind x z a b width depth origin source`. A solid or marking has a centre, unit width axis, perpendicular depth axis (-b, a) and positive dimensions in metres. A finish stores three XZ points instead. The source is a single survey key. Origin indicates evidence quality. `mapped` preserves an explicit position or surface, `adjusted` records a nearby alternative for a mapped object, and `inferred` denotes a generated detail. These categories describe placement evidence, not measured confidence probabilities. Even mapped objects use generic models.

Read once with `readEnvironment`. Rasterise finishes or clip them to the host terrain. Supply the same height sampler to `Facility::mesh` and `Facility::barriers`. Install barriers before navigation and render each fitting only in its owning tile. The meshes are static scenery with approximate collision, without equipment animation or skating physics.
