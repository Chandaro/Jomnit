"""Docs for the app's hospital list: docs/HOSPITALS.md (by province), docs/hospitals.geojson (GitHub shows it as a
map you can zoom) and media/hospital_map.png. Run after tools/make_hospitals.py:  python tools/hospital_docs.py"""
import json
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.path import Path as Poly

sys.path.insert(0, str(Path(__file__).parent))
from make_hospitals import OUT, ROOT, SRC, fetch, km  # noqa: E402

BORDERS = ("https://www.geoboundaries.org/data/snapshots/1c423398df24ddf6e730b116567d2181c9782778d0459c3f3b76ca2f9f12b6bc/"
           "gbOpen/KHM/ADM1/geoBoundaries-KHM-ADM1_simplified.geojson")
CRASH = ("near National Road 6, Kampong Thom", 12.62, 104.98)   # the example on the map
NAMES = {"Bantey Meanchey": "Banteay Meanchey", "Ratanakiri Province": "Ratanakiri"}
BG, LAND, LINE, INK, SUB, RED, GREEN, BLUE = "#0f1419", "#1b2531", "#3a4757", "#e6e9ee", "#8a94a3", "#ef5350", "#43c07a", "#4fa3ff"


def rings(geom):
    polys = [geom["coordinates"]] if geom["type"] == "Polygon" else geom["coordinates"]
    return [p[0] for p in polys]


