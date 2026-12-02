#include "Sim.h"
#include <cstdio>

namespace moto
{
// ====================================================================== Rider

SteerGains gSteer;

double SteerLaw(const Moto& m, double phid, double& rollInt, double wn, double dt)
{
	const SteerGains& g = gSteer;
	const double v = std::max(0.0, m.ForwardSpeed());
	const double phi = m.Lean(), phidot = m.wB.x;
	const double Kp = wn * wn, Kd = 2 * g.zeta * wn;
	const double veff = std::max(v, g.vMin);
	rollInt = Clamp(rollInt + (phi - phid) * dt, -1.0, 1.0);
	if (v < 2.0) rollInt *= 0.98;
	// Balanced-turn feed-forward + 2nd-order roll control through the steering (countersteer)
	return m.P.wheelbase / (g.eta * veff * veff * std::cos(m.P.caster))
		* (-kG * phi - std::max(0.4, m.cg.z) * (Kp * (phi - phid) + Kd * phidot + g.ki * Kp * rollInt));
}

void Rider::Init(const World& w, Rng& r, int edge, int dir, double s0, double lane)
{
	rng = &r;
	curEdge = edge; curDir = dir; laneOff = lane;
	path.clear(); idx = 0;
	stopWait = -1; hazardSince = -1; emergency = false;
	grabFrontAt = grabRearAt = rearReleaseAt = -1; feetFail = false; driftTarget = 0; grabStart = -1; grabWhenUpright = false; rollInt = 0;
	forceSteerAt = -1; forceSteer = 0; forceThrottleAt = -1; forceThrottleDur = 0;
	const Edge& E = w.edges[edge];
	double cum = 0;
	for (double s = s0; s <= E.length; s += 1.0)
	{
		double x, y, h; w.LanePos(edge, dir, s, laneOff, x, y, h);
		if (!path.empty()) cum += std::hypot(x - path.back().x, y - path.back().y);
		path.push_back({ x, y, cum, E.speedLimit, 0, edge, false });
	}
	ComputeCurvature(2); // the starting road too (country roads are long and curvy)
	Extend(w);
}

int Rider::NextCurve(double kMin, double minAhead, double maxAhead) const
{
	if (path.empty()) return -1;
	double s0 = path[idx].s;
	for (size_t j = idx; j < path.size(); ++j)
	{
		double d = path[j].s - s0;
		if (d > maxAhead) break;
		if (d >= minAhead && std::fabs(path[j].k) > kMin) return (int)j;
	}
	return -1;
}

void Rider::ComputeCurvature(size_t k0)
{
	std::vector<double> kr(path.size(), 0.0);
	for (size_t i = std::max<size_t>(2, k0); i + 2 < path.size(); ++i)
	{
		double h1 = std::atan2(path[i].y - path[i - 2].y, path[i].x - path[i - 2].x);
		double h2 = std::atan2(path[i + 2].y - path[i].y, path[i + 2].x - path[i].x);
		double ds = (path[i + 2].s - path[i - 2].s) / 2;
		kr[i] = ds > 1e-6 ? WrapPi(h2 - h1) / ds : 0.0;
	}
	for (size_t i = std::max<size_t>(4, k0); i + 4 < path.size(); ++i)
		path[i].k = (kr[i - 2] + kr[i - 1] + kr[i] + kr[i + 1] + kr[i + 2]) / 5.0;
}

void Rider::Extend(const World& w)
{
	int guard = 0;
	while (path.back().s - path[idx].s < 320 && guard++ < 20)
	{
		const Edge& E = w.edges[curEdge];
		const int node = curDir > 0 ? E.b : E.a;
		const Node& N = w.nodes[node];
		std::vector<int> opts;
		for (int e2 : N.edges) if (e2 != curEdge) opts.push_back(e2);
		const int ne = opts.empty() ? curEdge : opts[(size_t)rng->I(0, (int)opts.size() - 1)];
		const int nd = (w.edges[ne].a == node) ? 1 : -1;
		const Edge& NE = w.edges[ne];
		const double laneN = w.cambodia ? (NE.trail ? -0.6 : NE.city ? -(0.5 * NE.laneW + 0.2 * laneU) : -(NE.lanesEach * NE.laneW - 1.3 - 0.5 * laneU)) // Cambodia: keep right on open roads, cars pass
			: (NE.trail ? 0.0 : -0.5 * NE.laneW); // dirt tracks: ride the middle

		std::vector<PathPt> next;
		for (double s = 0; s <= NE.length; s += 1.0)
		{
			double x, y, h; w.LanePos(ne, nd, s, laneN, x, y, h);
			next.push_back({ x, y, 0, NE.speedLimit, 0, ne, false });
		}
		const size_t n = path.size();
		const double hin = std::atan2(path[n - 1].y - path[n - 2].y, path[n - 1].x - path[n - 2].x);
		const double hout = std::atan2(next[1].y - next[0].y, next[1].x - next[0].x);
		const double turn = WrapPi(hout - hin);
		size_t firstNext = 1;
		// Stop line before the crosswalk, ~9 m from the junction centre
		auto markStop = [&]()
		{
			if (!(N.stopSign && N.city)) return;
			for (size_t j = path.size(); j-- > (size_t)idx + 2;)
				if (std::hypot(path[j].x - N.x, path[j].y - N.y) >= 9.0) { path[j].stop = true; path[j].vLim = 0; return; }
		};
		if (std::fabs(turn) > 0.2)
		{
			const double dix = std::cos(hin), diy = std::sin(hin), dox = std::cos(hout), doy = std::sin(hout);
			const double Ax = path[n - 1].x, Ay = path[n - 1].y, Bx = next[0].x, By = next[0].y;
			const double det = -dix * doy + dox * diy;
			if (std::fabs(det) > 1e-6)
			{
				const double t = (-(Bx - Ax) * doy + dox * (By - Ay)) / det;
				const double Cx = Ax + t * dix, Cy = Ay + t * diy;
				double Rt = turn > 0 ? rng->U(10.0, 16.0) : rng->U(7.0, 11.0);
				double Lt = Rt * std::tan(std::fabs(turn) / 2);
				Lt = std::min(Lt, 0.4 * std::min(E.length, NE.length));
				while (path.size() > (size_t)idx + 5 && ((Cx - path.back().x) * dix + (Cy - path.back().y) * diy) < Lt) path.pop_back();
				const double P1x = Cx - dix * Lt, P1y = Cy - diy * Lt, P2x = Cx + dox * Lt, P2y = Cy + doy * Lt;
				markStop();
				const int m = std::max(4, (int)(2 * Lt));
				for (int i = 1; i <= m; ++i)
				{
					double u = (double)i / m;
					double x = (1 - u) * (1 - u) * P1x + 2 * (1 - u) * u * Cx + u * u * P2x;
					double y = (1 - u) * (1 - u) * P1y + 2 * (1 - u) * u * Cy + u * u * P2y;
					path.push_back({ x, y, 0, std::min(E.speedLimit, NE.speedLimit), 0, ne, false });
				}
				while (firstNext < next.size() && ((next[firstNext].x - Cx) * dox + (next[firstNext].y - Cy) * doy) < Lt + 0.5) ++firstNext;
			}
		}
		else markStop();
		const size_t from = path.size();
		for (size_t i = firstNext; i < next.size(); ++i) path.push_back(next[i]);
		// arc length and curvature of the new part
		for (size_t i = std::max<size_t>(1, from > 40 ? from - 40 : 1); i < path.size(); ++i)
			path[i].s = path[i - 1].s + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y);
		ComputeCurvature(from > 60 ? from - 60 : 2);
		curEdge = ne; curDir = nd; laneOff = laneN;
	}
	SpeedProfile(idx);
}

