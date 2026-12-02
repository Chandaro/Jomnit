"""Makes the app's offline hospital list: android/app/src/main/assets/hospitals.csv (name;lat;lon;phone).

Positions come from two open sources (saved in data/hospitals; delete them to download again):
  * OpenStreetMap, (c) OpenStreetMap contributors, ODbL. Only the general hospitals chosen by hand in OSM_PICK:
    no maternity, children's, eye or cancer hospitals, and no small clinics or health centres.
  * Ministry of Health referral hospitals (2010), via Open Development Cambodia, CC BY. Used where the map
    has no hospital of ours within SAME_KM.
Phone numbers are only those on the UK and Australian governments' lists (read 2026-12-03). The 119 ambulance
number is in the app's message itself.    python tools/make_hospitals.py
"""
import csv
import json
import math
import struct
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).parent.parent
SRC = ROOT / "data" / "hospitals"
OUT = ROOT / "android" / "app" / "src" / "main" / "assets" / "hospitals.csv"
SAME_KM = 6.0
QUERY = '[out:json][timeout:120];area["ISO3166-1"="KH"]["admin_level"="2"]->.a;nwr["amenity"="hospital"](area.a);out center tags;'
MOH = "https://data.opendevelopmentcambodia.net/datastore/dump/61479f0a-4229-459e-9b70-1ce9c50c06b3"
OSM_PICK = {  # OpenStreetMap id: (name, phone)
    # Phnom Penh and around
    "w165927974": ("Calmette Hospital, Phnom Penh", "023 426 948"),
    "w171309629": ("Khmer-Soviet Friendship Hospital, Phnom Penh", ""),
    "w171309636": ("Preah Kossamak Hospital, Phnom Penh", ""),
    "w171309640": ("Preah Ket Mealea Hospital, Phnom Penh", ""),
    "w171309992": ("Phnom Penh Municipal Hospital", ""),
    "w379562472": ("Royal Phnom Penh Hospital", "023 991 222"),
    "w561746525": ("Sunrise Japan Hospital, Phnom Penh", "023 260 151"),
    "w265697831": ("Cho Ray Phnom Penh Hospital", ""),
    "w448625061": ("Sen Sok International University Hospital, Phnom Penh", ""),
    "w178591094": ("Chbar Ampov Hospital, Phnom Penh", ""),
    "w614365788": ("Samdech Euv Referral Hospital, Phnom Penh", ""),
    "w194780531": ("Prek Pnov Referral Hospital, Phnom Penh", ""),
    "w227282980": ("Chey Chumneas Hospital, Takhmau", ""),
    "w389832954": ("Kien Svay Referral Hospital", ""),
    "n7660330321": ("Ang Snoul Referral Hospital", ""),
    "w355254888": ("Ponhea Leu District Hospital", ""),
    "w431112814": ("Oudong Referral Hospital", ""),
    "w409393894": ("Saang Referral Hospital", ""),
    "w445638949": ("Koh Thom District Hospital", ""),
    # provinces
    "n8647552310": ("Kep Provincial Hospital", ""),
    "w475847004": ("Kampong Trach Referral Hospital", ""),
    "w376041075": ("Sonja Kill Memorial Hospital, Kampot", "078 265 782"),
    "w309521271": ("Kampot Referral Hospital", ""),
    "w1009545224": ("Angkor Chey Referral Hospital", ""),
    "w190551079": ("Sihanoukville Provincial Hospital", ""),
    "w368736000": ("Koh Kong Provincial Hospital", ""),
    "w380195873": ("Takeo Provincial Hospital", ""),
    "w432714384": ("Prey Kabbas Referral Hospital", ""),
    "n4688585624": ("Bati Referral Hospital", ""),
    "w485572642": ("Svay Rieng Provincial Hospital", ""),
    "w374044882": ("Neak Loeung Referral Hospital", ""),
    "w979456715": ("Prey Veng Provincial Hospital", ""),
    "n8217993418": ("Kamchay Mear Referral Hospital", ""),
    "w1037892466": ("Tbong Khmum Cambodia-China Friendship Hospital", ""),
    "n6111233385": ("Tbong Khmum Referral Hospital, Suong", ""),
    "w1300793299": ("Krouch Chhmar Referral Hospital", ""),
    "w162762723": ("Kampong Cham Provincial Hospital", ""),
    "w476113818": ("Cheung Prey Referral Hospital", ""),
    "w538631439": ("Kampong Chhnang Provincial Hospital", ""),
    "w516104179": ("Kratie Provincial Hospital", ""),
    "w257775766": ("Sen Monorom Referral Hospital, Mondulkiri", ""),
    "w488803639": ("Ratanakiri Provincial Hospital, Banlung", ""),
    "n7210910961": ("Baray Referral Hospital", ""),
    "w335201925": ("Kampong Thom Provincial Hospital", ""),
    "w1396132150": ("16 Makara Provincial Hospital, Preah Vihear", ""),
    "w1335866997": ("Sra'aem Hospital, Preah Vihear", ""),
    "n5803618953": ("Choam Khsant Referral Hospital", ""),
    "w1037503417": ("Pursat Provincial Hospital", ""),
    "w318915138": ("Battambang Provincial Hospital", ""),
    "w1468274775": ("Ek Phnom Referral Hospital", ""),
    "n6146761585": ("Thma Koul Referral Hospital", ""),
    "w310793379": ("Serei Saophoan Referral Hospital", ""),
    "w465350888": ("Banteay Chhmar Hospital", ""),
    "w190538954": ("Siem Reap Provincial Hospital", ""),
    "w432206240": ("Royal Angkor International Hospital, Siem Reap", "012 235 888"),
    "w544723808": ("Sotr Nikum Referral Hospital", ""),
    "n539342736": ("Angkor Chum Referral Hospital", ""),
    "n2145618441": ("Oddar Meanchey Provincial Hospital", ""),
    "n2145554970": ("Anlong Veng Hospital", ""),
}


