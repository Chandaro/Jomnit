"""Pictures, GIFs and videos for the GitHub README (media/). Uses docs/story_data.js (real sim rides run
through the real model) and tools/model_compare.json. Needs matplotlib, Pillow and ffmpeg on PATH.

    python tools/make_media.py
"""
import json, os, shutil, subprocess, tempfile
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Circle, FancyBboxPatch, Polygon
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "media")
os.makedirs(OUT, exist_ok=True)
s = open(os.path.join(ROOT, "docs", "story_data.js"), encoding="utf-8").read()
D = json.loads(s[s.index("{"):s.rindex("}") + 1])

BG, INK, SUB, GRID = "#0f1419", "#e6e9ee", "#8a94a3", "#263040"
RED, GREEN, AMBER, BLUE, ORANGE = "#ef5350", "#43a047", "#ffb300", "#4fa3ff", "#ff8a50"
plt.rcParams.update({"figure.facecolor": BG, "axes.facecolor": BG, "axes.edgecolor": GRID, "text.color": INK,
                     "axes.labelcolor": SUB, "xtick.color": SUB, "ytick.color": SUB, "font.size": 11,
                     "axes.spines.top": False, "axes.spines.right": False, "font.family": "DejaVu Sans"})


def save(fig, name):
    p = os.path.join(OUT, name)
    fig.savefig(p, dpi=110, facecolor=BG)
    plt.close(fig)
    print("wrote", p)


# ------------------------------------------------------------------ alarm logic (same rules as the app)
def run_rules(dec):
    """Per decision: state name. trigger = score > 0.5 three times in a row; confirm = lean > 55 deg for
    1 s within 4 s of the trigger; armed after 0.5 s below 40 deg."""
    out, armed, upr, run3, trig_t, lying, confirmed = [], False, 0, 0, None, 0, None
    for d in dec:
        upr = upr + 1 if d["lean"] < 40 else 0
        if upr >= 5:
            armed = True
        run3 = run3 + 1 if d["s"] > 0.5 else 0
        if confirmed is None:
            if armed and run3 >= 3 and trig_t is None:
                trig_t = d["t"]
            if trig_t is not None:
                lying = lying + 1 if d["lean"] > 55 else 0
                if lying >= 10:
                    confirmed = d["t"]
                elif d["t"] - trig_t > 4:
                    trig_t, lying = None, 0
        if confirmed is not None:
            st = "FALL CONFIRMED: quiet wait, then alarm"
        elif trig_t is not None:
            st = "Model says fall: checking the bike stays down"
        elif not armed:
            st = "Waiting for the bike to be upright"
        else:
            st = "Riding: protected"
        out.append(st)
    return out


# ------------------------------------------------------------------ 1. still charts
def chart_signals():
    fig, axs = plt.subplots(2, 1, figsize=(10, 5.6), sharex=False)
    for ax, key, col in ((axs[0], "pothole", GREEN), (axs[1], "crash", RED)):
        r = D[key]
        t = np.arange(len(r["lean"])) * r["dt"]
        ax.plot(t, r["shake"], color=SUB, alpha=0.45, lw=0.8, label="shaking (g)")
        ax2 = ax.twinx()
        ax2.plot([d["t"] for d in r["dec"]], [d["lean"] for d in r["dec"]], color=col, lw=2.2, label="lean angle (°)")
        ax2.axhline(55, color=col, ls=":", lw=1); ax2.text(0.2, 58, "lying down (55°)", color=col, fontsize=9)
        ax2.set_ylim(-5, 110); ax2.set_ylabel("lean (°)", color=col); ax2.tick_params(colors=col)
        ax2.spines["top"].set_visible(False)
        ax.set_ylabel("shake (g)")
        ax.set_title(r["label"], loc="left", color=INK, fontsize=12, fontweight="bold")
        if r["crashT"] > 0:
            ax.axvline(r["crashT"], color=RED, ls="--", lw=1)
            ax.text(r["crashT"] - 0.3, ax.get_ylim()[1] * 0.85, "crash", color=RED, ha="right")
    axs[1].set_xlabel("time (s)")
    fig.suptitle("A pothole shakes hard but the bike stays up. A crash ends with the bike on its side.",
                 color=INK, fontsize=12, x=0.02, ha="left")
    fig.tight_layout()
    save(fig, "signals_pothole_vs_crash.png")