void Rider::SpeedProfile(int from)
{
	(void)from;
	for (PathPt& p : path)
	{
		double edgeLim = p.stop ? 0.0 : p.vLim;
		p.vLim = p.stop ? 0.0 : edgeLim;
	}
}

void Rider::Update(const World& w, Moto& m, double t, double dt)
{
	MotoControls& c = m.ctl;
	if (!m.riderOn) { c = MotoControls(); return; }

	// Where am I on the path
	const double px = m.X.x, py = m.X.y;
	int best = idx; double bd = 1e18;
	for (int j = idx; j < std::min<int>((int)path.size(), idx + 80); ++j)
	{
		double d = (path[j].x - px) * (path[j].x - px) + (path[j].y - py) * (path[j].y - py);
		if (d < bd) { bd = d; best = j; }
	}
	idx = best;
	if (idx > 200) { path.erase(path.begin(), path.begin() + (idx - 100)); idx = 100; }
	if (path.back().s - path[idx].s < 320) Extend(w);

	const double v = std::max(0.0, m.ForwardSpeed());
	const double psi = m.Heading();
	const double fx = std::cos(psi), fy = std::sin(psi);

	// Target speed: speed limit x style, cornering limit, braking ahead to make it (looks 150 m ahead)
	double vT = 1e9;
	double aNeed = 1e9; // deceleration needed now to make every speed constraint ahead
	const double s0 = path[idx].s;
	for (size_t j = idx; j < path.size(); ++j)
	{
		const PathPt& p = path[j];
		double dist = p.s - s0;
		if (dist > 150) break;
		double lim = p.stop ? 0.0 : std::min(p.vLim * st.speedFactor, std::sqrt(st.latAcc / (std::fabs(p.k) * 1.2 + 0.002)));
		// Riders aim to be at corner speed a little before the corner
		double dEff = std::max(0.0, dist - (p.stop ? 1.5 : 4.0));
		vT = std::min(vT, std::sqrt(lim * lim + 2 * st.decel * dEff));
		if (v > lim) aNeed = std::min(aNeed, (lim * lim - v * v) / (2 * std::max(dEff, 0.5)));
	}
	// Stop signs: wait, then go
	for (size_t j = idx; j < std::min(path.size(), (size_t)idx + 6); ++j)
		if (path[j].stop && v < 0.3)
		{
			if (stopWait < 0) stopWait = t + rng->U(0.8, 2.5);
			if (t > stopWait) { path[j].stop = false; stopWait = -1; }
		}

	// Traffic ahead: follow, or emergency brake once the hazard is perceived
	// Traffic: predict where each car and I will be over the next 3 s. A car in (or about to
	// cross) my path is followed or yielded to. Normal traffic is anticipated; a car that does
	// something sudden (scripted hazard) is only acted on after the rider's reaction time.
	double aFollow = 1e9; bool seen = false;
	auto pathPos = [&](double sAhead, double& x, double& y)
	{
		size_t j = idx;
		while (j + 1 < path.size() && path[j].s < s0 + sAhead) ++j;
		x = path[j].x; y = path[j].y;
	};
	for (const Car& car : w.cars)
	{
		double rx = car.x - px, ry = car.y - py;
		if (rx * rx + ry * ry > 80.0 * 80.0) continue;
		const double cvx = std::cos(car.hdg) * car.v, cvy = std::sin(car.hdg) * car.v;
		const V3 hv = car.Half();
		double conflictS = -1, vc = 0;
		for (double tau = 0; tau <= 3.0; tau += 0.25)
		{
			double sAhead = std::max(v, 2.0) * tau, bx, by;
			pathPos(sAhead, bx, by);
			double cx = car.x + cvx * tau, cy = car.y + cvy * tau;
			const double ch = std::cos(car.hdg), sh = std::sin(car.hdg);
			const double al = (bx - cx) * ch + (by - cy) * sh, la = -(bx - cx) * sh + (by - cy) * ch;
			const double margin = (car.kind == Car::Moto && !car.ignoreOthers) ? 0.45 : 0.75; // riders squeeze past motorbikes
			if (std::fabs(al) < hv.x + 1.0 && std::fabs(la) < hv.y + margin) { conflictS = std::max(0.0, sAhead); break; }
		}
		// also a car already standing on my path ahead
		double along = rx * fx + ry * fy;
		if (conflictS < 0 && along > 1 && along < 70)
		{
			double bx, by; pathPos(along, bx, by);
			if (std::hypot(car.x - bx, car.y - by) < hv.y + 1.4) conflictS = along;
		}
		if (conflictS < 0) continue;
		vc = cvx * fx + cvy * fy;
		double gap = std::max(0.3, conflictS - 3.4);
		bool sudden = car.ignoreOthers;
		if (sudden) { seen = true; if (hazardSince < 0) hazardSince = t; }
		if (!sudden || t - hazardSince >= st.reaction)
		{
			double vcp = std::max(vc, 0.0);
			double need = v > vcp ? (v * v - vcp * vcp) / (2 * std::max(gap - 2.0, 0.3)) : 0.0;
			double desiredGap = 3.0 + v * 1.2;
			double a = need > 0.5 ? -need * 1.15 : 0.6 * (gap - desiredGap) / std::max(v, 2.0) + 0.5 * (vcp - v);
			aFollow = std::min(aFollow, a);
			if (sudden && need > 4.0) emergency = true;
			if (sudden && vc < -1.0 && evade != 0) driftTarget = evade; // head-on: swerve while braking
		}
	}
	for (const Mover& mv : w.movers)
	{
		if (!mv.active) continue; // hidden until it steps out
		double rx = mv.c.x - px, ry = mv.c.y - py;
		if (rx * rx + ry * ry > 70.0 * 70.0) continue;
		double conflictS = -1;
		for (double tau = 0; tau <= 3.0; tau += 0.25)
		{
			double sAhead = std::max(v, 2.0) * tau, bx, by;
			pathPos(sAhead, bx, by);
			if (std::hypot(mv.c.x + mv.vel.x * tau - bx, mv.c.y + mv.vel.y * tau - by) < 1.6) { conflictS = sAhead; break; }
		}
		if (conflictS < 0) continue;
		seen = true;
		if (hazardSince < 0) hazardSince = t;
		if (t - hazardSince >= st.reaction)
		{
			double gap = std::max(0.3, conflictS - 1.5);
			double need = v * v / (2 * std::max(gap - 1.0, 0.3));
			aFollow = std::min(aFollow, -need * 1.15);
			if (need > 4.0) emergency = true;
		}
	}
	if (!seen) { hazardSince = -1; emergency = false; }

	// Longitudinal control
	double aCmd = Clamp(1.4 * (vT - v), -st.decel * 2.0, st.accel);
	if (aNeed < -0.3) aCmd = std::min(aCmd, std::max(aNeed * 1.15, -8.0));
	aCmd = std::min(aCmd, aFollow);
	{
		// Braking and cornering share the tyre grip: riders brake less the more they lean
		const bool dirtNow = w.edges[path[(size_t)idx].edge].trail;
		const double muBelief = (w.wet ? 0.55 : 0.85) * (dirtNow ? 0.6 : 1.0);
		const double latG = std::tan(std::min(std::fabs(m.Lean()), 1.2));
		const double maxDec = kG * std::sqrt(std::max(0.0025, muBelief * muBelief - latG * latG));
		if (aCmd < -maxDec) aCmd = -maxDec;
	}
	c.throttle = 0; c.brakeF = 0; c.brakeR = 0;
	if (emergency)
	{
		c.brakeF = st.panicBrake; c.brakeR = 0.5;
	}
	else if (aCmd > 0)
	{
		double drag = 0.5 * 1.2 * m.P.CdA * v * v + m.P.crr * m.mass * kG;
		c.throttle = Clamp((aCmd * m.mass + drag) / m.P.driveForceMax, 0.0, 1.0);
	}
	else if (aCmd < -0.4)
	{
		// On dirt: gentle braking, mostly rear (off-road technique); on asphalt mostly front
		const bool dirt = w.edges[path[(size_t)idx].edge].trail;
		const double front = dirt ? 0.4 : 0.7;
		double F = -(dirt ? std::max(aCmd, -2.2) : aCmd) * m.mass;
		c.brakeF = Clamp(front * F * m.P.Rf / m.P.brakeTorqueF, 0.0, 1.0);
		c.brakeR = Clamp((1 - front) * F * m.P.Rr / m.P.brakeTorqueR, 0.0, 1.0);
	}
	// Scripted rider errors
	if (grabFrontAt >= 0 && t >= grabFrontAt && grabStart < 0 && (!grabWhenUpright || std::fabs(m.Lean()) < Rad(4))) grabStart = t;
	if (grabStart >= 0 && t < grabStart + 1.5) { c.brakeF = 1.0; c.throttle = 0; }
	if (grabRearAt >= 0 && t >= grabRearAt && (rearReleaseAt < 0 || t < rearReleaseAt)) { c.brakeR = 1.0; c.throttle = 0; }

	// Steering: pure pursuit gives the desired curvature -> balanced lean; roll is controlled
	// through the steering (countersteer) with a 2nd-order roll response.
	const double Ld = Clamp(1.3 * v + 3.5 + 0.06 * std::max(0.0, v - 12.0) * std::max(0.0, v - 12.0), 4.0, 60.0); // riders look further ahead at speed (damps weave on fast straights)
	size_t jt = idx;
	while (jt + 1 < path.size() && path[jt].s < s0 + Ld) ++jt;
	double tx = path[jt].x, ty = path[jt].y;
	if (jt + 1 < path.size())
	{
		double hx = path[jt + 1].x - path[jt].x, hy = path[jt + 1].y - path[jt].y, hl = std::hypot(hx, hy);
		if (hl > 1e-6) { double off = st.laneBias + driftTarget; tx += -hy / hl * off; ty += hx / hl * off; }
	}
	const double dx = (tx - px) * fx + (ty - py) * fy, dy = -(tx - px) * fy + (ty - py) * fx;
	const double kd = 2 * dy / std::max(dx * dx + dy * dy, 1.0);
	double phid = -std::atan(v * v * kd / kG);
	phid = Clamp(phid, -st.maxLean, st.maxLean);
	// lean intent changes smoothly (no snap corrections)
	phid = phiTarget + Clamp(phid - phiTarget, -Rad(70) * dt, Rad(70) * dt);
	phiTarget = phid;
	double delta = SteerLaw(m, phid, rollInt, st.rollWn, dt);
	if (v < 1.2) delta *= v / 1.2;
	c.steerTarget = Clamp(delta, -0.6, 0.6);

	// Feet down when (nearly) stopped
	// Feet go down when stopping and stay down until the bike is properly moving again
	if (v < 0.9) c.feetDown = !feetFail;
	if (v > 2.0) c.feetDown = false;
	if (c.feetDown && vT > 1.0) { c.throttle = Clamp(0.12 + c.throttle, 0.0, 1.0); }
	// At walking pace a rider dabs a foot when the bike starts to tip
	if (v < 3.0 && std::fabs(m.Lean()) > Rad(8) && !feetFail && (forceSteerAt < 0 || t > forceSteerAt + forceSteerDur)) c.feetDown = true;
	// Misjudged slow full-lock turn: bars to the stop, no foot down
	if (forceSteerAt >= 0 && t >= forceSteerAt && t < forceSteerAt + forceSteerDur) { c.steerTarget = forceSteer; c.feetDown = false; c.throttle = 0.05; c.brakeF = c.brakeR = 0; }
	// Rider feels the rear tyre spin and rolls off the throttle (no electronics needed)
	if (m.wr.saturated && c.throttle > 0) c.throttle *= 0.3;
	// ...except when he grabs a handful of throttle mid-corner, then snaps it shut (throttle highside)
	if (forceThrottleAt >= 0 && t >= forceThrottleAt && t < forceThrottleAt + forceThrottleDur) { c.throttle = 1.0; c.brakeF = c.brakeR = 0; }
}

