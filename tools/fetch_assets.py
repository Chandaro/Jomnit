"""Download the CC0 Poly Haven assets used by the Unreal world into assets_src/<id>/.
   python -I tools/fetch_assets.py
Textures: 2k JPG diffuse / normal (OpenGL) / roughness. HDRI: 4k .hdr. Models: glTF 1k.
Source: https://polyhaven.com (all CC0)."""
import json
import os
import sys
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets_src")
TEXTURES = ["asphalt_02", "leafy_grass", "concrete_pavement", "beige_wall_001", "brick_wall_003"]
HDRIS = ["kloofendal_48d_partly_cloudy_puresky"]
MODELS = ["island_tree_01", "concrete_road_barrier"]
UA = {"User-Agent": "MotoFallSim-asset-fetch"}


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r:
        return json.load(r)


def download(url, dest):
    if os.path.exists(dest):
        return 0
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=300) as r, open(dest + ".part", "wb") as f:
        n = 0
        while True:
            b = r.read(1 << 20)
            if not b:
                break
            f.write(b); n += len(b)
    os.replace(dest + ".part", dest)
    return n


total = 0
for tid in TEXTURES:
    files = get_json(f"https://api.polyhaven.com/files/{tid}")
    for key, name in (("Diffuse", "diff"), ("nor_gl", "nor"), ("Rough", "rough")):
        u = files[key]["2k"]["jpg"]["url"]
        total += download(u, os.path.join(ROOT, tid, f"{tid}_{name}.jpg"))
    print("texture", tid, flush=True)
for hid in HDRIS:
    files = get_json(f"https://api.polyhaven.com/files/{hid}")
    total += download(files["hdri"]["4k"]["hdr"]["url"], os.path.join(ROOT, hid, f"{hid}.hdr"))
    print("hdri", hid, flush=True)
for mid in MODELS:
    files = get_json(f"https://api.polyhaven.com/files/{mid}")
    g = files["gltf"]["1k"]["gltf"]
    total += download(g["url"], os.path.join(ROOT, mid, os.path.basename(g["url"])))
    for rel, inc in g.get("include", {}).items():
        dest = os.path.normpath(os.path.join(ROOT, mid, rel))
        if not dest.startswith(os.path.normpath(os.path.join(ROOT, mid))):
            sys.exit(f"refusing path outside the asset folder: {rel}")
        total += download(inc["url"], dest)
    print("model", mid, flush=True)
print(f"downloaded {total / 1e6:.1f} MB into {os.path.normpath(ROOT)}")