def chart_compare():
    c = D["compare"]["models"]
    names = ["Lean rule", "Logistic\nregression", "One tree", "Random forest\n30 trees (used)", "Random forest\n150 trees"]
    f1 = [m["f1"] for m in c]; kb = [m["sizeKB"] for m in c]
    fig, ax = plt.subplots(figsize=(10, 4.6))
    cols = [SUB, SUB, SUB, BLUE, SUB]
    b = ax.bar(names, f1, color=cols, width=0.6)
    ax.set_ylim(0.88, 1.0); ax.set_ylabel("moment score (F1)")
    for i, r in enumerate(b):
        ax.text(r.get_x() + r.get_width() / 2, f1[i] + 0.002, f"{f1[i]:.3f}\n{kb[i]:.0f} KB" if kb[i] else f"{f1[i]:.3f}\ntiny",
                ha="center", va="bottom", fontsize=10, color=INK)
    ax.set_title("All five caught 113/113 test crashes with 0/247 false alarms. The 30-tree forest is the best score that still fits a phone easily.",
                 loc="left", fontsize=10.5, color=INK)
    fig.tight_layout()
    save(fig, "model_comparison.png")


def chart_importance():
    imp = D["importance"][::-1]
    fig, ax = plt.subplots(figsize=(9, 4.2))
    ax.barh([i["name"] for i in imp], [i["share"] * 100 for i in imp], color=BLUE)
    for y, i in enumerate(imp):
        ax.text(i["share"] * 100 + 0.4, y, f"{i['share'] * 100:.0f}%", va="center", color=INK, fontsize=10)
    ax.set_xlabel("share of the forest's decisions (%)")
    ax.set_title("What the model looks at most", loc="left", fontsize=12, fontweight="bold", color=INK)
    fig.tight_layout()
    save(fig, "feature_importance.png")


def pipeline():
    fig, ax = plt.subplots(figsize=(11, 2.6)); ax.axis("off"); ax.set_xlim(0, 11); ax.set_ylim(0, 2.6)
    steps = [("Simulator", "6,000+ rides\nUE5 + C++ physics", SUB), ("Training", "1-s moments\nrandom forest", SUB),
             ("Board", "ESP32-C6 + MPU6050\n200 Hz over Bluetooth", BLUE), ("Phone app", "model + 2 checks\nevery 0.1 s", BLUE),
             ("Alert", "quiet wait → siren\n→ Telegram + map", RED)]
    for i, (h, sub, c) in enumerate(steps):
        x = 0.2 + i * 2.18
        ax.add_patch(FancyBboxPatch((x, 0.5), 1.85, 1.6, boxstyle="round,pad=0.02,rounding_size=0.15", fc="#18202b", ec=c, lw=2))
        ax.text(x + 0.92, 1.68, h, ha="center", fontsize=13, fontweight="bold", color=INK)
        ax.text(x + 0.92, 1.0, sub, ha="center", va="center", fontsize=9.5, color=SUB)
        if i < 4:
            ax.annotate("", (x + 2.15, 1.3), (x + 1.88, 1.3), arrowprops=dict(arrowstyle="-|>", color=SUB, lw=1.6))
    save(fig, "pipeline.png")