// ====================================================================== Episode

struct Row { float t, ax, ay, az, gx, gy, gz, spd, tilt, lean; unsigned char abn; };
static thread_local std::vector<Row> tlsRows;

void Episode::Start(World& w, uint64_t seed, double crashProb, double cityShare)
{
	world = &w;
	rng = Rng(seed);
	t = 0; done = false; res = EpisodeResult(); crashed = false; restSince = -1;
	lastNormal = 0; abnormalSince = -1; inNear = false; scriptedCar = -1; tipAt = -1;
	special = 0; specialT = -1; specialA = specialB = 0; specialDone = false; moto.extForce = V3();
	w.ClearTempFeatures();
	w.wet = rng.P(w.cambodia ? 0.4 : 0.3); // Cambodia: May-October rainy season
	w.muDry = rng.U(0.95, 1.15);
	res.wet = w.wet; res.mu = w.muDry;

	// Start somewhere in the right lane, city 65% of the time
	int edge; int tries = 0;
	std::vector<int> trails;
	for (int e = 0; e < (int)w.edges.size(); ++e) if (w.edges[e].trail) trails.push_back(e);
	if (!trails.empty() && rng.P(w.cambodia ? 0.3 : (cityShare > 0.5 ? 0.15 : 0.3))) edge = trails[(size_t)rng.I(0, (int)trails.size() - 1)];
	else do { edge = rng.I(0, (int)w.edges.size() - 1); } while (++tries < 50 && (w.edges[edge].city != rng.P(cityShare) || w.edges[edge].length < 60 || w.edges[edge].trail));
	const int dir = rng.P(0.5) ? 1 : -1;
	const Edge& E = w.edges[edge];
	res.trail = E.trail;
	const double s0 = rng.U(10.0, std::max(12.0, E.length - 40));
	// Cambodian riders keep to the right part of the lane (cars pass them); on dirt they keep right too
	rider.laneU = rng.U();
	const double lane = w.cambodia ? (E.trail ? -0.6 : E.city ? -(0.5 * E.laneW + 0.2 * rider.laneU) : -(E.lanesEach * E.laneW - 1.3 - 0.5 * rider.laneU)) : (E.trail ? 0.0 : -0.5 * E.laneW);
	double x, y, h; w.LanePos(edge, dir, s0, lane, x, y, h);
	const double v0 = rng.P(0.15) ? 0.0 : E.speedLimit * rng.U(0.6, 0.9) * (E.trail ? 0.6 : 1.0);

	res.bike = RandomizeBike(rng, moto.P, w.cambodia);
	if (w.cambodia) res.bike += AddLoad(rng, moto.P);
	RiderStyle& st = rider.st;
	st = RiderStyle();
	st.latAcc = rng.U(2.5, 5.0) * (w.wet ? 0.6 : 1.0);
	st.decel = rng.U(2.5, 4.0);
	st.accel = rng.U(1.5, 3.5);
	st.maxLean = Rad(rng.U(35.0, 48.0));
	st.speedFactor = rng.U(0.85, 1.15);
	st.reaction = rng.U(0.7, 1.4);
	st.rollWn = rng.U(2.6, 3.8);
	st.laneBias = rng.U(-0.4, 0.4);
	st.panicBrake = rng.U(0.7, 1.0);
	if (E.trail)
	{
		// Riders on dirt corner, brake and choose speed far more gently than on asphalt
		st.latAcc *= 0.55; st.decel *= 0.6; st.accel *= 0.7; st.speedFactor *= 0.75; st.maxLean = Rad(30);
	}
	rider.Init(w, rng, edge, dir, s0, lane);
	moto.Reset(w, x, y, h, v0);

	w.SpawnTraffic(rng, w.cambodia ? 80 : 45);
	w.movers.clear();
	for (size_t i = 0; i < w.cars.size();)
		if (std::hypot(w.cars[i].x - x, w.cars[i].y - y) < (w.cars[i].kind == Car::Moto ? 15 : 45)) w.cars.erase(w.cars.begin() + i); else ++i;
	rider.evade = 0;

	endT = rng.U(30.0, 60.0);
	SetupScenario(crashProb);
	tlsRows.clear();
}

