// Compares the simulator with textbook physics. Every "theory" value is worked out here from a formula,
// not taken from the simulator's result. Build and run: tools\physics_check.cmd
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <complex>
#include <algorithm>
#include <functional>
#include <unordered_map>
#include <cstdint>
#define private public   // read the inertia and the road profile
#include "../Source/MotoFallSim/Core/Sim.h"
#undef private
using namespace moto;

static int bad = 0;
static void Row(const char* what, double sim, double theory, const char* unit, double tolPct)
{
	const double e = 100.0 * (sim - theory) / theory; const bool ok = std::fabs(e) <= tolPct; bad += !ok;
	std::printf("%-58s %9.3f %9.3f %-5s %+6.1f%%  (limit %2.0f%%)  %s\n", what, sim, theory, unit, e, tolPct, ok ? "ok" : "DIFFERENT");
}
static void Yes(const char* what, bool ok) { bad += !ok; std::printf("%-58s %s\n", what, ok ? "ok" : "DIFFERENT"); }
static void Ride(Moto& m, const World& w, double v, double lean, double& ri, double dt = 0.005)
{
	m.ctl.steerTarget = Clamp(SteerLaw(m, Rad(lean), ri, 3.0, dt), -0.6, 0.6);
	const double drag = 0.5 * 1.2 * m.P.CdA * v * v + m.P.crr * m.mass * kG;
	m.ctl.throttle = Clamp((drag + 400 * (v - m.ForwardSpeed())) / m.P.driveForceMax, 0.0, 1.0);
	m.Step(w, dt);
}

