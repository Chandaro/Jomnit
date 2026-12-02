#define _CRT_SECURE_NO_WARNINGS
// Console front-end for the simulation core (no Unreal needed).
//   simtest probe <seed> [crashprob]             one episode, prints the state every 0.5 s
//   simtest gen <outdir> <episodes> <seed> [crashprob] [threads]   writes ep_*.csv + episodes.csv
#include "../Source/MotoFallSim/Core/Sim.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <chrono>

using namespace moto;
static bool gCambodia = false; // --cambodia anywhere on the command line

static void Probe(uint64_t genSeed, int index, double crashProb, double cityShare = 0.65)
{
	World w; w.cambodia = gCambodia; w.Generate(genSeed * 7919 + 17);
	Episode ep; ep.Start(w, genSeed * 1000003ull + (uint64_t)index, crashProb, cityShare);
	std::printf("scenario %s wet=%d mu=%.2f abs=%d latAcc=%.1f maxLean=%.0f\n", ep.res.scenario.c_str(), (int)w.wet, w.muDry, (int)ep.moto.P.abs, ep.rider.st.latAcc, Deg(ep.rider.st.maxLean));
	std::vector<std::string> lines;
	double firstRearSlide = -1;
	char buf[400];
	while (!ep.done)
	{
		ep.Step();
		const Moto& m = ep.moto;
		const Rider& r = ep.rider;
		const PathPt& p = r.path[(size_t)r.idx];
		double fx = std::cos(m.Heading()), fy = std::sin(m.Heading());
		double lat = -(p.x - m.X.x) * fy + (p.y - m.X.y) * fx;
		std::snprintf(buf, sizeof(buf), "t=%6.2f v=%5.1f lean=%6.1f tgt=%6.1f steer=%5.1f pathK=%6.3f latErr=%5.2f thr=%.2f bF=%.2f bR=%.2f feet=%d FzF=%5.0f FzR=%5.0f sat=%d%d lock=%d%d surfF=%s surfR=%s obst=%d body=%d x=%.1f y=%.1f",
			ep.t, m.Speed(), Deg(m.Lean()), Deg(r.phiTarget), Deg(m.steer), p.k, lat, m.ctl.throttle, m.ctl.brakeF, m.ctl.brakeR, (int)m.ctl.feetDown,
			m.wf.Fz, m.wr.Fz, (int)m.wf.saturated, (int)m.wr.saturated, (int)m.wf.locked, (int)m.wr.locked, SurfaceName(m.wf.surf), SurfaceName(m.wr.surf), m.obstacleKind, (int)m.bodyContact, m.X.x, m.X.y);
		lines.push_back(buf);
		if (firstRearSlide < 0 && ep.t > 2 && m.wr.saturated) firstRearSlide = ep.t + 1.5;
	}
	size_t n = lines.size();
	double tc = ep.res.confirmT > 0 ? ep.res.confirmT : (firstRearSlide > 0 ? firstRearSlide : ep.t);
	size_t i0 = (size_t)std::max(0.0, (tc - 3.0) / 0.005), i1 = std::min(n, (size_t)((tc + 0.3) / 0.005));
	for (size_t i = i0; i < i1; i += 10) std::printf("%s\n", lines[i].c_str());
	std::printf("result: scenario=%s crash=%s crashT=%.2f confirm=%.2f nearFalls=%d dur=%.1f tilt=%.0f\n", ep.res.scenario.c_str(),
		ep.res.crashType.c_str(), ep.res.crashT, ep.res.confirmT, ep.res.nearFalls, ep.res.duration, ep.res.finalTilt);
}

static void Gen(const std::string& out, int episodes, uint64_t seed, double crashProb, int threads, double cityShare)
{
	World base; base.cambodia = gCambodia; base.Generate(seed * 7919 + 17);
	std::string meta = "episode,file,scenario,crash_type,crash_t,confirm_t,crash_speed_mps,crash_lean_deg,final_tilt_deg,duration_s,near_falls,wet,mu,trail,bike\n";
	std::vector<std::string> rows(episodes);
	std::atomic<int> next{ 0 }, doneCount{ 0 };
	std::mutex io;
	auto t0 = std::chrono::steady_clock::now();
	auto work = [&]()
	{
		World w = base;
		for (;;)
		{
			int i = next++;
			if (i >= episodes) break;
			Episode ep; ep.Start(w, seed * 1000003ull + (uint64_t)i, crashProb, cityShare);
			while (!ep.done) ep.Step();
			char name[64]; std::snprintf(name, sizeof(name), "ep_%05d.csv", i);
			std::string path = out + "/" + name;
			if (FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(ep.csv.data(), 1, ep.csv.size(), f); std::fclose(f); }
			char row[512];
			std::snprintf(row, sizeof(row), "%d,%s,%s,%s,%.3f,%.3f,%.2f,%.1f,%.1f,%.2f,%d,%d,%.2f,%d,%s\n", i, name, ep.res.scenario.c_str(), ep.res.crashType.c_str(),
				ep.res.crashT, ep.res.confirmT, ep.res.crashSpeed, ep.res.crashLean, ep.res.finalTilt, ep.res.duration, ep.res.nearFalls, (int)ep.res.wet, ep.res.mu, (int)ep.res.trail, ep.res.bike.c_str());
			rows[(size_t)i] = row;
			int d = ++doneCount;
			std::lock_guard<std::mutex> lk(io);
			std::printf("[%d/%d] %-22s -> %-8s %.1fs\n", d, episodes, ep.res.scenario.c_str(), ep.res.crashType.c_str(), ep.res.duration);
		}
	};
	std::vector<std::thread> pool;
	for (int i = 0; i < threads; ++i) pool.emplace_back(work);
	for (auto& th : pool) th.join();
	for (auto& r : rows) meta += r;
	std::string mp = out + "/episodes.csv";
	if (FILE* f = std::fopen(mp.c_str(), "wb")) { std::fwrite(meta.data(), 1, meta.size(), f); std::fclose(f); }
	double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::printf("done: %d episodes in %.0f s\n", episodes, secs);
}