void Episode::SetupScenario(double crashProb)
{
	World& w = *world;
	const double muEff = w.wet ? 0.68 * w.muDry : w.muDry;
	auto patchAt = [&](int j, Feature::Type type, double r)
	{
		Feature f; f.type = type; f.temp = true;
		f.x = rider.path[j].x; f.y = rider.path[j].y; f.rx = r; f.ry = r * rng.U(0.6, 1.0); f.yaw = rng.U(0.0, kPi);
		w.AddFeature(f);
	};
	if (!rng.P(crashProb))
	{
		res.scenario = "normal";
		double r = rng.U();
		if (r < 0.3)
		{
			int j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(80, 250));
			Feature f; f.type = Feature::Pothole; f.temp = true; f.x = rider.path[j].x; f.y = rider.path[j].y;
			f.rx = rng.U(0.3, 0.7); f.ry = rng.U(0.3, 0.6); f.depth = -rng.U(0.04, 0.09);
			w.AddFeature(f);
			res.scenario = "normal_pothole";
		}
		else if (r < 0.5)
		{
			moto.P.abs = true;
			rider.grabFrontAt = rng.U(5.0, 25.0);
			rider.grabWhenUpright = true;
			res.scenario = "normal_hardbrake";
		}
		return;
	}
	const bool onTrail = w.edges[rider.path[rider.idx].edge].trail;
	const bool inCity = w.edges[rider.path[rider.idx].edge].city;
	// A point on my path `ahead` metres away: position, heading, right-hand normal
	auto ahead = [&](double dist, double& x, double& y, double& hx, double& hy)
	{
		size_t j = (size_t)rider.idx;
		while (j + 2 < rider.path.size() && rider.path[j].s - rider.path[(size_t)rider.idx].s < dist) ++j;
		x = rider.path[j].x; y = rider.path[j].y;
		double dx = rider.path[j + 1].x - x, dy = rider.path[j + 1].y - y, l = std::max(1e-6, std::hypot(dx, dy));
		hx = dx / l; hy = dy / l;
	};
	const double vRide = std::max(5.0, w.edges[rider.path[rider.idx].edge].speedLimit * 0.85);
	static const int kRoad[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 13, 14, 15, 16, 17, 18 };
	int kind = kRoad[rng.I(0, 15)];
	if (w.cambodia)
	{
		// weighted towards Cambodia's main crash causes: right-of-way violations, wrong-way riding,
		// overtaking head-on, speeding, animals, then road-surface hazards
		static const int kCam[] = { 0, 0, 1, 2, 4, 4, 4, 5, 6, 7, 13, 14, 15, 16, 17, 19, 19, 19, 20, 20, 20, 20, 21, 22, 23, 24, 25, 25, 26, 27 };
		kind = kCam[rng.I(0, (int)(sizeof(kCam) / sizeof(kCam[0])) - 1)];
		if (onTrail && (kind == 15 || kind == 13 || kind == 5 || kind == 20)) kind = rng.P(0.5) ? 21 : 10 + rng.I(0, 2);
		if (kind == 21 && !onTrail) kind = 0;
		if (kind == 20 && (inCity || w.edges[rider.path[rider.idx].edge].kind != Edge::National)) kind = 19;
	}
	if (kind == 15 && inCity) kind = rng.P(0.5) ? 13 : 16; // edge drop-off is a country-road crash
	if (onTrail && !w.cambodia) kind = 10 + rng.I(0, 2);
	if (kind == 8 && inCity) kind = 7;   // animals on country roads, pedestrians in town
	if (kind == 7 && !inCity) kind = 8;
	// Where am I on my current edge: direction relative to the edge and distance along it
	auto edgePos = [&](int e0, bool& fwd, double& sR)
	{
		const Edge& CE = w.edges[e0];
		double ex, ey, eh, ex2, ey2; CE.PointAt(0, ex, ey, eh); CE.PointAt(2, ex2, ey2, eh);
		const double hx = rider.path[rider.idx + 1].x - rider.path[rider.idx].x, hy = rider.path[rider.idx + 1].y - rider.path[rider.idx].y;
		fwd = (hx * (ex2 - ex) + hy * (ey2 - ey)) > 0;
		double bestS = 0, bd = 1e18;
		for (double sx = 0; sx <= CE.length; sx += 1.0)
		{
			double x, y, hh; CE.PointAt(sx, x, y, hh);
			const double d = std::hypot(x - moto.X.x, y - moto.X.y);
			if (d < bd) { bd = d; bestS = sx; }
		}
		sR = fwd ? bestS : CE.length - bestS;
	};
	auto fallback = [&]() { rider.st.latAcc = rng.U(0.95, 1.3) * muEff * kG; rider.st.maxLean = Rad(55); res.scenario = "overspeed_curve"; };
	switch (kind)
	{
	case 19: case 20:
	{
		// 19: a wrong-way motorbike comes head-on along my edge of the road (12% of Cambodian crashes)
		// 20: national road: an oncoming car overtakes a truck in my lane; I brake and swerve onto the shoulder
		const bool overtake = kind == 20;
		res.scenario = overtake ? "overtaking_headon" : "wrong_way_moto";
		const int e0 = rider.path[rider.idx].edge; const Edge& CE = w.edges[e0];
		bool fwd; double sR; edgePos(e0, fwd, sR);
		const double dist = overtake ? rng.U(150.0, 280.0) : rng.U(50.0, 110.0);
		if (sR + dist > CE.length - 5) { fallback(); break; }
		const double myLane = CE.city ? 0.5 * CE.laneW + 0.1 : CE.lanesEach * CE.laneW - 1.55;
		Car c; c.edge = e0; c.dir = fwd ? -1 : 1; c.s = CE.length - (sR + dist);
		c.kind = overtake ? (rng.P(0.5) ? Car::Suv : Car::Sedan) : Car::Moto;
		c.v = c.vTarget = overtake ? rng.U(19.0, 26.0) : rng.U(7.0, 12.0);
		c.laneOff = overtake ? 0.5 * CE.laneW : (CE.trail ? 0.6 : myLane - rng.U(0.0, 0.5));
		c.ignoreOthers = true; c.wrongWay = !overtake; c.color = rng.I(0, 7);
		w.cars.push_back(c);
		scriptedCar = (int)w.cars.size() - 1;
		if (overtake)
		{
			Car tr; tr.edge = e0; tr.dir = c.dir; tr.s = c.s - rng.U(3.0, 8.0); tr.kind = Car::Truck;
			tr.v = tr.vTarget = c.v - rng.U(5.0, 8.0); tr.laneOff = -0.5 * CE.laneW; tr.ignoreOthers = true; tr.color = rng.I(0, 7);
			w.cars.push_back(tr);
			rider.evade = -(CE.halfW + rng.U(0.4, 1.4) - myLane);     // onto the laterite shoulder
		}
		else rider.evade = rng.P(0.6) ? rng.U(1.0, 1.8) : -rng.U(0.6, 1.2); // most swerve towards the centre
		// often the other one reacts too: the overtaker squeezes back in, the wrong-way rider moves to the edge
		if (rng.P(0.55))
		{
			special = 6; specialA = rng.U(25.0, 70.0);
			specialB = overtake ? -0.5 * CE.laneW : c.laneOff + rng.U(0.6, 1.2);
		}
		rider.st.reaction = rng.U(0.8, 1.8);
		break;
	}
	case 21:
	{
		// Corrugated laterite (washboard) at a bend entry while braking: the wheels skip, grip drops
		res.scenario = "laterite_washboard_brake";
		int j = rider.NextCurve(1.0 / 80, 30, 300);
		if (j < 0) j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(60, 150));
		const int j0 = std::max(rider.idx + 5, j - 8);
		Feature f; f.type = Feature::Washboard; f.temp = true; f.x = rider.path[(size_t)j0].x; f.y = rider.path[(size_t)j0].y;
		f.yaw = std::atan2(rider.path[(size_t)j0 + 1].y - f.y, rider.path[(size_t)j0 + 1].x - f.x);
		f.rx = rng.U(10.0, 25.0); f.ry = 3.0; f.depth = rng.U(0.008, 0.025);
		w.AddFeature(f);
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(3.0, 4.5)); rider.st.speedFactor = rng.U(0.95, 1.1);
		break;
	}
	case 22:
	{
		// Flooded road in the rainy season with a deep pothole under the brown water
		res.scenario = "flood_hidden_pothole";
		w.wet = true; res.wet = true;
		double x, y, hx, hy; ahead(rng.U(60.0, 150.0), x, y, hx, hy);
		Feature f; f.type = Feature::Flood; f.temp = true; f.x = x; f.y = y; f.yaw = std::atan2(hy, hx);
		f.rx = rng.U(8.0, 25.0); f.ry = rng.U(3.0, 6.0); f.depth = rng.U(0.08, 0.30);
		w.AddFeature(f);
		Feature ph; ph.type = Feature::Pothole; ph.temp = true;
		double px, py, phx, phy; ahead(std::hypot(x - moto.X.x, y - moto.X.y) + rng.U(-f.rx * 0.5, f.rx * 0.3), px, py, phx, phy);
		ph.x = px; ph.y = py; ph.rx = rng.U(0.4, 0.8); ph.ry = rng.U(0.35, 0.7); ph.depth = -rng.U(0.07, 0.20);
		w.AddFeature(ph);
		rider.st.speedFactor = rng.U(0.75, 1.05);
		break;
	}
	case 23:
	{
		// Railway crossing at a shallow angle, often wet: the front tyre slides on the rail or drops into the flangeway
		res.scenario = "rail_crossing_angle";
		if (rng.P(0.6)) { w.wet = true; res.wet = true; }
		double x, y, hx, hy; ahead(rng.U(60.0, 150.0), x, y, hx, hy);
		Feature f; f.type = Feature::Rail; f.temp = true; f.x = x; f.y = y;
		f.yaw = std::atan2(hy, hx) + (rng.P(0.5) ? 1 : -1) * Rad(rng.U(8.0, 25.0));
		f.rx = 12.0;
		w.AddFeature(f);
		break;
	}
	case 24:
	{
		// Wet wooden bridge with a missing plank
		res.scenario = "plank_bridge";
		if (rng.P(0.7)) { w.wet = true; res.wet = true; }
		double x, y, hx, hy; ahead(rng.U(60.0, 150.0), x, y, hx, hy);
		Feature f; f.type = Feature::Planks; f.temp = true; f.x = x; f.y = y; f.yaw = std::atan2(hy, hx);
		f.rx = rng.U(4.0, 9.0); f.ry = rng.U(1.4, 1.9); f.depth = rng.P(0.7) ? -rng.U(0.08, 0.15) : 0.0;
		w.AddFeature(f);
		break;
	}
	case 25:
	{
		// Cow / buffalo wandering into the road, or a dog darting out
		const bool dog = rng.P(0.5);
		res.scenario = dog ? "dog_dart" : "cow_crossing";
		double x, y, hx, hy; ahead(rng.U(50.0, 140.0), x, y, hx, hy);
		const double side = rng.P(0.6) ? 1.0 : -1.0;
		const double startOff = dog ? rng.U(3.0, 6.0) : rng.U(3.0, 5.5), speed = dog ? rng.U(4.0, 7.0) : rng.U(0.5, 1.2);
		Mover m; m.kind = dog ? Mover::Dog : Mover::Cow;
		const double rxn = hy * side, ryn = -hx * side;
		m.c = V3(x + rxn * startOff, y + ryn * startOff, 0);
		m.vel = V3(-rxn * speed, -ryn * speed, 0);
		m.h = dog ? V3(0.4, 0.15, 0.3) : V3(1.1, 0.35, 0.75);
		m.yaw = std::atan2(m.vel.y, m.vel.x);
		m.triggerX = x; m.triggerY = y;
		m.triggerDist = dog ? vRide * (startOff / speed + rng.U(-0.4, 0.6)) : vRide * rng.U(2.5, 5.0);
		m.walkTime = dog ? 2 * startOff / speed + 1 : rng.U(4.0, 9.0);   // a cow stops in the lane
		w.movers.push_back(m);
		break;
	}
	case 26:
	{
		// Red laterite washed onto the asphalt in a turn (slick clay when wet)
		res.scenario = "laterite_spill_turn";
		if (rng.P(0.7)) { w.wet = true; res.wet = true; }
		int j = rider.NextCurve(1.0 / 60, 30, 300);
		if (j < 0) { fallback(); break; }
		patchAt(j, Feature::LateriteSpill, rng.U(2.0, 4.5));
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(3.0, 4.5));
		break;
	}
	case 27:
	{
		// Overloaded bike (passengers + cargo) in a slow U-turn: the legs can't hold it
		res.scenario = "overloaded_tipover";
		moto.P.mRider += rng.U(100.0, 200.0); moto.P.cgRider.z += 0.12; moto.P.cgRider.x -= 0.1; moto.Reset(w, moto.X.x, moto.X.y, moto.Heading(), moto.ForwardSpeed());
		res.bike += "/overload";
		int j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(40, 100));
		rider.path[(size_t)j].stop = true;
		special = 1; specialA = (rng.P(0.5) ? 1 : -1) * Rad(rng.U(20.0, 30.0));
		break;
	}
	case 7: case 8:
	{
		// Pedestrian (town) or deer (country) crossing from the right, timed to meet the bike
		const bool ped = kind == 7;
		res.scenario = ped ? "pedestrian_crossing" : "animal_crossing";
		double x, y, hx, hy; ahead(rng.U(70.0, 160.0), x, y, hx, hy);
		const double side = rng.P(0.7) ? 1.0 : -1.0;          // usually from the kerb on my side
		const double startOff = ped ? rng.U(3.5, 5.0) : rng.U(5.0, 9.0);
		const double speed = ped ? rng.U(1.2, 2.0) : rng.U(5.0, 9.0);
		Mover m; m.kind = ped ? Mover::Pedestrian : Mover::Animal;
		const double rxn = hy * side, ryn = -hx * side;       // right-hand normal (or left)
		m.c = V3(x + rxn * startOff, y + ryn * startOff, 0);
		m.vel = V3(-rxn * speed, -ryn * speed, 0);
		m.h = ped ? V3(0.25, 0.25, 0.85) : V3(0.8, 0.25, 0.55);
		m.yaw = std::atan2(m.vel.y, m.vel.x);
		m.triggerX = x; m.triggerY = y;
		m.triggerDist = vRide * (startOff / speed + rng.U(-0.6, 0.8));
		m.walkTime = 2 * startOff / speed + 2;
		w.movers.push_back(m);
		break;
	}
	case 9:
	{
		// Parked-car door opens into the lane just before the bike passes
		res.scenario = "car_door";
		rider.st.laneBias = -rng.U(0.5, 0.9); // riding close to the parked cars, as riders often do
		bool placed = false;
		for (double dist = 50; dist < 200 && !placed; dist += 3)
		{
			double x, y, hx, hy; ahead(dist, x, y, hx, hy);
			for (const Obstacle& o : w.obstacles)
			{
				if (o.kind != Obstacle::ParkedCar) continue;
				double rx = o.c.x - x, ry = o.c.y - y;
				double lat = -rx * hy + ry * hx;             // + = left of my path
				double along = rx * hx + ry * hy;
				if (std::fabs(along) > 1.5 || lat > -1.5 || lat < -4.0) continue;
				Mover m; m.kind = Mover::Door;
				// door on the car's side facing my lane (the lane is to the car's left)
				m.c = V3(o.c.x + hx * 0.6 - hy * (0.88 + 0.45), o.c.y + hy * 0.6 + hx * (0.88 + 0.45), 0);
				m.h = V3(0.05, 0.55, 0.45); m.yaw = std::atan2(hy, hx);
				m.triggerX = m.c.x; m.triggerY = m.c.y;
				m.triggerDist = vRide * rng.U(0.7, 1.6);
				m.walkTime = 0;
				w.movers.push_back(m);
				placed = true; break;
			}
		}
		if (!placed) { rider.st.latAcc = rng.U(0.95, 1.3) * muEff * kG; rider.st.maxLean = Rad(55); res.scenario = "overspeed_curve"; }
		break;
	}
	case 10:
	{
		// Mud in a dirt-track bend
		res.scenario = "offroad_mud_curve";
		int j = rider.NextCurve(1.0 / 80, 30, 300);
		if (j < 0) j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(60, 150));
		Feature f; f.type = Feature::MudPatch; f.temp = true; f.x = rider.path[(size_t)j].x; f.y = rider.path[(size_t)j].y;
		f.rx = rng.U(2.0, 5.0); f.ry = rng.U(1.5, 2.5); f.depth = -rng.U(0.02, 0.05);
		w.AddFeature(f);
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(3.0, 4.5));
		break;
	}
	case 11:
	{
		// A big rock / root hit at speed on the track
		res.scenario = "offroad_rock_hit";
		double x, y, hx, hy; ahead(rng.U(60.0, 180.0), x, y, hx, hy);
		Feature f; f.type = Feature::Rock; f.temp = true; f.x = x; f.y = y; f.rx = f.ry = rng.U(0.2, 0.35); f.depth = rng.U(0.12, 0.25);
		w.AddFeature(f);
		break;
	}
	case 12:
		res.scenario = "offroad_overspeed";
		rider.st.latAcc = rng.U(0.95, 1.3) * (w.wet ? 0.40 : 0.62) * kG;
		rider.st.speedFactor = 1.3;
		break;
	case 0:
		rider.st.latAcc = rng.U(0.95, 1.35) * muEff * kG;
		rider.st.maxLean = Rad(55);
		res.scenario = "overspeed_curve";
		break;
	case 1:
	{
		int j = rider.NextCurve(1.0 / 120, 50, 400);
		if (j < 0) { rider.st.latAcc = rng.U(0.95, 1.3) * muEff * kG; rider.st.maxLean = Rad(55); res.scenario = "overspeed_curve"; break; }
		static const Feature::Type kT[6] = { Feature::Gravel, Feature::Oil, Feature::Sand, Feature::WetPaint, Feature::Ice, Feature::Leaves };
		patchAt(j, kT[rng.I(0, 5)], rng.U(1.5, 4.0));
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(3.5, 5.5));
		res.scenario = "patch_in_curve";
		break;
	}
	case 2:
		moto.P.abs = false; tipAt = -2; // trigger by lean (below)
		res.scenario = "panic_brake_curve";
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(3.5, 5.5));
		break;
	case 3:
		moto.P.abs = false; tipAt = -3;
		res.scenario = "rear_lock_highside";
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(4.0, 6.0));
		break;
	case 4:
	{
		// A car pulls out of a side road at the next junction
		res.scenario = "car_pullout";
		int edgeNow = rider.path[rider.idx].edge;
		for (size_t j = rider.idx + 30; j + 1 < rider.path.size(); ++j)
		{
			if (rider.path[j].edge == edgeNow || rider.path[j].s - rider.path[rider.idx].s < 60) continue;
			int prev = rider.path[j - 1].edge, nextE = rider.path[j].edge;
			const Edge& PE = w.edges[edgeNow];
			int node = (PE.a == w.edges[nextE].a || PE.a == w.edges[nextE].b) ? PE.a : PE.b;
			(void)prev;
			std::vector<int> side;
			for (int e2 : w.nodes[node].edges) if (e2 != edgeNow && e2 != nextE) side.push_back(e2);
			if (side.empty()) break;
			int se = side[(size_t)rng.I(0, (int)side.size() - 1)];
			const Edge& SE = w.edges[se];
			double dist = rider.path[j].s - rider.path[rider.idx].s;
			double vR = std::max(4.0, moto.ForwardSpeed() > 1 ? moto.ForwardSpeed() : w.edges[edgeNow].speedLimit * 0.8);
			double tArrive = dist / vR;
			Car c; c.edge = se; c.dir = (SE.b == node) ? 1 : -1;
			c.v = c.vTarget = rng.U(5.0, 9.0);
			double tCar = tArrive - rng.U(-0.3, 0.9);
			c.s = SE.length - c.v * std::max(tCar, 1.0);
			if (c.s < 0) c.s = 0;
			c.laneOff = -0.5 * SE.laneW; c.ignoreOthers = true; c.color = rng.I(0, 7);
			c.nextEdge = nextE; // pulls out into the road the rider is about to take
			if (w.cambodia) { const double r = rng.U(); c.kind = r < 0.4 ? Car::Moto : r < 0.6 ? Car::TukTuk : r < 0.85 ? Car::Suv : Car::Sedan; res.scenario = "turn_across"; }
			w.cars.push_back(c);
			scriptedCar = (int)w.cars.size() - 1;
			break;
		}
		if (scriptedCar < 0) { rider.st.latAcc = rng.U(0.95, 1.3) * muEff * kG; rider.st.maxLean = Rad(55); res.scenario = "overspeed_curve"; }
		break;
	}
	case 5:
	{
		// Distracted rider, car ahead brakes hard
		res.scenario = "rear_end";
		rider.st.reaction = rng.U(1.8, 3.2);
		Car c; c.edge = rider.path[rider.idx].edge;
		const Edge& CE = w.edges[c.edge];
		double hx = rider.path[rider.idx + 1].x - rider.path[rider.idx].x, hy = rider.path[rider.idx + 1].y - rider.path[rider.idx].y;
		double ex, ey, eh; CE.PointAt(0, ex, ey, eh);
		double ex2, ey2; CE.PointAt(2, ex2, ey2, eh);
		bool forward = (hx * (ex2 - ex) + hy * (ey2 - ey)) > 0;
		c.dir = forward ? 1 : -1;
		// project the rider onto the edge to find his s
		double bestS = 0, bd = 1e18;
		for (double s = 0; s <= CE.length; s += 1.0)
		{
			double x, y, h; CE.PointAt(s, x, y, h);
			double d = std::hypot(x - moto.X.x, y - moto.X.y);
			if (d < bd) { bd = d; bestS = s; }
		}
		double sR = forward ? bestS : CE.length - bestS;
		c.s = sR + rng.U(14.0, 32.0);
		if (c.s > CE.length - 5) { rider.st.latAcc = rng.U(0.95, 1.3) * muEff * kG; rider.st.maxLean = Rad(55); res.scenario = "overspeed_curve"; break; }
		c.v = c.vTarget = std::max(5.0, moto.ForwardSpeed() * 0.8);
		c.laneOff = -0.5 * CE.laneW; c.ignoreOthers = true; c.color = rng.I(0, 7);
		c.stopUntil = 1e9; // brakes to a stop right away (IDM with target 0)
		w.cars.push_back(c);
		scriptedCar = (int)w.cars.size() - 1;
		break;
	}
	case 13:
	{
		// Stopped at a junction and hit from behind by a car that doesn't brake
		res.scenario = "rear_ended_stopped";
		int j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(50, 110));
		rider.path[(size_t)j].stop = true;
		const int e0 = rider.path[rider.idx].edge;
		const Edge& CE = w.edges[e0];
		double ex, ey, eh, ex2, ey2; CE.PointAt(0, ex, ey, eh); CE.PointAt(2, ex2, ey2, eh);
		const double hx = rider.path[rider.idx + 1].x - rider.path[rider.idx].x, hy = rider.path[rider.idx + 1].y - rider.path[rider.idx].y;
		const bool fwd = (hx * (ex2 - ex) + hy * (ey2 - ey)) > 0;
		double bestS = 0, bd = 1e18;
		for (double s = 0; s <= CE.length; s += 1.0)
		{
			double x, y, h; CE.PointAt(s, x, y, h);
			double d = std::hypot(x - moto.X.x, y - moto.X.y);
			if (d < bd) { bd = d; bestS = s; }
		}
		Car c; c.edge = e0; c.dir = fwd ? 1 : -1;
		c.s = std::max(0.0, (fwd ? bestS : CE.length - bestS) - rng.U(40.0, 70.0));
		c.v = c.vTarget = rng.U(7.0, 12.0);
		c.laneOff = -0.5 * CE.laneW; c.ignoreOthers = true; c.color = rng.I(0, 7);
		c.nextEdge = rider.path[(size_t)std::min((int)rider.path.size() - 1, j + 20)].edge;
		w.cars.push_back(c);
		scriptedCar = (int)w.cars.size() - 1;
		break;
	}
	case 14:
	{
		// Slow full-lock turn (U-turn / parking) misjudged: bike falls at walking pace
		res.scenario = "slow_turn_tipover";
		int j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(40, 100));
		rider.path[(size_t)j].stop = true;
		special = 1; specialA = (rng.P(0.5) ? 1 : -1) * Rad(rng.U(28.0, 34.0));
		break;
	}
	case 15:
	{
		// Drifts off the asphalt edge onto the shoulder, then steers back sharply over the 5 cm step
		res.scenario = "edge_drop_reentry";
		special = 2; specialT = rng.U(3.0, 12.0); specialA = -rng.U(1.9, 2.6); specialB = rng.U(2.5, 5.0);
		break;
	}
	case 16:
	{
		// Strong side-wind gust at speed (mostly a near-fall)
		res.scenario = "wind_gust";
		special = 3; specialT = rng.U(4.0, 15.0); specialA = rng.U(150.0, 400.0) * (rng.P(0.5) ? 1 : -1); specialB = rng.U(3.0, 6.0);
		break;
	}
	case 18:
	{
		// Throttle highside: opens the throttle hard while leaned over, rear steps out, he shuts it, tyre bites
		res.scenario = "throttle_highside";
		special = 5; specialA = Rad(rng.U(12.0, 25.0)); specialB = rng.U(0.35, 0.9);
		rider.st.latAcc = std::max(rider.st.latAcc, rng.U(4.0, 6.0));
		break;
	}
	case 17:
	{
		// Rear wheel seizes at speed (engine / chain): long locked-rear skid
		res.scenario = "rear_wheel_seize";
		moto.P.abs = false;
		special = 4; specialT = rng.U(4.0, 15.0);
		break;
	}
	default:
	{
		// Tip-over at a stop: the foot slips / misses the ground
		res.scenario = "tipover_stop";
		rider.feetFail = true;
		int j = std::min((int)rider.path.size() - 1, rider.idx + rng.I(40, 120));
		rider.path[j].stop = true;
		break;
	}
	}
}