def main():
    hosp = []
    for line in OUT.read_text(encoding="utf-8").splitlines():
        if not line.startswith("#"):
            n, la, lo, ph = line.split(";")
            hosp.append(dict(name=n, lat=float(la), lon=float(lo), phone=ph))
    prov = {NAMES.get(f["properties"]["shapeName"], f["properties"]["shapeName"]): rings(f["geometry"])
            for f in json.loads(fetch("provinces.geojson", BORDERS).read_text(encoding="utf-8"))["features"]}

    def province(h):
        p = (h["lon"], h["lat"])
        inside = [n for n, rs in prov.items() if any(Poly(r).contains_point(p) for r in rs)]
        # on the coast or a simplified border: the province with the nearest border point
        return inside[0] if inside else min(prov, key=lambda n: min(km((h["lat"], h["lon"]), (y, x)) for r in prov[n] for x, y in r))
    for h in hosp:
        h["province"] = province(h)

    link = lambda h: f"https://maps.google.com/?q={h['lat']:.5f},{h['lon']:.5f}"  # noqa: E731
    md = ["# Hospitals in the app", "", "Back to the [main README](../README.md#nearest-hospitals-in-the-alert).", "",
          f"These are the **{len(hosp)} hospitals** the app can name in an alert. The same list on a map you can zoom: "
          "[hospitals.geojson](hospitals.geojson).", "",
          "> Positions come from OpenStreetMap and a 2010 Ministry of Health list, and nobody has visited them to check.",
          "> In an emergency, call **119**.", ""]
    for p in sorted(prov):
        hs = sorted((h for h in hosp if h["province"] == p), key=lambda h: h["name"])
        md += [f"## {p} ({len(hs)})", "", "| Hospital | Phone | Location |", "|---|---|---|"]
        md += [f"| {h['name']} | {h['phone'] or '–'} | [{h['lat']:.4f}, {h['lon']:.4f}]({link(h)}) |" for h in hs] + [""]
    md += ["## Sources", "", "- Positions: © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) (ODbL) and the Cambodian",
           "  Ministry of Health via [Open Development Cambodia](https://data.opendevelopmentcambodia.net/dataset/health-facility-of-cambodia-2010) (CC BY).",
           "- Province borders: [geoBoundaries](https://www.geoboundaries.org/), from OpenStreetMap (ODbL).",
           "- Phone numbers: the [UK](https://www.gov.uk/government/publications/cambodia-list-of-medical-and-dental-services--2/medical-and-dental-services-and-psychiatric-care-in-cambodia) and",
           "  [Australian](https://cambodia.embassy.gov.au/penh/MedicalServiceProviders.html) governments' lists, read on 3 December 2026.", "",
           "Made by `tools/hospital_docs.py`. To change the list, edit `tools/make_hospitals.py` and run both scripts.", ""]
    (ROOT / "docs" / "HOSPITALS.md").write_text("\n".join(md), encoding="utf-8", newline="\n")
    feats = [dict(type="Feature", geometry=dict(type="Point", coordinates=[h["lon"], h["lat"]]),
                  properties={"name": h["name"], "province": h["province"], **({"phone": h["phone"]} if h["phone"] else {})}) for h in hosp]
    (ROOT / "docs" / "hospitals.geojson").write_text(json.dumps(dict(type="FeatureCollection", features=feats), indent=1), encoding="utf-8", newline="\n")

    # the map
    near = sorted(((km(CRASH[1:], (h["lat"], h["lon"])), h) for h in hosp), key=lambda t: t[0])[:3]
    fig, ax = plt.subplots(figsize=(11, 8.6), facecolor=BG)
    ax.set_facecolor(BG)
    for rs in prov.values():
        for r in rs:
            ax.fill([x for x, _ in r], [y for _, y in r], fc=LAND, ec=LINE, lw=0.8)
    ax.scatter([h["lon"] for h in hosp], [h["lat"] for h in hosp], s=26, color=GREEN, ec=BG, lw=0.6, zorder=3, label=f"{len(hosp)} hospitals in the app")
    for i, (d, h) in enumerate(near, 1):
        ax.plot([CRASH[2], h["lon"]], [CRASH[1], h["lat"]], color=BLUE, lw=1.8, zorder=4)
        ax.scatter([h["lon"]], [h["lat"]], s=150, color=BLUE, ec=INK, lw=1, zorder=5)
        ax.text(h["lon"], h["lat"], str(i), color="white", ha="center", va="center", fontsize=9, fontweight="bold", zorder=6)
    ax.scatter([CRASH[2]], [CRASH[1]], s=230, marker="X", color=RED, ec=INK, lw=1, zorder=7, label="example crash")
    for n, la, lo in (("Phnom Penh", 11.56, 104.92), ("Siem Reap", 13.36, 103.86), ("Battambang", 13.10, 103.20), ("Sihanoukville", 10.63, 103.52), ("Banlung", 13.74, 106.98)):
        ax.annotate(n, (lo, la), (6, -13), textcoords="offset points", color=SUB, fontsize=9.5)
    box = "Example: " + CRASH[0] + "\n" + "\n".join(f"{i}. {h['name']}, {d:.1f} km" for i, (d, h) in enumerate(near, 1))
    ax.text(0.985, 0.03, box, transform=ax.transAxes, ha="right", va="bottom", multialignment="left", color=INK, fontsize=10.5, linespacing=1.6,
            bbox=dict(boxstyle="round,pad=0.7", fc="#18202b", ec=BLUE))
    ax.legend(loc="upper left", frameon=False, labelcolor=INK, fontsize=11)
    ax.set_aspect(1.023)
    ax.axis("off")
    ax.set_title("The app finds the nearest hospitals by itself, without internet", color=INK, fontsize=14, fontweight="bold", loc="left")
    fig.text(0.02, 0.012, "Data: © OpenStreetMap contributors (ODbL), geoBoundaries, Cambodian Ministry of Health via Open Development Cambodia (CC BY)", color=SUB, fontsize=8)
    fig.tight_layout(rect=(0, 0.02, 1, 1))
    fig.savefig(ROOT / "media" / "hospital_map.png", dpi=110, facecolor=BG)
    print(len(hosp), "hospitals;", {p: sum(h["province"] == p for h in hosp) for p in sorted(prov)})
    print(box)


if __name__ == "__main__":
    main()