# ------------------------------------------------------------------ 2. animated replay
def draw_bike(ax, lean_deg, color):
    """Rear view of a rider on a bike, rolled by lean_deg about the tyre contact point."""
    a = np.radians(lean_deg)
    R = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]])
    def tr(pts):
        return (np.array(pts) @ R.T)
    parts = [
        ([(-0.07, 0), (0.07, 0), (0.07, 0.55), (-0.07, 0.55)], "#30363f"),            # tyre
        ([(-0.32, 0.5), (0.32, 0.5), (0.26, 0.85), (-0.26, 0.85)], color),            # body
        ([(-0.18, 0.85), (0.18, 0.85), (0.16, 1.45), (-0.16, 1.45)], "#5b6b80"),       # rider torso
        ([(-0.48, 1.25), (0.48, 1.25), (0.48, 1.31), (-0.48, 1.31)], "#9aa5b4"),       # handlebar
    ]
    for pts, c in parts:
        ax.add_patch(Polygon(tr(pts), closed=True, fc=c, ec="none"))
    hx, hy = tr([(0, 1.62)])[0]
    ax.add_patch(Circle((hx, hy), 0.15, fc="#c9d1dc"))
    sx, sy = tr([(0.0, 0.62)])[0]                                                    # sensor box
    ax.add_patch(Polygon(tr([(-0.07, 0.58), (0.07, 0.58), (0.07, 0.68), (-0.07, 0.68)]), fc="#2bd17e"))


