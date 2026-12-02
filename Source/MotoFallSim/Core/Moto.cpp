#include "Moto.h"

namespace moto
{
// Parts that touch the ground or obstacles in a crash (frame coordinates)
static const V3 kCrashPts[] = {
	{ 0.45,  0.20, 0.33 }, { 0.45, -0.20, 0.33 },  // footpegs
	{ 1.12,  0.37, 0.98 }, { 1.12, -0.37, 0.98 },  // handlebar ends
	{ 0.75,  0.22, 0.32 }, { 0.75, -0.22, 0.32 },  // engine cases
	{ -0.25, 0.12, 0.85 }, { -0.25, -0.12, 0.85 }, // tail
	{ 1.00,  0.33, 1.15 }, { 1.00, -0.33, 1.15 },  // mirrors
	{ 1.32,  0.00, 0.85 },                         // headlight
	{ 0.85,  0.00, 1.02 },                         // tank top
	{ 0.10, -0.22, 0.45 },                         // exhaust
	{ 0.40,  0.00, 0.92 },                         // seat
	{ 0.20,  0.00, 0.20 },                         // belly / frame bottom
};
static constexpr int kNumCrashPts = sizeof(kCrashPts) / sizeof(kCrashPts[0]);

std::string RandomizeBike(Rng& rng, MotoParams& P, bool cambodia)
{
	P = MotoParams();
	int type = rng.I(0, 4);
	if (cambodia)
	{
		// Cambodia: mostly 110-125 cc underbones (Honda Dream) and automatic scooters
		const double r = rng.U();
		type = r < 0.45 ? 1 : r < 0.80 ? 0 : r < 0.90 ? 4 : r < 0.97 ? 2 : 3;
	}
	const char* names[5] = { "scooter", "commuter125", "sport", "cruiser", "adventure" };
	switch (type)
	{
	case 0: // scooter: small wheels, engine on the swingarm (heavy rear unsprung)
		P.wheelbase = 1.30; P.caster = Rad(26); P.trail = 0.085; P.Rf = P.Rr = 0.24; P.crownF = P.crownR = 0.055;
		P.mBike = 110; P.muF = 9; P.muR = 16; P.cgBike = { 0.62, 0, 0.45 }; P.boxBike = { 1.6, 0.45, 0.7 };
		P.kF = 15000; P.travelF = 0.09; P.kR = 22000; P.travelR = 0.08; P.powerMax = 9000; P.driveForceMax = 1500;
		P.brakeTorqueF = 450; P.brakeTorqueR = 300; P.CdA = 0.45; P.IwF = 0.25; P.IwR = 0.35; P.abs = rng.P(0.4);
		break;
	case 1: // 125 cc commuter
		P.wheelbase = 1.30; P.caster = Rad(26); P.trail = 0.09; P.Rf = 0.29; P.Rr = 0.30; P.crownF = 0.05; P.crownR = 0.065;
		P.mBike = 120; P.muF = 12; P.muR = 16; P.cgBike = { 0.62, 0, 0.50 }; P.boxBike = { 1.8, 0.45, 0.75 };
		P.kF = 16000; P.kR = 24000; P.powerMax = 11000; P.driveForceMax = 1800;
		P.brakeTorqueF = 600; P.brakeTorqueR = 300; P.CdA = 0.5; P.IwF = 0.4; P.IwR = 0.55; P.abs = rng.P(0.5);
		break;
	case 3: // cruiser: long, raked, heavy, low
		P.wheelbase = 1.65; P.caster = Rad(31); P.trail = 0.14; P.Rf = 0.33; P.Rr = 0.33; P.crownF = 0.065; P.crownR = 0.10;
		P.mBike = 270; P.muF = 20; P.muR = 28; P.cgBike = { 0.75, 0, 0.50 }; P.boxBike = { 2.3, 0.6, 0.85 };
		P.kF = 22000; P.kR = 40000; P.travelR = 0.09; P.powerMax = 55000; P.driveForceMax = 4000;
		P.brakeTorqueF = 1100; P.brakeTorqueR = 600; P.CdA = 0.7; P.IwF = 0.8; P.IwR = 1.1; P.abs = rng.P(0.7);
		break;
	case 4: // adventure: 21" front, long travel, tall
		P.wheelbase = 1.55; P.caster = Rad(26); P.trail = 0.11; P.Rf = 0.37; P.Rr = 0.34; P.crownF = 0.055; P.crownR = 0.08;
		P.mBike = 210; P.muF = 16; P.muR = 22; P.cgBike = { 0.72, 0, 0.62 }; P.boxBike = { 2.1, 0.55, 0.9 };
		P.kF = 18000; P.travelF = 0.20; P.kR = 28000; P.travelR = 0.20; P.powerMax = 70000; P.driveForceMax = 3800;
		P.brakeTorqueF = 1000; P.brakeTorqueR = 450; P.CdA = 0.65; P.IwF = 0.7; P.IwR = 0.9; P.abs = rng.P(0.8);
		break;
	default: P.abs = rng.P(0.7); break; // sport (defaults)
	}
	// jitter everything a little: real bikes, tyres, wear, setups and riders all differ
	auto J = [&](double& v, double rel) { v *= rng.U(1 - rel, 1 + rel); };
	J(P.mBike, 0.10); J(P.cgBike.z, 0.05);
	J(P.kAlphaF, 0.2); J(P.kAlphaR, 0.2); J(P.kGammaF, 0.2); J(P.kGammaR, 0.2); J(P.kKappa, 0.2);
	P.sigma = rng.U(0.15, 0.30);
	J(P.kF, 0.15); J(P.kR, 0.15); J(P.cF, 0.25); J(P.cR, 0.25); J(P.kTyre, 0.15);
	const double sx = P.wheelbase / 1.40, sz = P.cgBike.z / 0.55;
	P.mRider = rng.U(50.0, 110.0);
	P.cgRider = { 0.58 * sx, 0, 1.00 * sz * rng.U(0.95, 1.05) };
	// where the MPU6050 is bolted
	static const V3 kMount[5] = { { 0.50, 0, 0.62 }, { 0.85, 0, 0.95 }, { 0.02, 0, 0.82 }, { 1.05, 0, 0.95 }, { 0.75, 0, 0.25 } };
	static const char* kMountName[5] = { "seat", "tank", "tail", "headstock", "engine" };
	const int mi = rng.I(0, 4);
	P.sensor = V3(kMount[mi].x * sx, rng.U(-0.08, 0.08), kMount[mi].z * sz);
	return std::string(names[type]) + "/" + kMountName[mi];
}

std::string AddLoad(Rng& rng, MotoParams& P)
{
	std::string tag;
	double m = P.mRider; V3 mc = P.cgRider * P.mRider; double len = P.boxRider.x, top = P.boxRider.z;
	const double r = rng.U();
	const int pax = r < 0.45 ? 0 : r < 0.80 ? 1 : r < 0.95 ? 2 : 3;      // family of 3-4 on one bike is common
	for (int k = 0; k < pax; ++k)
	{
		const bool child = k > 0 || rng.P(0.25);
		const double pm = child ? rng.U(15.0, 40.0) : rng.U(40.0, 80.0);
		// first passenger behind the rider, a small child often in front of the rider
		const V3 at = (child && k == pax - 1 && rng.P(0.4)) ? P.cgRider + V3(0.22, 0, -0.05) : P.cgRider + V3(-0.33 * (k + 1), 0, child ? -0.1 : 0.02);
		m += pm; mc = mc + at * pm; len += 0.3;
	}
	if (pax) tag += "/p" + std::to_string(pax);
	if (rng.P(pax ? 0.08 : 0.22))
	{
		// sacks of rice, crates, gas bottles... strapped high on the rear rack
		const double cm = rng.U(20.0, 150.0), hgt = rng.U(0.95, 1.35);
		m += cm; mc = mc + V3(0.05, 0, hgt) * cm; len += 0.2; top = std::max(top, hgt + 0.3);
		tag += "/cargo";
	}
	P.cgRider = mc / m; P.mRider = m; P.boxRider.x = len; P.boxRider.z = top;
	return tag;
}

static M3 BoxInertia(double m, const V3& s)
{
	return M3::Diag(m / 12 * (s.y * s.y + s.z * s.z), m / 12 * (s.x * s.x + s.z * s.z), m / 12 * (s.x * s.x + s.y * s.y));
}

void Moto::MassProps()
{
	const V3 axF(P.wheelbase, 0, P.Rf), axR(0, 0, P.Rr);
	mass = P.mBike + P.muF + P.muR + (riderOn ? P.mRider : 0.0);
	cg = (P.cgBike * P.mBike + axF * P.muF + axR * P.muR + (riderOn ? P.cgRider * P.mRider : V3())) / mass;
	I = BoxInertia(P.mBike, P.boxBike) + M3::PointMass(P.mBike, P.cgBike - cg)
	  + M3::PointMass(P.muF, axF - cg) + M3::PointMass(P.muR, axR - cg);
	if (riderOn) I = I + BoxInertia(P.mRider, P.boxRider) + M3::PointMass(P.mRider, P.cgRider - cg);
	Iinv = I.Inverse();
}

double Moto::Lean() const { V3 yb = q.Rotate({ 0, 1, 0 }); return std::asin(Clamp(yb.z, -1.0, 1.0)); }
double Moto::Heading() const { V3 xb = q.Rotate({ 1, 0, 0 }); return std::atan2(xb.y, xb.x); }
double Moto::Pitch() const { V3 xb = q.Rotate({ 1, 0, 0 }); return std::asin(Clamp(xb.z, -1.0, 1.0)); }

V3 Moto::FrontAxle() const
{
	V3 axis(-std::sin(P.caster), 0, std::cos(P.caster));
	V3 p = V3(P.wheelbase, 0, P.Rf) + axis * (wf.s - P.sagF);
	V3 A0(P.wheelbase + P.trail, 0, 0);
	p = A0 + Quat::AxisAngle(axis, steer).Rotate(p - A0);
	return FrameToWorld(p);
}
V3 Moto::RearAxle() const { return FrameToWorld(V3(0, 0, P.Rr) + V3(0, 0, 1) * (wr.s - P.sagR)); }

void Moto::Reset(const World& w, double x, double y, double heading, double speed, double lean)
{
	riderOn = true;
	MassProps();
	steer = 0;
	wf = WheelState(); wr = WheelState();
	ctl = MotoControls();
	bodyContact = obstacleContact = false; obstacleKind = -1; maxContactForce = 0; obstacleClosing = 0;

	Ground g = w.GroundAt(x, y);
	Ground gf = w.GroundAt(x + P.wheelbase * std::cos(heading), y + P.wheelbase * std::sin(heading));
	double pitch = -std::atan2(gf.z - g.z, P.wheelbase); // positive rotation about y = nose down
	q = Quat::FromYPR(heading, pitch, lean);
	double Ff = mass * kG * cg.x / P.wheelbase, Fr = mass * kG - Ff;
	preF = Ff - P.kF * P.sagF;
	preR = Fr - P.kR * P.sagR;
	V3 origin(x, y, g.z - Fr / P.kTyre);
	X = origin + q.Rotate(cg);
	v = q.Rotate({ speed, 0, 0 });
	wB = V3();
	wf.w = speed / P.Rf; wr.w = speed / P.Rr;
	wf.s = P.sagF; wr.s = P.sagR;
	lastAcc = V3();
}

void Moto::DropRider()
{
	if (!riderOn) return;
	V3 cgOld = cg;
	riderOn = false;
	MassProps();
	V3 d = q.Rotate(cg - cgOld);
	X += d;
	v += q.Rotate(wB).Cross(d);
}

void Moto::Wheel(const World& w, bool front, double dt, V3& F, V3& T)
{
	WheelState& W = front ? wf : wr;
	const V3 axis = front ? V3(-std::sin(P.caster), 0, std::cos(P.caster)) : V3(0, 0, 1);
	const double sag = front ? P.sagF : P.sagR;
	const double R = front ? P.Rf : P.Rr, rc = front ? P.crownF : P.crownR;
	V3 pAx = (front ? V3(P.wheelbase, 0, P.Rf) : V3(0, 0, P.Rr)) + axis * (W.s - sag);
	V3 nAx(0, 1, 0);
	if (front)
	{
		V3 A0(P.wheelbase + P.trail, 0, 0);
		Quat qs = Quat::AxisAngle(axis, steer);
		pAx = A0 + qs.Rotate(pAx - A0);
		nAx = qs.Rotate(nAx);
	}
	const V3 C = FrameToWorld(pAx);
	const V3 n = q.Rotate(nAx);
	const V3 axisW = q.Rotate(axis);
	const V3 wW = q.Rotate(wB);

	Ground g0 = w.GroundAt(C.x, C.y);
	const V3 u = g0.n;
	V3 radial = -(u - n * u.Dot(n));
	double Fz = 0, Fx = 0, Fy = 0;
	V3 Pc = C - u * R, el(1, 0, 0), et(0, 1, 0);
	W.inContact = false;
	if (radial.Len2() > 1e-4)
	{
		radial = radial.Norm();
		Pc = C + radial * (R - rc) - u * rc; // lowest point of the tyre crown
		Ground g = w.GroundAt(Pc.x, Pc.y);
		// Tyre enveloping: the tyre is a ring, not a point. Sample the road along the contact and take
		// the highest point after subtracting the ring's curvature, so small holes are bridged and
		// edges are met gradually (rigid-ring envelope model).
		el = n.Cross(u).Norm();
		double zEnv = g.z;
		for (double o : { -0.16, -0.08, 0.08, 0.16 })
		{
			const V3 Po = Pc + el * o;
			zEnv = std::max(zEnv, w.GroundAt(Po.x, Po.y).z - (R - std::sqrt(R * R - o * o)));
		}
		double pen = std::min((zEnv - Pc.z) * u.z, 0.12); // tyre can't be crushed more than 12 cm
		V3 vP = v + wW.Cross(Pc - X) + axisW * W.vs;
		double penRate = -vP.Dot(u);
		el = n.Cross(u).Norm();
		et = u.Cross(el);
		W.camber = std::asin(Clamp(n.Dot(u), -1.0, 1.0));
		W.surf = g.surf;
		if (pen > 0) Fz = std::max(0.0, P.kTyre * pen + P.cTyre * penRate);
		const double vl = vP.Dot(el), vt = vP.Dot(et);
		const double vw = W.w * R;
		if (Fz > 0)
		{
			W.inContact = true;
			const double avl = std::fabs(vl);
			const double dy = -vt - avl / P.sigma * W.yDef;
			const double dx = (vw - vl) - avl / P.sigma * W.xDef;
			W.yDef += dy * dt; W.xDef += dx * dt;
			const double kA = front ? P.kAlphaF : P.kAlphaR, kGm = front ? P.kGammaF : P.kGammaR;
			const double lowDamp = std::max(0.0, 1.0 - avl / 2.0);
			Fy = kA * Fz / P.sigma * (W.yDef + 0.03 * lowDamp * dy) - kGm * Fz * W.camber;
			Fx = P.kKappa * Fz / P.sigma * (W.xDef + 0.03 * lowDamp * dx);
			const double Fnom = 0.5 * mass * kG;
			W.mu = Clamp(g.mu * (1 - 0.08 * (Fz / Fnom - 1)), 0.5 * g.mu, 1.1 * g.mu);
			// Standing water: the tyre starts to aquaplane above ~12 m/s and loses most grip near
			// ~28 m/s (NASA 6.36*sqrt(p[kPa]) km/h at ~250 kPa); deeper water makes it worse
			if (g.water > 0.004)
				W.mu *= 1.0 - Clamp(0.55 + 4.0 * g.water, 0.0, 0.85) * Clamp((avl - 12.0) / 16.0, 0.0, 1.0);
			const double Fmax = W.mu * Fz, Fm = std::sqrt(Fx * Fx + Fy * Fy);
			W.saturated = Fm > Fmax;
			if (W.saturated)
			{
				// Past the peak the tyre slides and grip falls off (Pacejka-like): down to ~80% of peak
				// when the demanded force is 2.5x the peak. This is what lets a sliding rear step out and
				// then bite again with a kick (highside).
				const double over = Fm / Fmax;
				const double fall = 1.0 - 0.2 * std::min(1.0, (over - 1.0) / 1.5);
				double sc = Fmax * fall / Fm; Fx *= sc; Fy *= sc; W.xDef *= sc; W.yDef *= sc;
			}
			Fx -= P.crr * Fz * Sign(vl) * std::min(1.0, std::fabs(vl) / 0.5);
			if (g.water > 0.01)
			{
				// Water drag on the tyre ploughing through it (bow wave): 0.5 rho Cd w h v^2
				const double depth = std::min(g.water, R), wid = 2.2 * (front ? P.crownF : P.crownR);
				Fx -= 0.5 * 1000.0 * 0.9 * wid * depth * vl * std::fabs(vl);
			}
			W.slipAngle = std::atan2(-vt, std::max(avl, 0.1));
			W.slipRatio = (vw - vl) / std::max(avl, 1.0);
		}
		else
		{
			W.yDef *= 0.9; W.xDef *= 0.9; W.saturated = false;
		}

		// Wheel spin: drive, brake (with lock-up), tyre reaction
		const double Iw = front ? P.IwF : P.IwR;
		double Tdrive = 0;
		if (!front && riderOn)
			Tdrive = ctl.throttle * std::min(P.driveForceMax, P.powerMax / std::max(vl, 1.0)) * R;
		double Tb = (front ? ctl.brakeF : ctl.brakeR) * (front ? P.brakeTorqueF : P.brakeTorqueR);
		if (!riderOn) Tb = 0;
		if (P.abs && W.slipRatio < -0.10 && vl > 2.0) Tb *= 0.2;
		W.w += (Tdrive - Fx * R) / Iw * dt;
		double dw = Tb / Iw * dt;
		if (std::fabs(W.w) <= dw) { W.w = 0; W.locked = Tb > 0 && std::fabs(vl) > 0.5; }
		else { W.w -= Sign(W.w) * dw; W.locked = false; }
	}

	// Suspension: unsprung mass on its axis between the tyre and the spring/damper
	const V3 Ft = u * Fz + el * Fx + et * Fy;
	const double travel = front ? P.travelF : P.travelR;
	const double k = front ? P.kF : P.kR, c = front ? P.cF : P.cR, pre = front ? preF : preR;
	const double mu = front ? P.muF : P.muR;
	const double FtAx = Ft.Dot(axisW);
	double Fs = pre + k * W.s + c * W.vs;
	if (W.s > travel) Fs += 300000.0 * (W.s - travel) + 3000.0 * W.vs; // bottoming
	W.vs += ((FtAx - Fs) / mu - lastAcc.Dot(axisW)) * dt;
	W.s += W.vs * dt;
	double FframeAx = Fs;
	if (W.s <= 0) { W.s = 0; if (W.vs < 0) W.vs = 0; FframeAx = std::max(0.0, FtAx); } // topped out
	const V3 Fsus = axisW * FframeAx;
	const V3 Fperp = Ft - axisW * FtAx;
	F += Fsus + Fperp;
	T += (C - X).Cross(Fsus) + (Pc - X).Cross(Fperp);

	// Gyroscopic reaction of the spinning wheel on the frame
	const V3 H = n * ((front ? P.IwF : P.IwR) * W.w);
	T -= wW.Cross(H);

	W.Fz = Fz; W.Fx = Fx; W.Fy = Fy; W.contact = Pc;
}

void Moto::Contacts(const World& w, V3& F, V3& T)
{
	const double kC = 120000, cC = 2500, r = 0.03;
	const V3 wW = q.Rotate(wB);
	auto apply = [&](const V3& Pt, const V3& n, double pen, const V3& vRel, double mu)
	{
		double vn = vRel.Dot(n);
		pen = std::min(pen, 0.08); // a part can never be pushed 8+ cm into the ground in one step (steep steps)
		double N = std::max(0.0, kC * pen - cC * vn);
		if (N <= 0) return 0.0;
		V3 vt = vRel - n * vn;
		V3 Fc = n * N - vt * (mu * N / std::max(vt.Len(), 0.15));
		F += Fc;
		T += (Pt - X).Cross(Fc);
		return N;
	};
	for (int i = 0; i < kNumCrashPts; ++i)
	{
		const V3& cp = kCrashPts[i];
		const V3 Pt = FrameToWorld(V3(cp.x * P.wheelbase / 1.40, cp.y, cp.z * P.cgBike.z / 0.55)); // parts scale with the bike
		const V3 vP = v + wW.Cross(Pt - X);
		Ground g = w.GroundAt(Pt.x, Pt.y);
		double pen = g.z - (Pt.z - r);
		if (pen > 0)
		{
			double N = apply(Pt, g.n, pen * g.n.z, vP, g.slideMu);
			if (N > 100) bodyContact = true;
			maxContactForce = std::max(maxContactForce, N);
		}
		V3 nO, vO; double penO; int kind;
		if (w.ObstacleContact(Pt, 0.05, nO, penO, vO, kind))
		{
			double N = apply(Pt, nO, penO, vP - vO, 0.5);
			if (N > 100) { obstacleContact = true; obstacleKind = kind; obstacleClosing = std::max(obstacleClosing, -(vP - vO).Dot(nO)); }
			maxContactForce = std::max(maxContactForce, N);
		}
	}
	// Front and rear of the tyres against obstacles (kerb faces are part of the road height)
	const V3 fwd = q.Rotate({ 1, 0, 0 });
	const V3 tips[2] = { FrontAxle() + fwd * P.Rf, RearAxle() - fwd * P.Rr };
	for (const V3& Tip : tips)
	{
		V3 nO, vO; double penO; int kind;
		if (w.ObstacleContact(Tip, 0.05, nO, penO, vO, kind))
		{
			const V3 vRel = v + wW.Cross(Tip - X) - vO;
			double N = apply(Tip, nO, penO, vRel, 0.7);
			if (N > 100) { obstacleContact = true; obstacleKind = kind; obstacleClosing = std::max(obstacleClosing, -vRel.Dot(nO)); }
			maxContactForce = std::max(maxContactForce, N);
		}
	}
}

void Moto::SubStep(const World& w, double dt, V3& accOut, V3& wdotOut)
{
	// Steering actuator: the rider's arms (rate limited), or a free front end after a crash
	double target = ctl.steerTarget, rate = 4.0;
	if (!riderOn) { target = std::fabs(Lean()) > 0.5 ? -0.5 * Sign(Lean()) : steer; rate = 3.0; }
	steer += Clamp(target - steer, -rate * dt, rate * dt);
	steer = Clamp(steer, -0.6, 0.6);

	V3 F = V3(0, 0, -kG * mass) + extForce, T;
	Wheel(w, true, dt, F, T);
	Wheel(w, false, dt, F, T);
	Contacts(w, F, T);
	const double sp = v.Len();
	F -= v * (0.5 * 1.2 * (riderOn ? P.CdA : 0.4) * sp);

	V3 Tb = q.Unrotate(T);
	if (riderOn && ctl.feetDown)
	{
		// Feet on the ground hold the bike up at walking pace
		double lean = Lean();
		// a leg can only hold the bike up to ~25-35 deg of lean
		const double grip = Clamp(1.0 - (std::fabs(lean) - 0.45) / 0.15, 0.0, 1.0);
		// legs push with a limited force: a heavily loaded bike (passengers, cargo) is much harder to hold
		const double hold = std::min(mass * kG * 0.9 * 1.5, 3200.0);
		Tb.x += -(hold * lean + 600.0 * wB.x) * grip;
	}
	const V3 a = F / mass;
	const V3 wdot = Iinv * (Tb - wB.Cross(I * wB));
	v += a * dt;
	X += v * dt;
	wB += wdot * dt;
	q = q.IntegrateBody(wB, dt);
	lastAcc = a;
	accOut = a; wdotOut = wdot;
}

ImuSample Moto::Step(const World& w, double dt)
{
	const int n = std::max(1, (int)std::lround(dt / 0.001));
	const double h = dt / n;
	ImuSample s;
	bodyContact = false; obstacleContact = false; maxContactForce = 0; obstacleClosing = 0;
	for (int i = 0; i < n; ++i)
	{
		V3 a, wd;
		SubStep(w, h, a, wd);
		// IMU: specific force at the sensor point, in frame axes
		const V3 r = q.Rotate(P.sensor - cg);
		const V3 wW = q.Rotate(wB);
		const V3 aS = a + q.Rotate(wd).Cross(r) + wW.Cross(wW.Cross(r));
		s.acc += q.Unrotate(aS + V3(0, 0, kG));
		s.gyro += wB;
	}
	s.acc *= 1.0 / n; s.gyro *= 1.0 / n;
	return s;
}
} // namespace moto
