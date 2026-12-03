#!/bin/bash
# appends the region files to one geopackage (resumable), simplified to about 20 m
OGR=~/mm/env/bin/ogr2ogr
G=~/swot/swot_bathy_v1.gpkg
touch ~/swot/gpkg_done.txt
for f in ~/mnt/SWOT/bathy_build/*.geojsonl; do
  b=$(basename $f)
  grep -qx "$b" ~/swot/gpkg_done.txt && continue
  if [ -f $G ]; then $OGR -f GPKG -update -append $G $f -nln reaches -simplify 0.0002 2>/dev/null || exit 1
  else $OGR -f GPKG $G $f -nln reaches -lco FID=fid -simplify 0.0002 2>/dev/null || exit 1; fi
  echo "$b" >> ~/swot/gpkg_done.txt
done
echo ALL