void Episode::Step()
{
	World& w = *world;
	if (done) return;
	w.bikeX = moto.X.x; w.bikeY = moto.X.y; w.bikeVx = moto.v.x; w.bikeVy = moto.v.y;
	w.StepTraffic(dt, t);
	rider.Update(w, moto, t, dt);

	// Scripted situations that depend on the moment
	const double vNow = moto.ForwardSpeed();
	if (special == 1 && !specialDone && rider.stopWait < 0 && vNow > 1.2 && vNow < 3.0 && t > 2.0 && std::fabs(moto.Lean()) < Rad(5))
	{
		rider.forceSteerAt = t; rider.forceSteer = specialA; specialDone = true; // pulling away from the stop
		rider.forceSteerDur = rng.U(0.25, 1.1); // short misjudgements can still be saved
	}
	if (special == 6 && scriptedCar >= 0 && scriptedCar < (int)w.cars.size())
	{
		Car& sc = w.cars[(size_t)scriptedCar];
		if (std::hypot(sc.x - moto.X.x, sc.y - moto.X.y) < specialA)
			sc.laneOff += Clamp(specialB - sc.laneOff, -1.3 * dt, 1.3 * dt);
	}
	if (special == 2 && t > specialT)
	{
		// drift to the right over 3 s, hold, then snap back to the lane
		const double u = t - specialT;
		rider.driftTarget = u < 3.0 ? specialA * u / 3.0 : (u < 3.0 + specialB ? specialA : 0.0);
		if (u > 3.0 + specialB + 3.0) { special = 0; rider.driftTarget = 0; }
	}
	if (special == 3 && t > specialT)
	{
		const double u = t - specialT;
		const double env = u < specialB ? std::sin(kPi * u / specialB) : 0.0; // gust rises and fades
		const double h = moto.Heading();
		moto.extForce = V3(-std::sin(h), std::cos(h), 0) * (specialA * env);
		if (u > specialB) { special = 0; moto.extForce = V3(); }
	}
	if (special == 5 && vNow > 6 && std::fabs(moto.Lean()) > specialA)
	{
		rider.forceThrottleAt = t; rider.forceThrottleDur = specialB; special = 0;
	}
	if (special == 4 && t > specialT && vNow > 10 && std::fabs(moto.Lean()) < Rad(8))
	{
		rider.grabRearAt = t; rider.rearReleaseAt = t + (rng.P(0.5) ? rng.U(0.3, 0.8) : rng.U(1.5, 3.0)); special = 0; // half pull the clutch fast
	}

	// Lean-triggered rider errors in a curve
	const double leanNow = moto.Lean();
	if (tipAt == -2 && std::fabs(leanNow) > Rad(rng.U(14.0, 28.0)) && moto.Speed() > 6) { rider.grabFrontAt = t; rider.grabStart = t; tipAt = -1; }
	if (tipAt == -3 && std::fabs(leanNow) > Rad(rng.U(15.0, 30.0)) && moto.Speed() > 8)
	{
		rider.grabRearAt = t; rider.rearReleaseAt = t + rng.U(0.3, 0.9); tipAt = -1;
	}

	const ImuSample s = moto.Step(w, dt);
	t += dt;

	const double lean = moto.Lean();
	const double spd = moto.Speed();
	const bool abnormal = moto.wf.saturated || moto.wr.saturated || moto.wf.locked || moto.wr.locked
		|| moto.obstacleContact || !moto.riderOn || std::fabs(lean - rider.phiTarget) > Rad(15)
		|| (rider.feetFail && spd < 1.5 && std::fabs(lean) > Rad(6));
	if (!abnormal) lastNormal = t;
	if (abnormal && abnormalSince < 0) { abnormalSince = t; res.crashSpeed = spd; onsetLean = lean; onsetSpeed = spd; }
	if (!abnormal && abnormalSince >= 0 && !crashed)
	{
		if (t - abnormalSince > 0.15) res.nearFalls++;
		abnormalSince = -1;
	}

	// A real impact (> 1.5 m/s into it) or the bike on the ground; a gentle nudge in slow traffic is not a crash
	const bool impact = moto.obstacleContact && moto.obstacleClosing > 1.5;
	if (!crashed && (moto.bodyContact || impact))
	{
		crashed = true;
		res.confirmT = t;
		res.crashT = std::max(abnormalSince >= 0 ? abnormalSince : t, t - 2.0);
		if (impact) res.crashType = "obstacle";
		else if (onsetSpeed < 3.5) res.crashType = "tipover"; // walking-pace falls
		else if (std::fabs(onsetLean) > Rad(10) && Sign(lean) != Sign(onsetLean)) res.crashType = "highside";
		else res.crashType = "lowside";
		res.crashSpeed = onsetSpeed;
		res.crashLean = Deg(onsetLean);
		moto.DropRider();
	}

	const V3 up = moto.q.Rotate({ 0, 0, 1 });
	double tilt = Deg(std::acos(Clamp(up.z, -1.0, 1.0)));
	// Numerical safety: if the state ever goes bad, end the ride here without logging the bad sample
	const bool finite = std::isfinite(s.acc.x + s.acc.y + s.acc.z + s.gyro.x + s.gyro.y + s.gyro.z + moto.X.z + tilt);
	if (!finite)
	{
		done = true; res.scenario += "_numeric";
		tilt = tlsRows.empty() ? 0.0 : tlsRows.back().tilt;
	}
	Row r;
	r.t = (float)t;
	r.ax = (float)(s.acc.x / kG); r.ay = (float)(s.acc.y / kG); r.az = (float)(s.acc.z / kG);
	r.gx = (float)Deg(s.gyro.x); r.gy = (float)Deg(s.gyro.y); r.gz = (float)Deg(s.gyro.z);
	r.spd = (float)spd; r.tilt = (float)tilt; r.lean = (float)Deg(lean); r.abn = abnormal ? 1 : 0;
	if (finite) tlsRows.push_back(r);

	if (crashed)
	{
		bool rest = spd < 0.2 && moto.wB.Len() < 0.25;
		if (rest) { if (restSince < 0) restSince = t; } else restSince = -1;
		if ((restSince >= 0 && t - restSince > 2.5) || t - res.confirmT > 12) done = true;
	}
	else if (t >= endT) done = true;
	// Rider lost the path (should not happen): end as it is
	if (!crashed && rider.idx < (int)rider.path.size())
	{
		double off = std::hypot(rider.path[rider.idx].x - moto.X.x, rider.path[rider.idx].y - moto.X.y);
		if (off > 12) { res.scenario += "_lost"; done = true; }
	}

	if (done)
	{
		res.finalTilt = tilt;
		res.duration = t;
		std::string out = "t_s,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,fall,speed_mps,tilt_deg,lean_deg,abnormal\n";
		out.reserve(tlsRows.size() * 80);
		char buf[200];
		for (const Row& q : tlsRows)
		{
			int fall = (crashed && q.t >= res.crashT) ? 1 : 0;
			std::snprintf(buf, sizeof(buf), "%.3f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%d,%.2f,%.1f,%.1f,%d\n",
				q.t, q.ax, q.ay, q.az, q.gx, q.gy, q.gz, fall, q.spd, q.tilt, q.lean, (int)q.abn);
			out += buf;
		}
		csv.swap(out);
		tlsRows.clear();
	}
}
} // namespace moto