def replay(key, name, step=2):
    r = D[key]
    dec = r["dec"]
    states = run_rules(dec)
    T = np.array([d["t"] for d in dec]); S = np.array([d["s"] for d in dec]); L = np.array([d["lean"] for d in dec])
    tmp = tempfile.mkdtemp()
    idx = list(range(0, len(dec), step))
    hold = idx[-1:] * 15
    for fi, i in enumerate(idx + hold):
        fig = plt.figure(figsize=(9.6, 5.4))
        st = states[i]
        stc = RED if st.startswith("FALL") else AMBER if st.startswith("Model") or st.startswith("Waiting") else GREEN
        fig.text(0.03, 0.93, r["label"], fontsize=15, fontweight="bold", color=INK)
        fig.text(0.03, 0.875, f"t = {T[i]:5.1f} s     lean {L[i]:5.1f}°     fall score {S[i]:.2f}", fontsize=11, color=SUB, family="DejaVu Sans Mono")
        fig.text(0.97, 0.93, st, fontsize=12, fontweight="bold", color=stc, ha="right")
        # bike
        axb = fig.add_axes([0.02, 0.24, 0.3, 0.58]); axb.set_xlim(-1.9, 1.9); axb.set_ylim(-0.15, 2.0); axb.axis("off"); axb.set_aspect("equal")
        axb.plot([-1.9, 1.9], [0, 0], color=SUB, lw=2)
        draw_bike(axb, -min(L[i], 88), ORANGE)
        axb.text(0, -0.13, "rear view (sensor = green box)", ha="center", va="top", fontsize=8.5, color=SUB)
        # traces
        axt = fig.add_axes([0.4, 0.3, 0.53, 0.5])
        axt.plot(T, L / 110, color=ORANGE, lw=1, alpha=0.25)
        axt.plot(T[:i + 1], L[:i + 1] / 110, color=ORANGE, lw=2.2, label="lean angle")
        axt.plot(T, S, color=BLUE, lw=1, alpha=0.2)
        axt.plot(T[:i + 1], S[:i + 1], color=BLUE, lw=2.2, label="fall score")
        axt.axhline(0.5, color=BLUE, ls=":", lw=1); axt.text(T[0], 0.52, "score 0.5", color=BLUE, fontsize=8)
        axt.axhline(55 / 110 + 0.002, color=ORANGE, ls="--", lw=0.8, alpha=0.6)
        axt.text(T[-1], 55 / 110 - 0.07, "lying down = lean over 55°", color=ORANGE, fontsize=8, ha="right")
        axr = axt.twinx(); axr.set_ylim(-0.03 * 110, 1.05 * 110); axr.set_yticks([0, 55, 110]); axr.set_yticklabels(["0°", "55°", "110°"])
        axr.tick_params(colors=ORANGE); axr.spines["top"].set_visible(False)
        axt.axvline(T[i], color=INK, lw=0.8, alpha=0.6)
        axt.set_ylim(-0.03, 1.05); axt.set_xlim(T[0], T[-1]); axt.set_yticks([0, 0.5, 1]); axt.set_xlabel("time (s)")
        axt.legend(loc="upper left", frameon=False, fontsize=9, labelcolor=INK)
        # votes
        v = dec[i]["v"]
        axv = fig.add_axes([0.4, 0.05, 0.53, 0.12]); axv.axis("off"); axv.set_xlim(-0.5, 29.5); axv.set_ylim(-1, 1.6)
        for k, p in enumerate(v):
            c = RED if p > 0.5 else GREEN
            alpha = 0.35 + 0.65 * abs(p - 0.5) * 2
            axv.add_patch(Circle((k, 0.35), 0.38, fc=c, alpha=alpha, ec="none"))
        n = sum(1 for p in v if p > 0.5)
        axv.text(-0.5, 1.35, f"30 trees vote: {n} say fall (red), {30 - n} say no fall (green)", fontsize=9.5, color=SUB)
        fig.savefig(os.path.join(tmp, f"f{fi:04d}.png"), dpi=100, facecolor=BG)
        plt.close(fig)
    fps = 10
    mp4 = os.path.join(OUT, name + ".mp4"); gif = os.path.join(OUT, name + ".gif")
    ff = shutil.which("ffmpeg") or "ffmpeg"
    subprocess.run([ff, "-y", "-loglevel", "error", "-framerate", str(fps), "-i", os.path.join(tmp, "f%04d.png"),
                    "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "23", mp4], check=True)
    subprocess.run([ff, "-y", "-loglevel", "error", "-framerate", str(fps), "-i", os.path.join(tmp, "f%04d.png"),
                    "-vf", "scale=720:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=96[p];[b][p]paletteuse=dither=bayer",
                    gif], check=True)
    shutil.rmtree(tmp)
    print("wrote", mp4, os.path.getsize(mp4) // 1024, "KB;", gif, os.path.getsize(gif) // 1024, "KB")


def sim_pictures():
    for src, dst in (("showroom.png", "sim_showroom.jpg"), ("cambodia_view.png", "sim_cambodia_road.jpg")):
        p = os.path.join(ROOT, src)
        if os.path.exists(p):
            im = Image.open(p).convert("RGB"); im.thumbnail((1280, 1280))
            im.save(os.path.join(OUT, dst), quality=86); print("wrote", dst)


if __name__ == "__main__":
    pipeline(); chart_signals(); chart_compare(); chart_importance(); sim_pictures()
    # crash: start a few seconds before it; pothole: whole ride
    c = D["crash"]; c["dec"] = [d for d in c["dec"] if d["t"] >= c["crashT"] - 12]
    replay("crash", "replay_crash")
    replay("pothole", "replay_pothole", step=3)


# ------------------------------------------------------------------ 3. simulator dataset charts
def sim_charts(folder=os.path.join(ROOT, "data", "kh1")):
    import csv, collections
    rows = list(csv.DictReader(open(os.path.join(folder, "episodes.csv"))))
    crashed = lambda r: r["crash_type"] != "none"
    nice = lambda s: s.replace("_", " ")
    # scenarios: how often each ends in a crash vs the rider saves it
    by = collections.defaultdict(lambda: [0, 0])
    for r in rows:
        sc = r["scenario"].replace("_lost", "")
        by[sc][0 if crashed(r) else 1] += 1
    top = sorted(by.items(), key=lambda kv: -sum(kv[1]))[:18][::-1]
    fig, ax = plt.subplots(figsize=(10, 6.4))
    y = np.arange(len(top))
    c = np.array([v[0] for _, v in top]); s = np.array([v[1] for _, v in top])
    ax.barh(y, c, color=RED, label="crashed")
    ax.barh(y, s, left=c, color=GREEN, alpha=0.8, label="rode on / saved it")
    ax.set_yticks(y); ax.set_yticklabels([nice(k) for k, _ in top], fontsize=9.5)
    ax.set_xlabel("rides"); ax.legend(frameon=False, labelcolor=INK, loc="lower right")
    ax.set_title(f"{len(rows):,} simulated rides on Cambodian roads ({sum(float(r['duration_s']) for r in rows) / 3600:.0f} h): what happened",
                 loc="left", fontsize=12, fontweight="bold", color=INK)
    fig.tight_layout(); save(fig, "sim_scenarios.png")

    # randomisation: bikes, sensor mount, crash types, weather
    fig, axs = plt.subplots(1, 4, figsize=(13, 3.6))
    def bars(ax, cnt, title, col):
        k = [a for a, _ in cnt]; v = [b for _, b in cnt]
        ax.bar(range(len(k)), v, color=col); ax.set_xticks(range(len(k))); ax.set_xticklabels(k, rotation=30, ha="right", fontsize=9)
        ax.set_title(title, fontsize=11, color=INK, loc="left")
    bars(axs[0], collections.Counter(r["bike"].split("/")[0] for r in rows).most_common(), "bike type", BLUE)
    bars(axs[1], collections.Counter(r["bike"].split("/")[1] for r in rows).most_common(), "sensor mounted on", "#2bd17e")
    bars(axs[2], [(k, v) for k, v in collections.Counter(r["crash_type"] for r in rows if crashed(r)).most_common()], "crash type", RED)
    bars(axs[3], [("dry", sum(r["wet"] == "0" for r in rows)), ("wet", sum(r["wet"] == "1" for r in rows))], "road", AMBER)
    fig.suptitle("Every ride is different (domain randomisation), so the model can't memorise one bike", x=0.01, ha="left", color=INK, fontsize=12, fontweight="bold")
    fig.tight_layout(); save(fig, "sim_randomisation.png")

    # crash speed vs lean
    cr = [r for r in rows if crashed(r)]
    fig, ax = plt.subplots(figsize=(8, 4.6))
    for t, col in (("lowside", RED), ("obstacle", AMBER), ("tipover", BLUE), ("highside", "#c77dff")):
        pts = [(float(r["crash_speed_mps"]) * 3.6, float(r["crash_lean_deg"])) for r in cr if r["crash_type"] == t]
        if pts:
            a = np.array(pts); ax.scatter(a[:, 0], a[:, 1], s=9, alpha=0.6, color=col, label=f"{t} ({len(pts)})")
    ax.set_xlabel("speed at the crash (km/h)"); ax.set_ylabel("lean when it started (°)")
    ax.legend(frameon=False, labelcolor=INK, markerscale=2)
    ax.set_title("Crashes are not scripted: speed and lean come out of the physics", loc="left", fontsize=12, fontweight="bold", color=INK)
    fig.tight_layout(); save(fig, "sim_crash_scatter.png")

    # one example signature per crash type
    fig, axs = plt.subplots(2, 2, figsize=(11, 5.6))
    for ax, t in zip(axs.flat, ("lowside", "obstacle", "tipover", "highside")):
        r = next((r for r in rows if r["crash_type"] == t and float(r["crash_t"]) > 8), None)
        if r is None:
            ax.axis("off"); continue
        d = np.loadtxt(os.path.join(folder, r["file"]), delimiter=",", skiprows=1, usecols=(0, 1, 2, 3, 9))
        ct = float(r["crash_t"]); m = (d[:, 0] > ct - 4) & (d[:, 0] < ct + 4)
        tt = d[m, 0] - ct
        ax.plot(tt, np.linalg.norm(d[m, 1:4], axis=1), color=SUB, lw=0.6, alpha=0.6)
        a2 = ax.twinx(); a2.plot(tt, np.abs(d[m, 4]), color=RED, lw=2); a2.set_ylim(0, 110); a2.tick_params(colors=RED)
        a2.spines["top"].set_visible(False)
        ax.axvline(0, color=RED, ls="--", lw=1)
        ax.set_title(f"{t}: {nice(r['scenario'])}", loc="left", fontsize=10.5, color=INK)
        ax.set_ylabel("shake (g)", fontsize=9)
    axs[1, 0].set_xlabel("seconds from the crash"); axs[1, 1].set_xlabel("seconds from the crash")
    fig.suptitle("What each crash type looks like to the sensor (grey: shaking, red: lean °)", x=0.01, ha="left", color=INK, fontsize=12, fontweight="bold")
    fig.tight_layout(); save(fig, "sim_crash_types.png")
