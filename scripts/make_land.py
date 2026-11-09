#!/usr/bin/env python3
"""Convert Natural Earth 110m land polygons (public domain) to the compact ring list used by the 3D viewer.

  curl -L -o ne_110m_land.geojson https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_110m_land.geojson
  python scripts/make_land.py ne_110m_land.geojson viz/land_110m.json

Output: [[lon0, lat0, lon1, lat1, ...], ...], one outer ring per polygon, degrees with 1 decimal.
"""
import json
import sys
from pathlib import Path


def main(src, dst):
    gj = json.loads(Path(src).read_text(encoding="utf-8"))
    rings = []
    for f in gj["features"]:
        g = f["geometry"]
        polys = [g["coordinates"]] if g["type"] == "Polygon" else g["coordinates"]
        for poly in polys:
            ring = poly[0]  # outer ring; holes (lakes) are ignored at this scale
            rings.append([round(v, 1) for pt in ring for v in pt[:2]])
    Path(dst).write_text(json.dumps(rings, separators=(",", ":")), encoding="utf-8", newline="\n")
    print(f"{dst}: {len(rings)} rings, {sum(len(r) // 2 for r in rings)} points")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