def km(a, b):
    la1, lo1, la2, lo2 = map(math.radians, (*a, *b))
    h = math.sin((la2 - la1) / 2) ** 2 + math.cos(la1) * math.cos(la2) * math.sin((lo2 - lo1) / 2) ** 2
    return 2 * 6371.0 * math.asin(math.sqrt(h))


def utm48n(x, y):
    """UTM zone 48N (WGS84) to latitude and longitude in degrees."""
    a, f, k0 = 6378137.0, 1 / 298.257223563, 0.9996
    e2 = f * (2 - f)
    e1 = (1 - math.sqrt(1 - e2)) / (1 + math.sqrt(1 - e2))
    ep2 = e2 / (1 - e2)
    mu = y / k0 / (a * (1 - e2 / 4 - 3 * e2 ** 2 / 64 - 5 * e2 ** 3 / 256))
    p = (mu + (3 * e1 / 2 - 27 * e1 ** 3 / 32) * math.sin(2 * mu) + (21 * e1 ** 2 / 16 - 55 * e1 ** 4 / 32) * math.sin(4 * mu)
         + 151 * e1 ** 3 / 96 * math.sin(6 * mu))
    n = a / math.sqrt(1 - e2 * math.sin(p) ** 2)
    r = a * (1 - e2) / (1 - e2 * math.sin(p) ** 2) ** 1.5
    t, c, d = math.tan(p) ** 2, ep2 * math.cos(p) ** 2, (x - 500000) / (n * k0)
    lat = p - n * math.tan(p) / r * (d ** 2 / 2 - (5 + 3 * t + 10 * c - 4 * c ** 2 - 9 * ep2) * d ** 4 / 24)
    lon = (d - (1 + 2 * t + c) * d ** 3 / 6) / math.cos(p)
    return math.degrees(lat), 105 + math.degrees(lon)


def fetch(name, url, data=None):
    p = SRC / name
    if not p.exists():
        SRC.mkdir(parents=True, exist_ok=True)
        req = urllib.request.Request(url, data=data, headers={"User-Agent": "hospital-list-script/1.0"})
        p.write_bytes(urllib.request.urlopen(req, timeout=180).read())
    return p


def main():
    osm = json.loads(fetch("osm.json", "https://overpass-api.de/api/interpreter",
                           urllib.parse.urlencode({"data": QUERY}).encode()).read_text(encoding="utf-8"))
    pos = {e["type"][0] + str(e["id"]): (e.get("lat") or e["center"]["lat"], e.get("lon") or e["center"]["lon"]) for e in osm["elements"]}
    missing = [i for i in OSM_PICK if i not in pos]
    assert not missing, f"no longer on the map, check by hand: {missing}"
    rows = [(name, *pos[i], phone) for i, (name, phone) in OSM_PICK.items()]
    picked = list(rows)
    added, near = [], []
    for r in csv.DictReader(open(fetch("moh_referral.csv", MOH), encoding="utf-8-sig")):
        if r["PNAME"] == "Phnom Penh" or r["FACILITNAM"].strip() == "Angkor Chum":
            continue  # the map is complete in Phnom Penh; Angkor Chum's position in this table is about 27 km off
        p = utm48n(*struct.unpack("<dd", bytes.fromhex(r["the_geom"])[9:25]))
        town = r["FACILITNAM"].strip().removesuffix(" Town")
        name = f"{r['PNAME']} Provincial Hospital" if town in ("Provincial Hospital", "Town Hospital") else f"{town} Referral Hospital"
        d, other = min((km(p, q[1:3]), q[0]) for q in picked)
        if d > SAME_KM:
            added.append((name, *p, ""))
        else:
            near.append((round(d, 1), name, other))
    rows += added
    rows.sort(key=lambda r: r[0])
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Made by tools/make_hospitals.py. (c) OpenStreetMap contributors (ODbL); Ministry of Health via Open Development Cambodia (CC BY)\n")
        for name, la, lo, phone in rows:
            f.write(f"{name};{la:.5f};{lo:.5f};{phone}\n")
    print(f"{len(rows)} hospitals -> {OUT} ({len(picked)} from the map, {len(added)} from the ministry list)")
    print("added:", "; ".join(f"{a[0]} {a[1]:.3f},{a[2]:.3f}" for a in added))
    print("same as one on the map:", *sorted(near, reverse=True)[:14], sep="\n  ")


if __name__ == "__main__":
    main()