int main()
{
	World w; w.flat = true;
	std::printf("%-58s %9s %9s\n", "", "simulator", "theory");

	{	// standing still: gravity and the weight on each wheel
		Moto m; m.Reset(w, 0, 0, 0, 0); m.ctl.feetDown = true; ImuSample s; V3 a; double ff = 0, fr = 0;
		for (int k = 0; k < 1000; ++k) { s = m.Step(w, 0.005); if (k >= 800) { a += s.acc * (1 / 200.0); ff += m.wf.Fz / 200; fr += m.wr.Fz / 200; } }
		Row("Standing still: sensor reads gravity", a.Len() / kG, 1.0, "g", 1);
		Row("Standing still: weight on both wheels = mass x gravity", ff + fr, m.mass * kG, "N", 1);
		Row("Standing still: share on the front wheel", ff / (ff + fr), m.cg.x / m.P.wheelbase, "", 3);
	}
	{	// in the air the sensor must read zero
		Moto m; m.Reset(w, 0, 0, 0, 0); m.X.z += 5; m.wf.s = m.wr.s = 0; ImuSample s; // wheels already hanging down
		 double z0 = m.X.z; 
		for (int k = 0; k < 100; ++k) s = m.Step(w, 0.005);
		Yes("Free fall: sensor reads less than 0.02 g", s.acc.Len() / kG < 0.02);
		Row("Free fall: drop in 0.5 s = g t^2 / 2", z0 - m.X.z, 0.5 * kG * 0.25, "m", 1);
	}
	for (double v : { 8.0, 15.0, 25.0 })
		for (double lean : { 20.0, 35.0 })
		{	// steady turn: tan(lean of the line wheels -> centre of mass) = v^2 / (g R), plus the wheels' gyroscopic moment
			Moto m; m.Reset(w, 0, 0, 0, v); double ri = 0, acc = 0, th = 0; int n = 0; double h0 = 0;
			for (int k = 0; k < 2400; ++k)
			{
				Ride(m, w, v, k < 100 ? 0 : lean, ri);
				const double h = m.Heading(); double dh = h - h0; h0 = h;
				while (dh > kPi) dh -= 2 * kPi; while (dh < -kPi) dh += 2 * kPi;
				if (k < 1600) continue;
				const double yaw = std::fabs(dh) / 0.005, sp = m.Speed();   // circle: lateral acceleration = v x yaw rate
				acc += sp * yaw / kG;
				// moments about the line through both contact points: m g y = m a z + gyro + (Iz - Iy) yaw^2 sin cos
				const V3 c = (m.wf.contact * m.wf.Fz + m.wr.contact * m.wr.Fz) * (1 / (m.wf.Fz + m.wr.Fz)), d = m.X - c;
				const double hd = m.Heading(), y = std::fabs(-d.x * std::sin(hd) + d.y * std::cos(hd)), phi = std::fabs(m.Lean());
				const double gyro = (m.P.IwF * m.wf.w + m.P.IwR * m.wr.w) * yaw * std::cos(phi);
				const double cent = (m.I.m[2][2] - m.I.m[1][1]) * yaw * yaw * std::sin(phi) * std::cos(phi);
				th += (m.mass * kG * y - gyro + cent) / (m.mass * d.z) / kG; ++n;
			}
			char t[90]; std::snprintf(t, 90, "Steady turn at %.0f km/h leaning %.0f deg: side force", v * 3.6, lean);
			Row(t, acc / n, th / n, "g", 5);
		}
	{	// countersteering
		Moto m; m.Reset(w, 0, 0, 0, 12);
		for (int k = 0; k < 100; ++k) { m.ctl.throttle = .1; m.ctl.steerTarget = k > 20 ? Rad(2) : 0; m.Step(w, 0.005); }
		Yes("Countersteer: bars to the left make the bike lean right", m.Lean() > Rad(1));
	}
	{	// coasting: air drag and rolling resistance
		Moto m; m.Reset(w, 0, 0, 0, 25); double v1 = 0, v2 = 0;
		for (int k = 0; k <= 400; ++k) { m.ctl.steerTarget = 0; m.ctl.throttle = 0; m.Step(w, 0.005); if (k == 100) v1 = m.Speed(); if (k == 400) v2 = m.Speed(); }
		const double vm = (v1 + v2) / 2, me = m.mass + m.P.IwF / (m.P.Rf * m.P.Rf) + m.P.IwR / (m.P.Rr * m.P.Rr);
		Row("Coasting at 90 km/h: slowing down from air and tyres", (v1 - v2) / 1.5, (0.5 * 1.2 * m.P.CdA * vm * vm + m.P.crr * m.mass * kG) / me, "m/s2", 5);
	}
	{	// rear wheel locked: friction (80-100 % of the peak when sliding) x load on that wheel
		Moto m; m.P.abs = false; m.Reset(w, 0, 0, 0, 15); double f = 0, th = 0; int n = 0;
		for (int k = 0; k < 160; ++k) { m.ctl.steerTarget = 0; m.ctl.brakeR = 1; m.Step(w, 0.005); if (k > 60 && m.wr.locked) { f += -m.wr.Fx; th += m.wr.mu * m.wr.Fz; ++n; } }
		Yes("Rear wheel locked: skids with 80 to 100 % of the peak grip", n && f / th > 0.79 && f / th < 1.0);
	}
	{	// hardest stop can't beat the tyres or lift the rear wheel
		Moto m; m.Reset(w, 0, 0, 0, 50 / 3.6); double ri = 0; int k = 0; 
		for (; k < 2000 && m.ForwardSpeed() > 1; ++k) { m.ctl.steerTarget = Clamp(SteerLaw(m, 0, ri, 3.0, .005), -.6, .6); m.ctl.throttle = 0; m.ctl.brakeF = .8; m.ctl.brakeR = .5; m.Step(w, 0.005); }
		const double d = (50 / 3.6 - 1) / (k * .005); const double lim = std::min(w.muDry, (m.P.wheelbase - m.cg.x) / m.cg.z);
		std::printf("   hard stop from 50 km/h: %.2f g, physical limit %.2f g\n", d / kG, lim);
		Yes("Hard braking with ABS: more than 0.5 g, below the limit", d / kG > .5 && d / kG < lim);
	}
	{	// tip-over at rest: an upside-down pendulum on rolling tyres. Small leans grow as cosh(k t)
		Moto m; m.Reset(w, 0, 0, 0, 0, Rad(1)); double t1 = 0, t2 = 0, l = 0;
		for (int k = 0; k < 2000 && !t2; ++k) { m.ctl.steerTarget = 0; m.Step(w, 0.005); l = std::fabs(Deg(m.Lean())); if (!t1 && l > 3) t1 = (k + 1) * .005; if (l > 9) t2 = (k + 1) * .005; }
		const double rc = (m.P.crownF + m.P.crownR) / 2, h = m.cg.z;
		const double g = std::sqrt(m.mass * kG * (h - rc) / (m.I.m[0][0] + m.mass * h * h));
		Row("Tipping over at a stop: time from 3 to 9 deg of lean", t2 - t1, (std::acosh(9.0) - std::acosh(3.0)) / g, "s", 10);
	}
	{	// sliding on its side: v^2 / (2 mu g)
		Moto m; m.Reset(w, 0, 0, 0, 14, Rad(75)); m.DropRider(); m.X.z += 0.05; 
		double x0 = 0, y0 = 0, v0 = 0; 
		for (int k = 0; k < 3000; ++k) { m.Step(w, 0.005); if (k == 100) { x0 = m.X.x; y0 = m.X.y; v0 = m.Speed(); } if (k > 100 && m.Speed() < .05) break; }
		const double dist = std::hypot(m.X.x - x0, m.X.y - y0);
		std::printf("   slid %.1f m from %.1f m/s: average friction %.2f\n", dist, v0, v0 * v0 / (2 * kG * dist));
		Row("Sliding on its side: distance = v^2 / (2 x 0.45 x g)", dist, v0 * v0 / (2 * 0.45 * kG), "m", 20);
	}
	{	// road roughness: measure the spectrum of the generated roads and compare it with ISO 8608
		const double c[5] = { 16e-6, 64e-6, 256e-6, 1024e-6, 4096e-6 }; double g[5] = {}, slope = 0; int cnt[5] = {}, ns = 0;
		for (int seed = 1; seed <= 3; ++seed)
		{
			World r; r.cambodia = true; r.Generate(seed * 7919 + 17);
			for (const Edge& e : r.edges)
			{
				const size_t N = e.prof1.size(); if (N < 4000) continue;          // 200 m or longer
				double sx = 0, sy = 0, sxx = 0, sxy = 0, lg = 0; int nb = 0;
				for (double n0 = 0.08; n0 < 4; n0 *= 1.6)
				{	// average power in a band
					const double L = N * World::kProfDs; double p = 0; int q = 0; const int a = (int)(n0 * L), b = (int)(n0 * 1.6 * L), step = 1; // the road is a sum of single waves, so every frequency must be counted
					for (int i = a; i < b; i += step)
					{
						std::complex<double> s(0, 0), ph(1, 0), rot = std::polar(1.0, -2 * kPi * i / (double)N); double wsum = 0;
						for (size_t k = 0; k < N; ++k) { const double wd = .5 - .5 * std::cos(2 * kPi * k / N); s += wd * e.prof1[k] * ph; ph *= rot; wsum += wd * wd; }
						p += 2 * std::norm(s) * World::kProfDs / wsum; ++q;
					}
					const double nc = n0 * std::sqrt(1.6), G = p / q; const double X = std::log(nc), Y = std::log(G);
					sx += X; sy += Y; sxx += X * X; sxy += X * Y; ++nb; lg += std::log(G * nc * nc / 0.01);
				}
				slope += (nb * sxy - sx * sy) / (nb * sxx - sx * sx); ++ns;
				g[e.iso] += lg / nb; ++cnt[e.iso];
			}
		}
		for (int i = 0; i < 5; ++i) if (cnt[i])
		{
			const double G = std::exp(g[i] / cnt[i]);
			char t[90]; std::snprintf(t, 90, "Road class %c, %d roads: roughness (ISO band %.0f to %.0f)", 'A' + i, cnt[i], c[i] * 5e5, c[i] * 2e6);
			std::printf("%-58s %9.1f %9.1f 1e-6 m3  %s\n", t, G * 1e6, c[i] * 1e6, G > c[i] / 2 && G < c[i] * 2 ? "ok" : (++bad, "DIFFERENT"));
		}
		Row("Roads: how roughness falls with wavelength (ISO: -2)", slope / ns, -2.0, "", 10);
	}
	std::printf("\n%s\n", bad ? "SOME CHECKS ARE DIFFERENT" : "All checks agree.");
	return bad;
}