// Open-loop steering test on a flat city straight: does steering left make the bike lean right?
static void SteerTest(double speed, double steerDeg)
{
	World w; w.Generate(1234); w.cars.clear();
	Moto m; m.Reset(w, -240, -300 - 1.75, 0.0, speed);
	for (int k = 0; k < 400; ++k)
	{
		double t = k * 0.005;
		m.ctl.steerTarget = (t > 0.2 && t < 0.5) ? Rad(steerDeg) : 0.0;
		m.ctl.throttle = 0.15;
		m.Step(w, 0.005);
		if (k % 20 == 0)
			std::printf("t=%.2f steer=%5.2f lean=%6.2f rollrate=%7.2f yawrate=%6.2f v=%.1f FyF=%6.0f FyR=%6.0f\n", t, Deg(m.steer), Deg(m.Lean()), Deg(m.wB.x), Deg(m.wB.z), m.Speed(), m.wf.Fy, m.wr.Fy);
	}
}

// Closed-loop roll test: hold a target lean from a disturbed start. Prints the RMS error per speed.
static void HoldTest(double wn)
{
	World w; w.flat = true;
	for (double speed : { 3.0, 6.0, 10.0, 15.0, 22.0, 30.0 })
		for (double tgt : { 0.0, 20.0, -35.0 })
		{
			Moto m; m.Reset(w, 0, 0, 0.0, speed, Rad(3));
			double ri = 0, err2 = 0, maxErr = 0; int n = 0; bool fell = false;
			for (int k = 0; k < 800 && !fell; ++k)
			{
				double t = k * 0.005;
				double phid = t > 0.5 ? Rad(tgt) : 0.0;
				m.ctl.steerTarget = Clamp(SteerLaw(m, phid, ri, wn, 0.005), -0.6, 0.6);
				double drag = 0.5 * 1.2 * m.P.CdA * speed * speed + m.P.crr * m.mass * kG;
				m.ctl.throttle = Clamp((drag + 400 * (speed - m.ForwardSpeed())) / m.P.driveForceMax, 0.0, 1.0);
				m.Step(w, 0.005);
				if (m.bodyContact) fell = true;
				if (t > 2.5) { double e = Deg(m.Lean()) - tgt; err2 += e * e; maxErr = std::max(maxErr, std::fabs(e)); ++n; }
			}
			std::printf("v=%4.0f target=%5.0f  %s  rms=%5.2f max=%5.2f  final lean=%6.1f\n", speed, tgt, fell ? "FELL" : "ok  ",
				n ? std::sqrt(err2 / n) : 99.0, maxErr, Deg(m.Lean()));
		}
}

// Road height around a point: simtest ground <genSeed> <x> <y>
static void GroundProbe(uint64_t genSeed, double x, double y)
{
	World w; w.cambodia = gCambodia; w.Generate(genSeed * 7919 + 17);
	for (int j = 3; j >= -3; --j)
	{
		for (int i = -3; i <= 3; ++i)
		{
			Ground g = w.GroundAt(x + i * 0.5, y + j * 0.5);
			std::printf("%7.3f%c ", g.z, SurfaceName(g.surf)[0]);
		}
		std::printf("\n");
	}
}

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
		if (std::strcmp(argv[i], "--cambodia") == 0) { gCambodia = true; for (int k = i; k + 1 < argc; ++k) argv[k] = argv[k + 1]; --argc; break; }
	if (argc >= 5 && std::strcmp(argv[1], "ground") == 0) { GroundProbe(std::strtoull(argv[2], nullptr, 10), std::atof(argv[3]), std::atof(argv[4])); return 0; }
	if (argc >= 2 && std::strcmp(argv[1], "hold") == 0)
	{
		if (argc > 3) gSteer.eta = std::atof(argv[3]);
		if (argc > 4) gSteer.zeta = std::atof(argv[4]);
		if (argc > 5) gSteer.ki = std::atof(argv[5]);
		HoldTest(argc > 2 ? std::atof(argv[2]) : 3.0); return 0;
	}
	if (argc >= 4 && std::strcmp(argv[1], "steer") == 0) { SteerTest(std::atof(argv[2]), std::atof(argv[3])); return 0; }
	if (argc >= 4 && std::strcmp(argv[1], "probe") == 0)
	{
		Probe(std::strtoull(argv[2], nullptr, 10), std::atoi(argv[3]), argc > 4 ? std::atof(argv[4]) : 0.0, argc > 5 ? std::atof(argv[5]) : 0.65);
		return 0;
	}
	if (argc >= 5 && std::strcmp(argv[1], "gen") == 0)
	{
		Gen(argv[2], std::atoi(argv[3]), std::strtoull(argv[4], nullptr, 10), argc > 5 ? std::atof(argv[5]) : 0.5,
			argc > 6 ? std::atoi(argv[6]) : (int)std::max(1u, std::thread::hardware_concurrency() - 2), argc > 7 ? std::atof(argv[7]) : 0.65);
		return 0;
	}
	std::printf("usage: simtest probe <seed> [crashprob] | simtest gen <outdir> <episodes> <seed> [crashprob] [threads]\n");
	return 1;
}
