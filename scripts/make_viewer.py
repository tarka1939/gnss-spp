#!/usr/bin/env python3
"""E4: build one self-contained HTML viewer from the JSON written by `gnss_spp --json`.

Usage: python scripts/make_viewer.py out/sats.json docs/figures/viewer.html
The JSON is parsed here, so a malformed export fails loudly instead of producing a blank page.
"""
import json
import sys
from pathlib import Path

PLACEHOLDER = "/*__DATA__*/null"
LAND_PLACEHOLDER = "/*__LAND__*/null"


def main(json_path, html_path):
    data = json.loads(Path(json_path).read_text(encoding="utf-8"))
    if not data["epochs"]:
        sys.exit("no epochs in " + json_path)
    viz = Path(__file__).resolve().parent.parent / "viz"
    template = (viz / "viewer.template.html").read_text(encoding="utf-8")
    if PLACEHOLDER not in template or LAND_PLACEHOLDER not in template:
        sys.exit("placeholder missing in template")
    land = json.loads((viz / "land_110m.json").read_text(encoding="utf-8"))  # validated, see scripts/make_land.py
    html = template.replace(PLACEHOLDER, json.dumps(data, separators=(",", ":")))
    html = html.replace(LAND_PLACEHOLDER, json.dumps(land, separators=(",", ":")))
    Path(html_path).write_text(html, encoding="utf-8", newline="\n")
    print(f"{html_path}: {len(data['epochs'])} epochs, {len(html) / 1e6:.2f} MB")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
