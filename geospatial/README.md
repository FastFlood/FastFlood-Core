# geospatial: maps, shapes and projections

- `map/`: the raster map `GeoMapf` (float cells, missing values as in PCRaster, georeference and projection), map
  algebra and basic algorithms.
- `shape/`: vector data: `ShapeFile` with layers, features and shapes (points, lines, polygons and their multi forms),
  attributes, and geometry operations.
- `geoprojection.h`, `geocoordtransform.h`, `projtools.h`: coordinate systems and transformations (PROJ).
