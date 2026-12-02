#include "World.h"
#include <complex>

namespace moto
{
static void AddRoadFeatures(World& w, Rng& rng);

const char* SurfaceName(Surface s)
{
	switch (s)
	{
	case Surface::Asphalt: return "asphalt";
	case Surface::Marking: return "marking";
	case Surface::Manhole: return "manhole";
	case Surface::Gravel: return "gravel";
	case Surface::Oil: return "oil";
	case Surface::Sand: return "sand";
	case Surface::Concrete: return "concrete";
	case Surface::Curb: return "curb";
	case Surface::Grass: return "grass";
	case Surface::Dirt: return "dirt";
	case Surface::Mud: return "mud";
	case Surface::Ice: return "ice";
	case Surface::Leaves: return "leaves";
	case Surface::Laterite: return "laterite";
	case Surface::Water: return "water";
	case Surface::Steel: return "steel";
	case Surface::Wood: return "wood";
	default: return "?";
	}
}

void Edge::PointAt(double s, double& x, double& y, double& hdg) const
{
	s = Clamp(s, 0.0, length);
	size_t i = (size_t)std::min<double>((double)(ps.size() - 2), std::max(0.0, s / (length / (ps.size() - 1))));
	while (i + 2 < ps.size() && ps[i + 1] < s) ++i;
	while (i > 0 && ps[i] > s) --i;
	double seg = ps[i + 1] - ps[i];
	double t = seg > 1e-9 ? (s - ps[i]) / seg : 0.0;
	x = px[i] + (px[i + 1] - px[i]) * t;
	y = py[i] + (py[i + 1] - py[i]) * t;
	hdg = std::atan2(py[i + 1] - py[i], px[i + 1] - px[i]);
}

double Edge::EmbankAt(double s) const
{
	// Raised road body; within 30 m of a junction it ramps to the junction's level
	auto sm = [](double u) { u = Clamp(u, 0.0, 1.0); return u * u * (3 - 2 * u); };
	double e = embank;
	e = embA + (e - embA) * sm(s / 30.0);
	e = embB + (e - embB) * sm((length - s) / 30.0);
	return e;
}

V3 Car::Half() const
{
	switch (kind)
	{
	case Moto: return { 1.0, 0.38, 0.65 };
	case TukTuk: return { 1.9, 0.75, 0.9 };   // motorbike pulling a passenger trailer (remork)
	case Truck: return { 4.5, 1.25, 1.6 };
	case Suv: return { 2.4, 0.95, 0.9 };
	default: return { 2.25, 0.9, 0.72 };
	}
}

// Deterministic 0..1 hash (slab faults, broken asphalt edges)
static double Hash01(int64_t k)
{
	uint64_t x = (uint64_t)k * 0x9E3779B97F4A7C15ull; x ^= x >> 29; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 32;
	return (double)(x >> 11) * (1.0 / 9007199254740992.0);
}

// ------------------------------------------------------------------ generation

void World::Generate(uint64_t seed)
{
	Rng rng(seed);
	nodes.clear(); edges.clear(); obstacles.clear(); features.clear(); cars.clear();
	for (int i = 0; i < 4; ++i)
	{
		hillA[i] = cambodia ? rng.U(0.15, 0.6) : rng.U(3.0, 9.0); // Cambodia: flat Mekong / Tonle Sap floodplain
		double lambda = rng.U(250.0, 800.0), ang = rng.U(0.0, 2 * kPi);
		hillKx[i] = 2 * kPi / lambda * std::cos(ang);
		hillKy[i] = 2 * kPi / lambda * std::sin(ang);
		hillPh[i] = rng.U(0.0, 2 * kPi);
	}
	AddCity(rng);
	AddRural(rng);
	AddTrails(rng);
	// junction level = highest embankment of the roads that meet there
	nodeEmb.assign(nodes.size(), 0.0);
	for (const Edge& E : edges) if (!E.city) { nodeEmb[E.a] = std::max(nodeEmb[E.a], E.embank); nodeEmb[E.b] = std::max(nodeEmb[E.b], E.embank); }
	for (int i = 0; i < (int)nodes.size(); ++i) if (nodes[i].city) nodeEmb[i] = 0;
	for (Edge& E : edges) { E.embA = nodeEmb[E.a]; E.embB = nodeEmb[E.b]; }
	BuildSegGrid();
	AddRoadside(rng);
	AddRoadFeatures(*this, rng);
	if (cambodia) AddCambodiaExtras(rng);
	BuildGrids();
}

double World::Terrain(double x, double y) const
{
	double r = std::sqrt(x * x + y * y);
	double w = Clamp((r - cityHalf - 80.0) / 250.0, 0.0, 1.0);
	w = w * w * (3 - 2 * w);
	if (w <= 0) return 0.0;
	double h = 0;
	for (int i = 0; i < 4; ++i) h += hillA[i] * std::sin(hillKx[i] * x + hillKy[i] * y + hillPh[i]);
	return w * h;
}

int World::AddEdge(int a, int b, const std::vector<double>& xs, const std::vector<double>& ys, Rng& rng, bool city)
{
	Edge e;
	e.a = a; e.b = b; e.city = city;
	// Resample to ~2 m spacing
	std::vector<double> cum(xs.size(), 0.0);
	for (size_t i = 1; i < xs.size(); ++i) cum[i] = cum[i - 1] + std::hypot(xs[i] - xs[i - 1], ys[i] - ys[i - 1]);
	double L = cum.back();
	int n = std::max(2, (int)std::ceil(L / 2.0) + 1);
	size_t j = 0;
	for (int k = 0; k < n; ++k)
	{
		double s = L * k / (n - 1);
		while (j + 2 < cum.size() && cum[j + 1] < s) ++j;
		double seg = cum[j + 1] - cum[j];
		double t = seg > 1e-9 ? (s - cum[j]) / seg : 0.0;
		e.px.push_back(xs[j] + (xs[j + 1] - xs[j]) * t);
		e.py.push_back(ys[j] + (ys[j + 1] - ys[j]) * t);
		e.ps.push_back(s);
	}
	e.length = L;
	int id = (int)edges.size();
	edges.push_back(e);
	nodes[a].edges.push_back(id);
	nodes[b].edges.push_back(id);
	(void)rng; // the caller sets the road class, then builds the profile
	return id;
}

void World::MakeProfile(Edge& e, Rng& rng)
{
	// ISO 8608: Gd(n) = Gd(n0) * (n / n0)^-2, n0 = 0.1 cycles/m. Class centre values (m^3).
	static const double kGd0[5] = { 16e-6, 64e-6, 256e-6, 1024e-6, 4096e-6 };
	const double gd0 = kGd0[e.iso] * rng.U(0.6, 1.4);
	const int M = 150;
	const double n1 = 0.05, n2 = 9.5; // wavelengths 20 m .. 0.1 m (longer ones are terrain)
	const size_t N = (size_t)(e.length / kProfDs) + 2;
	for (int p = 0; p < 2; ++p)
	{
		std::vector<std::complex<double>> c(M), rot(M);
		std::vector<double> amp(M);
		for (int i = 0; i < M; ++i)
		{
			double na = n1 * std::pow(n2 / n1, (double)i / M), nb = n1 * std::pow(n2 / n1, (double)(i + 1) / M);
			double nc = std::sqrt(na * nb), dn = nb - na;
			amp[i] = std::sqrt(2.0 * gd0 * std::pow(nc / 0.1, -2.0) * dn);
			c[i] = std::polar(amp[i], rng.U(0.0, 2 * kPi));
			rot[i] = std::polar(1.0, 2 * kPi * nc * kProfDs);
		}
		std::vector<float>& prof = p == 0 ? e.prof1 : e.prof2;
		prof.resize(N);
		for (size_t k = 0; k < N; ++k)
		{
			double v = 0;
			for (int i = 0; i < M; ++i) { v += c[i].real(); c[i] *= rot[i]; }
			prof[k] = (float)v;
			if ((k & 1023) == 1023)
				for (int i = 0; i < M; ++i) c[i] *= amp[i] / std::abs(c[i]);
		}
	}
}

void World::AddCity(Rng& rng)
{
	const int N = 6;
	const double B = 2 * cityHalf / (N - 1);
	for (int i = 0; i < N; ++i)
		for (int j = 0; j < N; ++j)
		{
			Node n; n.x = -cityHalf + i * B; n.y = -cityHalf + j * B; n.city = true;
			n.stopSign = rng.P(cambodia ? 0.08 : 0.35); // Phnom Penh: most junctions are uncontrolled
			nodes.push_back(n);
		}
	auto id = [N](int i, int j) { return i * N + j; };
	auto road = [&](int a, int b, bool avenue)
	{
		std::vector<double> xs{ nodes[a].x, nodes[b].x }, ys{ nodes[a].y, nodes[b].y };
		int e = AddEdge(a, b, xs, ys, rng, true);
		Edge& E = edges[e];
		E.lanesEach = avenue ? 2 : 1;
		E.parkW = avenue ? 0.0 : 2.2;
		E.halfW = E.lanesEach * E.laneW + E.parkW;
		E.sideW = 3.0;
		E.curbH = 0.03 + 0.02 * E.halfW;
		E.speedLimit = avenue ? 16.7 : 13.9;
		double r = rng.U();
		E.iso = r < 0.05 ? 0 : (r < 0.55 ? 1 : (r < 0.9 ? 2 : 3));
		if (cambodia) { E.iso = r < 0.4 ? 1 : (r < 0.85 ? 2 : 3); E.speedLimit = avenue ? 13.9 : 11.1; E.curbH = 0.15; } // 40-50 km/h, worn streets, high kerbs
		if (cambodia && !avenue && r >= 0.92) { E.iso = 4; E.speedLimit = 7.0; } // broken-up side streets (class E): riders slow to ~25 km/h
		MakeProfile(E, rng);
	};
	for (int i = 0; i < N; ++i)
		for (int j = 0; j < N; ++j)
		{
			if (i + 1 < N) road(id(i, j), id(i + 1, j), j == N / 2);
			if (j + 1 < N) road(id(i, j), id(i, j + 1), i == N / 2);
		}
}

// Cambodian national road (NR): two 3.5 m asphalt/DBST lanes on a raised embankment above the rice
// paddies, a 2 m laterite shoulder that motorbikes ride on, a crumbling asphalt edge, 80 km/h.
static void NationalRoad(Edge& E, Rng& rng)
{
	E.kind = Edge::National; E.sideW = rng.U(1.5, 2.5); E.embank = rng.U(1.0, 1.8);
	E.edgeBreak = rng.U(0.2, 0.6); E.speedLimit = 22.2;
	double r = rng.U(); E.iso = r < 0.15 ? 0 : (r < 0.7 ? 1 : 2);
}

void World::AddRural(Rng& rng)
{
	const int N = 6;
	const double R0 = 950.0;
	// City exits along the two avenues, joined to the loop by straight connectors.
	const int cityExit[4] = { (N - 1) * N + N / 2, 0 * N + N / 2, (N / 2) * N + (N - 1), (N / 2) * N + 0 };
	double jt[4];
	for (int k = 0; k < 4; ++k) jt[k] = std::atan2(nodes[cityExit[k]].y, nodes[cityExit[k]].x);
	// order junctions by angle
	int order[4] = { 0, 1, 2, 3 };
	std::sort(order, order + 4, [&](int a, int b) { return jt[a] < jt[b]; });

	// Loop radius: base circle plus localised bends (S-curves and hairpins of 45..300 m radius).
	struct Bend { double th, A, w; };
	std::vector<Bend> bends;
	int nb = rng.I(12, 18);
	for (int i = 0; i < nb; ++i)
	{
		Bend b; b.th = rng.U(-kPi, kPi);
		bool nearJ = false;
		for (double t : jt) if (std::fabs(WrapPi(b.th - t)) < 0.18) nearJ = true;
		if (nearJ) { --i; continue; }
		b.A = (cambodia ? rng.U(10.0, 50.0) : rng.U(30.0, 120.0)) * (rng.P(0.5) ? 1 : -1); // Cambodian national roads: long straights, gentle bends
		b.w = rng.U(60.0, 220.0) / R0;
		bends.push_back(b);
	}
	auto radius = [&](double th)
	{
		double r = R0;
		for (const Bend& b : bends) { double d = WrapPi(th - b.th) / b.w; r += b.A * std::exp(-d * d); }
		return r;
	};

	int loopNode[4];
	for (int k = 0; k < 4; ++k)
	{
		double th = jt[order[k]];
		Node n; n.x = radius(th) * std::cos(th); n.y = radius(th) * std::sin(th); n.city = false;
		loopNode[k] = (int)nodes.size();
		nodes.push_back(n);
	}
	for (int k = 0; k < 4; ++k)
	{
		double t0 = jt[order[k]], t1 = jt[order[(k + 1) % 4]];
		if (t1 <= t0) t1 += 2 * kPi;
		std::vector<double> xs, ys;
		int steps = (int)((t1 - t0) * R0 / 0.5);
		for (int i = 0; i <= steps; ++i)
		{
			double th = t0 + (t1 - t0) * i / steps, r = radius(th);
			xs.push_back(r * std::cos(th)); ys.push_back(r * std::sin(th));
		}
		xs.front() = nodes[loopNode[k]].x; ys.front() = nodes[loopNode[k]].y;
		xs.back() = nodes[loopNode[(k + 1) % 4]].x; ys.back() = nodes[loopNode[(k + 1) % 4]].y;
		int e = AddEdge(loopNode[k], loopNode[(k + 1) % 4], xs, ys, rng, false);
		Edge& E = edges[e];
		E.lanesEach = 1; E.parkW = 0; E.halfW = 3.5; E.sideW = 1.0; E.curbH = 0; E.speedLimit = 25.0;
		double r = rng.U(); E.iso = r < 0.3 ? 0 : (r < 0.8 ? 1 : 2);
		if (cambodia) NationalRoad(E, rng);
		MakeProfile(E, rng);
	}
	for (int k = 0; k < 4; ++k)
	{
		int c = cityExit[order[k]], l = loopNode[k];
		std::vector<double> xs{ nodes[c].x, nodes[l].x }, ys{ nodes[c].y, nodes[l].y };
		int e = AddEdge(c, l, xs, ys, rng, false);
		Edge& E = edges[e];
		E.lanesEach = 1; E.parkW = 0; E.halfW = 3.5; E.sideW = 1.0; E.curbH = 0; E.speedLimit = 22.0;
		double r = rng.U(); E.iso = r < 0.3 ? 0 : (r < 0.8 ? 1 : 2);
		if (cambodia) NationalRoad(E, rng);
		MakeProfile(E, rng);
	}
	extent = R0 + 250;
}

void World::AddTrails(Rng& rng)
{
	// Unpaved tracks that leave the country loop at one junction and rejoin it at the next,
	// swinging 120-250 m outside the loop over the hills.
	std::vector<int> loopNodes;
	for (int i = 0; i < (int)nodes.size(); ++i) if (!nodes[i].city && nodes[i].edges.size() >= 2) loopNodes.push_back(i);
	std::sort(loopNodes.begin(), loopNodes.end(), [&](int a, int b) { return std::atan2(nodes[a].y, nodes[a].x) < std::atan2(nodes[b].y, nodes[b].x); });
	for (size_t k = 0; k + 1 < loopNodes.size(); k += 2)
	{
		const Node& A = nodes[loopNodes[k]]; const Node& B = nodes[loopNodes[k + 1]];
		double t0 = std::atan2(A.y, A.x), t1 = std::atan2(B.y, B.x);
		if (t1 <= t0) t1 += 2 * kPi;
		const double rA = std::hypot(A.x, A.y), rB = std::hypot(B.x, B.y), out = rng.U(120.0, 250.0);
		const double w1 = rng.U(0.0, 6.28), w2 = rng.U(0.0, 6.28), a1 = rng.U(8.0, 18.0), a2 = rng.U(1.0, 3.0); // bends of ~40 m radius or more
		std::vector<double> xs, ys;
		const int n = 900;
		for (int i = 0; i <= n; ++i)
		{
			double u = (double)i / n;
			double th = t0 + (t1 - t0) * u;
			double bump = std::sin(kPi * u);                  // out and back in
			double r = rA + (rB - rA) * u + out * std::pow(bump, 0.6)
			         + bump * (a1 * std::sin(9 * u * 6.28 + w1) + a2 * std::sin(23 * u * 6.28 + w2));
			xs.push_back(r * std::cos(th)); ys.push_back(r * std::sin(th));
		}
		xs.front() = A.x; ys.front() = A.y; xs.back() = B.x; ys.back() = B.y;
		int e = AddEdge(loopNodes[k], loopNodes[k + 1], xs, ys, rng, false);
		Edge& E = edges[e];
		E.trail = true; E.lanesEach = 1; E.laneW = 2.5; E.parkW = 0; E.halfW = 1.6; E.sideW = 0; E.curbH = 0;
		const double rough = rng.U();
		E.speedLimit = 11.0; E.iso = rough < 0.6 ? 2 : 3; // gravel/dirt road: ISO class C-D
		if (cambodia)
		{
			// Red laterite road (most rural roads in Cambodia): 5-7 m wide, crowned, washboard ripples,
			// wheel ruts from trucks, raised a little above the paddies, concrete slabs through villages
			E.kind = Edge::Laterite; E.halfW = rng.U(2.5, 3.5); E.laneW = 2.0 * E.halfW / 2; E.sideW = rng.U(0.5, 1.0);
			E.embank = rng.U(0.4, 0.9); E.speedLimit = 13.9;
			if (rough >= 0.85) { E.iso = 4; E.speedLimit = 8.3; } // neglected after the rains: class E, ~30 km/h
			E.washA = rng.P(0.75) ? rng.U(0.006, 0.02) : 0.0; E.washL = rng.U(0.55, 1.0);
			E.rutDepth = rng.P(0.6) ? rng.U(0.015, 0.05) : 0.0;
			for (double sv = rng.U(150.0, 500.0); sv < E.length - 300; sv += rng.U(600.0, 1400.0))
				E.villages.push_back({ sv, sv + rng.U(150.0, 400.0) });
		}
		MakeProfile(E, rng);
		// Rocks and mud patches on the track
		for (double sp = rng.U(10.0, 40.0); sp < E.length - 10; sp += rng.U(30.0, 90.0) * (cambodia ? 2.5 : 1.0))
		{
			double x, y, hh; E.PointAt(sp, x, y, hh);
			double d = rng.U(-1.2, 1.2);
			Feature f; f.x = x - std::sin(hh) * d; f.y = y + std::cos(hh) * d;
			if (rng.P(0.8)) { f.type = Feature::Rock; f.rx = f.ry = rng.U(0.06, 0.18); f.depth = rng.U(0.02, 0.07); }
			else { f.type = Feature::MudPatch; f.rx = rng.U(1.0, 4.0); f.ry = rng.U(0.8, 2.0); f.depth = -rng.U(0.01, 0.04); f.yaw = hh; }
			features.push_back(f);
		}
	}
}

void World::AddRoadside(Rng& rng)
{
	const int N = 6;
	const double B = 2 * cityHalf / (N - 1);
	// Buildings in each city block
	for (int i = 0; i + 1 < N; ++i)
		for (int j = 0; j + 1 < N; ++j)
		{
			auto hw = [&](bool avenue) { return avenue ? 7.0 : 5.7; };
			double x0 = -cityHalf + i * B + hw(i == N / 2) + 3.0 + 2.0;
			double x1 = -cityHalf + (i + 1) * B - hw(i + 1 == N / 2) - 3.0 - 2.0;
			double y0 = -cityHalf + j * B + hw(j == N / 2) + 3.0 + 2.0;
			double y1 = -cityHalf + (j + 1) * B - hw(j + 1 == N / 2) - 3.0 - 2.0;
			bool park = rng.P(0.12);
			for (int a = 0; a < 2; ++a)
				for (int b = 0; b < 2; ++b)
				{
					double px0 = x0 + (x1 - x0) * a / 2, px1 = x0 + (x1 - x0) * (a + 1) / 2;
					double py0 = y0 + (y1 - y0) * b / 2, py1 = y0 + (y1 - y0) * (b + 1) / 2;
					if (park)
					{
						for (int t = 0; t < 4; ++t)
						{
							Obstacle o; o.kind = Obstacle::Tree; o.cyl = true;
							o.c = { rng.U(px0 + 3, px1 - 3), rng.U(py0 + 3, py1 - 3), 3.0 + 0.03 };
							o.h = { rng.U(0.15, 0.3), 0, 3.0 };
							obstacles.push_back(o);
						}
						continue;
					}
					Obstacle o; o.kind = Obstacle::Building;
					double fx = rng.U(0.7, 0.95), fy = rng.U(0.7, 0.95), hgt = rng.U(6.0, 36.0);
					o.c = { (px0 + px1) / 2, (py0 + py1) / 2, hgt / 2 + 0.03 };
					o.h = { (px1 - px0) * fx / 2, (py1 - py0) * fy / 2, hgt / 2 };
					o.color = rng.I(0, 7);
					obstacles.push_back(o);
				}
		}

	for (int e = 0; e < (int)edges.size(); ++e)
	{
		const Edge& E = edges[e];
		auto place = [&](double s, double d, double& x, double& y, double& h)
		{
			double cx, cy; E.PointAt(s, cx, cy, h);
			x = cx - std::sin(h) * d; y = cy + std::cos(h) * d;
		};
		if (E.city)
		{
			// Street lights on both sidewalks
			for (double s = 15; s < E.length - 15; s += 30)
				for (int side = -1; side <= 1; side += 2)
				{
					Obstacle o; o.kind = Obstacle::Pole; o.cyl = true;
					double x, y, h; place(s, side * (E.halfW + E.sideW - 0.6), x, y, h);
					o.c = { x, y, 4.0 + 0.03 }; o.h = { 0.12, 0, 4.0 };
					if (ClearOfRoads(x, y, 0.3, e)) obstacles.push_back(o);
				}
			// Parked cars in the parking strips
			if (E.parkW > 0)
				for (int side = -1; side <= 1; side += 2)
					for (double s = 14 + rng.U(0, 4); s < E.length - 14; s += rng.U(5.5, 9.0))
					{
						if (cambodia && !rng.P(0.3))
						{
							// Phnom Penh kerbside: rows of parked motorbikes and street-food carts
							for (double s2 = s; s2 < s + 5.0 && s2 < E.length - 14; s2 += rng.U(0.8, 1.1))
							{
								if (!rng.P(0.75)) continue;
								Obstacle o; const bool cart = rng.P(0.06);
								o.kind = cart ? Obstacle::Cart : Obstacle::ParkedMoto;
								double x, y, h; place(s2, side * (E.lanesEach * E.laneW + E.parkW * (cart ? 0.5 : 0.72)), x, y, h);
								o.h = cart ? V3(0.9, 0.6, 0.8) : V3(0.95, 0.35, 0.55);
								o.c = { x, y, o.h.z - 0.02 * E.halfW }; o.yaw = cart ? h : h + side * Rad(rng.U(55.0, 80.0)); // motos parked at an angle
								o.color = rng.I(0, 7);
								obstacles.push_back(o);
								if (cart) s2 += 1.0;
							}
							continue;
						}
						if (!rng.P(0.45)) continue;
						Obstacle o; o.kind = Obstacle::ParkedCar;
						double x, y, h; place(s, side * (E.lanesEach * E.laneW + E.parkW / 2), x, y, h);
						o.c = { x, y, 0.72 - 0.02 * E.halfW }; o.yaw = h + (side > 0 ? kPi : 0); o.h = { 2.2, 0.88, 0.72 };
						o.color = rng.I(0, 7);
						if (ClearOfRoads(x, y, -E.halfW + 0.5, e)) obstacles.push_back(o);
					}
		}
		else
		{
			for (double s = 4; s < E.length - 4; s += rng.U(8.0, 25.0))
				for (int side = -1; side <= 1; side += 2)
				{
					if (!rng.P(cambodia ? 0.25 : 0.55)) continue;
					Obstacle o; o.kind = Obstacle::Tree; o.cyl = true;
					double x, y, h; place(s, side * (E.halfW + E.sideW + rng.U(cambodia ? 5.0 : 2.5, cambodia ? 30.0 : 12.0)), x, y, h);
					o.c = { x, y, Terrain(x, y) + 3.0 }; o.h = { rng.U(0.15, 0.3), 0, 3.0 };
					if (cambodia && rng.P(0.6)) { o.kind = Obstacle::Palm; o.h = { 0.2, 0, 6.0 }; o.c.z = Terrain(x, y) + 6.0; } // sugar palms on the paddy dykes
					if (ClearOfRoads(x, y, 1.5, -1)) obstacles.push_back(o);
				}
			// Guardrails on the outside of tight curves (not on dirt tracks)
			for (size_t i = 1; !E.trail && !cambodia && i + 1 < E.px.size(); i += 2)
			{
				double h1 = std::atan2(E.py[i] - E.py[i - 1], E.px[i] - E.px[i - 1]);
				double h2 = std::atan2(E.py[i + 1] - E.py[i], E.px[i + 1] - E.px[i]);
				double ds = E.ps[i + 1] - E.ps[i - 1];
				double k = WrapPi(h2 - h1) / std::max(ds * 0.5, 0.1);
				if (std::fabs(k) < 1.0 / 250.0) continue;
				double side = k > 0 ? -1.0 : 1.0; // outside of a left curve is the right side
				double h = std::atan2(E.py[i + 1] - E.py[i - 1], E.px[i + 1] - E.px[i - 1]);
				double d = side * (E.halfW + E.sideW + 0.45); // concrete Jersey barrier, 0.64 m wide
				Obstacle o; o.kind = Obstacle::Guardrail;
				double x = E.px[i] - std::sin(h) * d, y = E.py[i] + std::cos(h) * d;
				o.c = { x, y, Terrain(E.px[i], E.py[i]) - 0.02 * E.halfW + 0.41 }; o.yaw = h; o.h = { ds / 2 + 0.05, 0.32, 0.41 };
				if (ClearOfRoads(x, y, 0.2, e)) obstacles.push_back(o);
			}
		}
	}
}

static void AddRoadFeatures(World& w, Rng& rng)
{
	// Permanent features: manholes and speed bumps (city), potholes by ISO class (more on worse roads)
	static const double kPotholesPer100m[5] = { 0.03, 0.15, 0.5, 1.4, 2.5 };
	for (const Edge& E : w.edges)
	{
		auto at = [&](double s, double d, double& x, double& y, double& h)
		{
			double cx, cy; E.PointAt(s, cx, cy, h);
			x = cx - std::sin(h) * d; y = cy + std::cos(h) * d;
		};
		double drive = E.lanesEach * E.laneW;
		if (E.city)
			for (double s = rng.U(10.0, 40.0); s < E.length - 10; s += rng.U(35.0, 90.0))
			{
				Feature f; f.type = Feature::Manhole; f.rx = f.ry = 0.33; f.depth = rng.U(-0.012, 0.006);
				double h; at(s, rng.U(-drive + 0.5, drive - 0.5), f.x, f.y, h);
				w.features.push_back(f);
			}
		int nPot = (int)(E.length / 100.0 * kPotholesPer100m[E.iso] + rng.U());
		for (int i = 0; i < nPot; ++i)
		{
			Feature f; f.type = Feature::Pothole; f.rx = rng.U(0.15, 0.6); f.ry = rng.U(0.15, 0.5);
			f.depth = -rng.U(0.025, 0.08);
			double h; at(rng.U(5.0, E.length - 5), rng.U(-drive + 0.3, drive - 0.3), f.x, f.y, h);
			f.yaw = rng.U(0.0, kPi);
			w.features.push_back(f);
		}
		if (E.city && E.lanesEach == 1 && rng.P(0.2))
		{
			Feature f; f.type = Feature::SpeedBump; f.rx = rng.U(0.25, 1.7); f.ry = E.halfW; f.depth = rng.U(0.05, 0.10);
			double h; at(E.length / 2, 0.0, f.x, f.y, h); f.yaw = h;
			w.features.push_back(f);
		}
	}
}

void World::AddCambodiaExtras(Rng& rng)
{
	auto nearNode = [&](double x, double y, double r)
	{
		for (const Node& n : nodes) if ((n.x - x) * (n.x - x) + (n.y - y) * (n.y - y) < r * r) return true;
		return false;
	};
	// 1) Railway (metre gauge) crossing the whole map at an angle: level crossings wherever it meets a road
	{
		const double th = rng.U(0.35, 1.2) + (rng.P(0.5) ? kPi / 2 : 0.0);
		const double ox = rng.U(-150.0, 150.0), oy = rng.U(-150.0, 150.0), lx = std::cos(th), ly = std::sin(th);
		for (const Edge& E : edges)
			for (size_t i = 0; i + 1 < E.px.size(); ++i)
			{
				const double c0 = (E.px[i] - ox) * ly - (E.py[i] - oy) * lx, c1 = (E.px[i + 1] - ox) * ly - (E.py[i + 1] - oy) * lx;
				if ((c0 > 0) == (c1 > 0)) continue;
				const double t = c0 / (c0 - c1);
				Feature f; f.type = Feature::Rail; f.yaw = th;
				f.x = E.px[i] + (E.px[i + 1] - E.px[i]) * t; f.y = E.py[i] + (E.py[i + 1] - E.py[i]) * t;
				if (nearNode(f.x, f.y, 15.0)) continue;
				const double roadH = std::atan2(E.py[i + 1] - E.py[i], E.px[i + 1] - E.px[i]);
				const double cross = std::fabs(std::sin(roadH - th));                // 1 = square crossing
				f.rx = (E.halfW + E.sideW + 1.5) / std::max(cross, 0.2);
				features.push_back(f);
			}
	}
	for (int ei = 0; ei < (int)edges.size(); ++ei)
	{
		const Edge& E = edges[ei];
		auto at = [&](double sp, double dd, double& x, double& y, double& hh) { double cx, cy; E.PointAt(sp, cx, cy, hh); x = cx - std::sin(hh) * dd; y = cy + std::cos(hh) * dd; };
		if (E.kind == Edge::Laterite)
		{
			// 2) Wooden plank bridges over canals (not in villages)
			for (int b = rng.I(1, 2); b > 0; --b)
			{
				const double sp = rng.U(60.0, E.length - 60.0);
				if (E.InVillage(sp)) continue;
				Feature f; f.type = Feature::Planks; double hh; at(sp, 0.0, f.x, f.y, hh); f.yaw = hh;
				f.rx = rng.U(3.0, 10.0); f.ry = rng.U(1.6, 2.2); f.depth = rng.P(0.3) ? -rng.U(0.06, 0.12) : 0.0;
				features.push_back(f);
			}
			// 3) Villages: speed bumps and stilt houses along the concrete section
			for (const Edge::Span& v : E.villages)
			{
				for (int k = rng.I(1, 3); k > 0; --k)
				{
					Feature f; f.type = Feature::SpeedBump; double hh; at(rng.U(v.s0 + 20, v.s1 - 20), 0.0, f.x, f.y, hh);
					f.yaw = hh; f.rx = rng.U(0.25, 0.6); f.ry = 2.2; f.depth = rng.U(0.06, 0.12);
					features.push_back(f);
				}
				for (double sp = v.s0; sp < v.s1; sp += rng.U(12.0, 25.0))
					for (int side = -1; side <= 1; side += 2)
					{
						if (!rng.P(0.6)) continue;
						Obstacle o; o.kind = Obstacle::Building; double x, y, hh; at(sp, side * rng.U(7.0, 12.0), x, y, hh);
						const double hgt = rng.U(4.0, 6.5);
						o.c = { x, y, Terrain(x, y) + hgt / 2 }; o.h = { rng.U(2.5, 4.0), rng.U(2.0, 3.0), hgt / 2 }; o.yaw = hh; o.color = rng.I(0, 7);
						if (ClearOfRoads(x, y, 1.0, -1)) obstacles.push_back(o);
					}
			}
		}
		if (E.kind == Edge::National)
		{
			// 4) Red laterite carried onto the asphalt where dirt roads join (very slippery when wet)
			for (int end = 0; end < 2; ++end)
			{
				const Node& N = nodes[end == 0 ? E.a : E.b];
				bool dirtJoin = false;
				for (int e2 : N.edges) if (edges[e2].kind == Edge::Laterite) dirtJoin = true;
				if (!dirtJoin) continue;
				for (int k = rng.I(1, 3); k > 0; --k)
				{
					const double sp = end == 0 ? rng.U(4.0, 25.0) : E.length - rng.U(4.0, 25.0);
					Feature f; f.type = Feature::LateriteSpill; double hh; at(sp, rng.U(-2.5, 2.5), f.x, f.y, hh);
					f.rx = rng.U(1.5, 5.0); f.ry = rng.U(1.0, 2.5); f.yaw = hh + rng.U(-0.5, 0.5);
					features.push_back(f);
				}
			}
		}
	}
}

bool World::ClearOfRoads(double x, double y, double clearance, int ownEdge) const
{
	auto it = segGrid.find(Key((int)std::floor(x / cell), (int)std::floor(y / cell)));
	if (it == segGrid.end()) return true;
	for (const SegRef& r : it->second)
	{
		const Edge& E = edges[r.e];
		double ax = E.px[r.i], ay = E.py[r.i], bx = E.px[r.i + 1], by = E.py[r.i + 1];
		double dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy;
		double t = L2 > 0 ? Clamp(((x - ax) * dx + (y - ay) * dy) / L2, 0.0, 1.0) : 0.0;
		double dist = std::hypot(x - ax - dx * t, y - ay - dy * t);
		double need = E.halfW + (r.e == ownEdge ? 0.0 : E.sideW) + clearance;
		if (r.e == ownEdge) need = E.halfW + clearance;
		if (dist < need) return false;
	}
	return true;
}

void World::BuildSegGrid()
{
	segGrid.clear();
	for (int e = 0; e < (int)edges.size(); ++e)
	{
		const Edge& E = edges[e];
		double m = E.halfW + E.sideW + (cambodia ? 4.0 : 1.5); // Cambodia: include the embankment slope
		for (int i = 0; i + 1 < (int)E.px.size(); ++i)
		{
			int x0 = (int)std::floor((std::min(E.px[i], E.px[i + 1]) - m) / cell), x1 = (int)std::floor((std::max(E.px[i], E.px[i + 1]) + m) / cell);
			int y0 = (int)std::floor((std::min(E.py[i], E.py[i + 1]) - m) / cell), y1 = (int)std::floor((std::max(E.py[i], E.py[i + 1]) + m) / cell);
			for (int ix = x0; ix <= x1; ++ix) for (int iy = y0; iy <= y1; ++iy) segGrid[Key(ix, iy)].push_back({ e, i });
		}
	}
}

void World::BuildGrids()
{
	BuildSegGrid();
	obsGrid.clear(); featGrid.clear();
	for (int o = 0; o < (int)obstacles.size(); ++o)
	{
		const Obstacle& O = obstacles[o];
		double r = O.cyl ? O.h.x : std::sqrt(O.h.x * O.h.x + O.h.y * O.h.y);
		int x0 = (int)std::floor((O.c.x - r - 1) / cell), x1 = (int)std::floor((O.c.x + r + 1) / cell);
		int y0 = (int)std::floor((O.c.y - r - 1) / cell), y1 = (int)std::floor((O.c.y + r + 1) / cell);
		for (int ix = x0; ix <= x1; ++ix) for (int iy = y0; iy <= y1; ++iy) obsGrid[Key(ix, iy)].push_back(o);
	}
	for (int f = 0; f < (int)features.size(); ++f)
	{
		const Feature& F = features[f];
		double r = std::max(F.rx, F.ry) + 0.5;
		int x0 = (int)std::floor((F.x - r) / cell), x1 = (int)std::floor((F.x + r) / cell);
		int y0 = (int)std::floor((F.y - r) / cell), y1 = (int)std::floor((F.y + r) / cell);
		for (int ix = x0; ix <= x1; ++ix) for (int iy = y0; iy <= y1; ++iy) featGrid[Key(ix, iy)].push_back(f);
	}
}

void World::AddFeature(const Feature& f)
{
	features.push_back(f);
	const Feature& F = features.back();
	int fi = (int)features.size() - 1;
	double r = std::max(F.rx, F.ry) + 0.5;
	int x0 = (int)std::floor((F.x - r) / cell), x1 = (int)std::floor((F.x + r) / cell);
	int y0 = (int)std::floor((F.y - r) / cell), y1 = (int)std::floor((F.y + r) / cell);
	for (int ix = x0; ix <= x1; ++ix) for (int iy = y0; iy <= y1; ++iy) featGrid[Key(ix, iy)].push_back(fi);
}

void World::ClearTempFeatures()
{
	std::vector<Feature> keep;
	for (const Feature& f : features) if (!f.temp) keep.push_back(f);
	features = keep;
	featGrid.clear();
	for (int f = 0; f < (int)features.size(); ++f)
	{
		const Feature& F = features[f];
		double r = std::max(F.rx, F.ry) + 0.5;
		int x0 = (int)std::floor((F.x - r) / cell), x1 = (int)std::floor((F.x + r) / cell);
		int y0 = (int)std::floor((F.y - r) / cell), y1 = (int)std::floor((F.y + r) / cell);
		for (int ix = x0; ix <= x1; ++ix) for (int iy = y0; iy <= y1; ++iy) featGrid[Key(ix, iy)].push_back(f);
	}
}

// ------------------------------------------------------------------ queries

bool World::NearestRoad(double x, double y, int& edge, double& s, double& d, double& cx, double& cy) const
{
	auto it = segGrid.find(Key((int)std::floor(x / cell), (int)std::floor(y / cell)));
	if (it == segGrid.end()) return false;
	double best = 1e18;
	for (const SegRef& r : it->second)
	{
		const Edge& E = edges[r.e];
		double ax = E.px[r.i], ay = E.py[r.i], bx = E.px[r.i + 1], by = E.py[r.i + 1];
		double dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy;
		double t = L2 > 0 ? Clamp(((x - ax) * dx + (y - ay) * dy) / L2, 0.0, 1.0) : 0.0;
		double qx = ax + dx * t, qy = ay + dy * t;
		double dist = std::hypot(x - qx, y - qy);
		double rel = dist / E.halfW; // prefer the road whose asphalt covers the point
		if (rel < best)
		{
			best = rel; edge = r.e;
			s = E.ps[r.i] + (E.ps[r.i + 1] - E.ps[r.i]) * t;
			double cross = dx * (y - qy) - dy * (x - qx);
			d = cross >= 0 ? dist : -dist;
			cx = qx; cy = qy;
		}
	}
	return best < 1e17;
}

double World::Rough(const Edge& e, double s, double d) const
{
	double f = s / kProfDs;
	size_t i = (size_t)Clamp(f, 0.0, (double)e.prof1.size() - 2);
	double t = Clamp(f - (double)i, 0.0, 1.0);
	double p1 = e.prof1[i] + (e.prof1[i + 1] - e.prof1[i]) * t;
	double p2 = e.prof2[i] + (e.prof2[i + 1] - e.prof2[i]) * t;
	double w = 0.5 + 0.5 * std::sin(2 * kPi * d / 2.7);
	return p1 * (1 - w) + p2 * w;
}

double World::FeatureHeight(double x, double y, Surface& surf, bool& hasSurf, double& water) const
{
	auto it = featGrid.find(Key((int)std::floor(x / cell), (int)std::floor(y / cell)));
	if (it == featGrid.end()) return 0;
	double h = 0;
	for (int fi : it->second)
	{
		const Feature& F = features[fi];
		double c = std::cos(F.yaw), sn = std::sin(F.yaw);
		double lx = (x - F.x) * c + (y - F.y) * sn, ly = -(x - F.x) * sn + (y - F.y) * c;
		switch (F.type)
		{
		case Feature::Pothole:
		{
			double r = std::sqrt((lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry));
			if (r < 1)
			{
				h += F.depth * Clamp((1 - r) / 0.12, 0.0, 1.0); // sharp broken edge
				if (cambodia && wet) { water = std::max(water, -F.depth); surf = Surface::Water; hasSurf = true; } // rain-filled: depth hidden
			}
			break;
		}
		case Feature::Manhole:
		{
			double r = std::sqrt(lx * lx + ly * ly) / F.rx;
			if (r < 1) { h += F.depth; surf = Surface::Manhole; hasSurf = true; }
			break;
		}
		case Feature::Rock:
		{
			double r2 = (lx * lx + ly * ly) / (F.rx * F.rx);
			if (r2 < 1) h += F.depth * std::sqrt(1 - r2);
			break;
		}
		case Feature::MudPatch:
		{
			double r = (lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry);
			if (r < 1) { h += F.depth; surf = Surface::Mud; hasSurf = true; }
			break;
		}
		case Feature::Flood:
		{
			// standing water over the road, shallower at the edges
			double r = std::sqrt((lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry));
			if (r < 1)
			{
				double d = F.depth * Clamp((1 - r) / 0.25, 0.0, 1.0);
				water = std::max(water, d);
				if (d > 0.02) { surf = Surface::Water; hasSurf = true; }
			}
			break;
		}
		case Feature::Rail:
		{
			// Metre-gauge track (Cambodian railway) set in concrete panels; each rail has a 5 cm
			// flangeway groove on its inner side that can catch a tyre crossing at a shallow angle
			if (std::fabs(lx) > F.rx || std::fabs(ly) > 1.3) break;
			surf = Surface::Concrete; hasSurf = true;
			for (int k = -1; k <= 1; k += 2)
			{
				const double rail = k * 0.53, inner = rail - k * 0.03;
				if (std::fabs(ly - rail) < 0.032) { h += 0.008; surf = Surface::Steel; }
				else if ((ly - inner) * k < 0 && (ly - inner) * k > -0.05) h -= 0.04;
			}
			break;
		}
		case Feature::Planks:
		{
			// Wooden village bridge: planks across the deck with gaps, a step at each end,
			// sometimes a missing plank, and nothing at the sides but the canal below
			if (std::fabs(lx) > F.rx) break;
			if (std::fabs(ly) < F.ry)
			{
				h += 0.04; surf = Surface::Wood; hasSurf = true;
				if (std::fmod(lx + 1000.0, 0.25) < 0.015) h -= 0.02;
				if (F.depth < 0 && std::fabs(lx) < 0.12 && std::fabs(ly) < F.ry * 0.6) h += F.depth;
			}
			else if (std::fabs(ly) < F.ry + 4.0)
			{
				// canal banks slope down beside the deck (no vertical cliff)
				const double u = Clamp((std::fabs(ly) - F.ry) / 1.2, 0.0, 1.0);
				h -= 1.6 * u; surf = Surface::Water; hasSurf = true; water = std::max(water, 0.6 * u);
			}
			break;
		}
		case Feature::Washboard:
		{
			double r = (lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry);
			if (r < 1) h += F.depth * std::sin(2 * kPi * lx / 0.75) * Clamp((1 - r) / 0.3, 0.0, 1.0);
			break;
		}
		case Feature::LateriteSpill:
		{
			double r = (lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry);
			if (r < 1) { surf = Surface::Laterite; hasSurf = true; }
			break;
		}
		case Feature::SpeedBump:
			if (std::fabs(lx) < F.rx && std::fabs(ly) < F.ry) { double c2 = std::cos(kPi / 2 * lx / F.rx); h += F.depth * c2 * c2; }
			break;
		default:
		{
			double r = (lx / F.rx) * (lx / F.rx) + (ly / F.ry) * (ly / F.ry);
			if (r < 1)
			{
				hasSurf = true;
				surf = F.type == Feature::Gravel ? Surface::Gravel : F.type == Feature::Oil ? Surface::Oil
				     : F.type == Feature::Sand ? Surface::Sand : F.type == Feature::Ice ? Surface::Ice
				     : F.type == Feature::Leaves ? Surface::Leaves : Surface::Marking;
			}
		}
		}
	}
	return h;
}

static double SurfMu(Surface s, bool wet, double muDry)
{
	switch (s)
	{
	case Surface::Asphalt:  return wet ? muDry * 0.68 : muDry;
	case Surface::Marking:  return wet ? 0.42 : muDry * 0.85;
	case Surface::Manhole:  return wet ? 0.30 : 0.65;
	case Surface::Gravel:   return wet ? 0.42 : 0.50;
	case Surface::Oil:      return wet ? 0.12 : 0.20;
	case Surface::Sand:     return wet ? 0.35 : 0.40;
	case Surface::Concrete: return wet ? 0.60 : 0.90;
	case Surface::Curb:     return wet ? 0.55 : 0.80;
	case Surface::Grass:    return wet ? 0.30 : 0.45;
	case Surface::Dirt:     return wet ? 0.40 : 0.62;  // packed dirt / hardpack
	case Surface::Mud:      return wet ? 0.22 : 0.30;
	case Surface::Ice:      return 0.10;               // black ice
	case Surface::Leaves:   return wet ? 0.28 : 0.45;  // fallen leaves
	case Surface::Laterite: return wet ? 0.32 : 0.55;  // red laterite: loose dust when dry, slick clay when wet
	case Surface::Water:    return wet ? 0.45 : 0.50;  // water over the road (hydroplaning is in the tyre model)
	case Surface::Steel:    return wet ? 0.15 : 0.40;  // rails, steel plates
	case Surface::Wood:     return wet ? 0.30 : 0.55;  // bridge planks (algae when wet)
	default: return 0.8;
	}
}

static double SlideMu(Surface s, bool wet)
{
	switch (s)
	{
	case Surface::Grass: case Surface::Gravel: case Surface::Sand: return 0.6;   // parts dig in
	case Surface::Oil: return 0.2;
	case Surface::Dirt: return 0.55;
	case Surface::Mud: return 0.40;
	case Surface::Ice: return 0.08;
	case Surface::Leaves: return 0.35;
	case Surface::Laterite: return wet ? 0.40 : 0.50;
	case Surface::Water: return 0.35;
	case Surface::Steel: return wet ? 0.15 : 0.25;
	case Surface::Wood: return wet ? 0.30 : 0.40;
	case Surface::Concrete: case Surface::Curb: return wet ? 0.42 : 0.5;
	default: return wet ? 0.36 : 0.45;                                        // SAE sliding tests ~0.45
	}
}

Ground World::GroundAt(double x, double y) const
{
	Ground g;
	if (flat) { g.onRoad = true; g.mu = muDry; return g; }
	// terrain normal from the analytic gradient (hills only, road crown ignored)
	{
		double r = std::sqrt(x * x + y * y);
		double w = Clamp((r - cityHalf - 80.0) / 250.0, 0.0, 1.0); w = w * w * (3 - 2 * w);
		double gx = 0, gy = 0;
		for (int i = 0; i < 4; ++i)
		{
			double c = std::cos(hillKx[i] * x + hillKy[i] * y + hillPh[i]) * hillA[i] * w;
			gx += c * hillKx[i]; gy += c * hillKy[i];
		}
		g.n = V3(-gx, -gy, 1).Norm();
	}
	int e; double s, d, cx, cy;
	if (!NearestRoad(x, y, e, s, d, cx, cy))
	{
		bool inCity = std::fabs(x) < cityHalf + 40 && std::fabs(y) < cityHalf + 40;
		g.z = inCity ? Terrain(x, y) + 0.03 : Terrain(x, y) - 0.15;
		g.surf = inCity ? Surface::Concrete : Surface::Grass;
		if (cambodia && !inCity) { g.z = Terrain(x, y) - 0.05; g.surf = wet ? Surface::Mud : Surface::Dirt; if (wet) g.water = 0.12; } // rice paddies
	}
	else
	{
		const Edge& E = edges[e];
		double ad = std::fabs(d);
		// height from the terrain at this very point, so crossing roads agree (no steps at junctions)
		double zc = Terrain(x, y);
		double edgeZ = zc - 0.02 * E.halfW;
		if (cambodia && !E.city)
		{
			const double zr = zc + E.EmbankAt(s);
			const bool village = E.kind == Edge::Laterite && E.InVillage(s);
			const double hw = village ? 2.0 : E.halfW;              // village concrete is single-track, ~4 m
			const double paddyZ = zc - 0.05;
			if (ad <= hw)
			{
				g.onRoad = true;
				if (E.kind == Edge::National)
				{
					g.z = zr - 0.02 * ad + Rough(E, s, d);
					g.surf = Surface::Asphalt;
					if (std::fabs(d) < 0.06 && std::fmod(s, 9.0) < 3.0) g.surf = Surface::Marking; // faded centre line only
					if (ad > hw - E.edgeBreak)
					{
						// crumbling edge: chunks of asphalt missing, 2-6 cm deep
						const double k = Hash01((int64_t)std::floor(s / 0.8) * 31 + (d > 0 ? 7 : 3));
						if (k < 0.45) { g.z -= 0.02 + 0.04 * k / 0.45; g.surf = Surface::Laterite; }
					}
				}
				else if (village)
				{
					// cast concrete slabs 4.5 m long; slabs settle unevenly, leaving steps at the joints
					const int64_t slab = (int64_t)std::floor(s / 4.5);
					g.z = zr - 0.01 * ad + (Hash01(slab * 13 + e) - 0.5) * 0.03 + 0.3 * Rough(E, s, d);
					if (std::fmod(s, 4.5) < 0.02) g.z -= 0.012;
					g.surf = Surface::Concrete;
				}
				else
				{
					// laterite: crowned for drainage, washboard in patches, two wheel ruts
					const double patch = Clamp(1.5 * std::sin(s * 0.035 + E.a * 1.7), 0.0, 1.0);
					double z = zr - 0.04 * ad + Rough(E, s, d) + E.washA * patch * std::sin(2 * kPi * s / E.washL);
					if (E.rutDepth > 0)
						for (double rc : { -1.6, -0.2, 0.2, 1.6 })
						{
							const double u = (d - rc) / 0.18;
							z -= E.rutDepth * std::exp(-u * u);
						}
					g.z = z; g.surf = Surface::Laterite;
				}
			}
			else if (ad <= hw + E.sideW)
			{
				// shoulder: laterite on national roads (motorbikes ride here), dirt beside village slabs
				const double top = zr - (E.kind == Edge::National ? 0.02 * hw : 0.04 * hw);
				g.z = top - (village ? 0.12 : 0.05) - 0.03 * (ad - hw);
				g.surf = Surface::Laterite;
				g.onRoad = E.kind == Edge::National;
			}
			else
			{
				// embankment slope (about 1:1.7) down to the rice paddies
				const double top = zr - 0.04 * hw - 0.1 - 0.03 * E.sideW;
				g.z = std::max(paddyZ, top - (ad - hw - E.sideW) * 0.6);
				const bool paddy = g.z <= paddyZ + 1e-6;
				g.surf = paddy ? (wet ? Surface::Mud : Surface::Dirt) : Surface::Grass;
				if (paddy && wet) g.water = 0.12;
			}
		}
		else if (E.trail && ad <= E.halfW)
		{
			g.onRoad = true;   // dirt track: rough, no crown, no markings
			g.z = zc + Rough(E, s, d);
			g.surf = Surface::Dirt;
		}
		else if (ad <= E.halfW)
		{
			g.onRoad = true;
			g.z = zc - 0.02 * ad + Rough(E, s, d);
			g.surf = Surface::Asphalt;
			// Painted markings
			auto line = [&](double off, double w, bool dashed)
			{
				if (std::fabs(d - off) < w / 2 && (!dashed || std::fmod(s, 9.0) < 3.0)) g.surf = Surface::Marking;
			};
			line(0.0, 0.12, !E.city || E.lanesEach == 1);
			if (E.lanesEach == 2) { line(E.laneW, 0.12, true); line(-E.laneW, 0.12, true); }
			double edgeLine = E.city ? E.lanesEach * E.laneW : E.halfW - 0.25;
			line(edgeLine, 0.15, false); line(-edgeLine, 0.15, false);
			if (E.city && ((s > 4 && s < 8) || (s > E.length - 8 && s < E.length - 4)) && ad < E.halfW - 0.3
			    && std::fmod(d + 50.0, 1.0) < 0.5)
				g.surf = Surface::Marking; // zebra crossing
		}
		else if (ad <= E.halfW + E.sideW)
		{
			if (E.curbH > 0)
			{
				double t = (ad - E.halfW) / 0.03;
				g.z = edgeZ + (zc + 0.03 - edgeZ) * std::min(1.0, t);
				g.surf = t < 1 ? Surface::Curb : Surface::Concrete;
			}
			else
			{
				g.z = edgeZ - 0.05 - 0.04 * (ad - E.halfW); // 5 cm edge drop
				g.surf = Surface::Gravel;
			}
		}
		else
		{
			if (E.city) { g.z = zc + 0.03; g.surf = Surface::Concrete; }
			else
			{
				double shoulderZ = E.trail ? zc + 0.02 * E.halfW : edgeZ - 0.05 - 0.04 * E.sideW;
				g.z = E.trail ? zc : std::min(Terrain(x, y), shoulderZ) - 0.15 * Clamp((ad - E.halfW - E.sideW) / 1.5, 0.0, 1.0); // beside a dirt track: level ground
				g.surf = Surface::Grass;
			}
		}
	}
	// Country junctions have a widened asphalt apron (radius 12 m) so turning lines stay on asphalt.
	// It follows the terrain and only fills in where there is no road.
	if (!g.onRoad)
		for (const Node& Nd : nodes)
			if (!Nd.city && Nd.edges.size() >= 3 && (x - Nd.x) * (x - Nd.x) + (y - Nd.y) * (y - Nd.y) < 144.0)
			{
				g.onRoad = true; g.z = Terrain(x, y) - 0.07; g.surf = Surface::Asphalt;
				if (cambodia)
				{
					const int ni = (int)(&Nd - nodes.data());
					bool paved = false;
					for (int e2 : Nd.edges) if (edges[e2].kind == Edge::National) paved = true;
					g.z = Terrain(x, y) + nodeEmb[(size_t)ni] - 0.07; g.surf = paved ? Surface::Asphalt : Surface::Laterite;
				}
				break;
			}
	Surface fs = g.surf; bool hasSurf = false;
	g.z += FeatureHeight(x, y, fs, hasSurf, g.water);
	if (hasSurf && g.onRoad) g.surf = fs;
	g.mu = SurfMu(g.surf, wet, muDry);
	g.slideMu = SlideMu(g.surf, wet);
	return g;
}

bool World::PointObstacle(const Obstacle& o, const V3& p, double r, V3& n, double& pen) const
{
	double c = std::cos(o.yaw), s = std::sin(o.yaw);
	V3 d = p - o.c;
	V3 l(d.x * c + d.y * s, -d.x * s + d.y * c, d.z);
	if (o.cyl)
	{
		double rho = std::sqrt(l.x * l.x + l.y * l.y);
		if (rho > o.h.x + r || std::fabs(l.z) > o.h.z + r) return false;
		double pr = o.h.x + r - rho, pz = o.h.z + r - std::fabs(l.z);
		if (pr < pz)
		{
			V3 nl = rho > 1e-6 ? V3(l.x / rho, l.y / rho, 0) : V3(1, 0, 0);
			n = V3(nl.x * c - nl.y * s, nl.x * s + nl.y * c, 0); pen = pr;
		}
		else { n = V3(0, 0, Sign(l.z)); pen = pz; }
		return true;
	}
	if (std::fabs(l.x) > o.h.x + r || std::fabs(l.y) > o.h.y + r || std::fabs(l.z) > o.h.z + r) return false;
	double px = o.h.x + r - std::fabs(l.x), py = o.h.y + r - std::fabs(l.y), pz = o.h.z + r - std::fabs(l.z);
	V3 nl;
	if (px <= py && px <= pz) { nl = V3(Sign(l.x), 0, 0); pen = px; }
	else if (py <= pz) { nl = V3(0, Sign(l.y), 0); pen = py; }
	else { nl = V3(0, 0, Sign(l.z)); pen = pz; }
	n = V3(nl.x * c - nl.y * s, nl.x * s + nl.y * c, nl.z);
	return true;
}

Obstacle World::CarBox(const Car& c) const
{
	Obstacle o; o.kind = Obstacle::Car;
	o.h = c.Half();
	o.c = { c.x, c.y, c.z + o.h.z }; o.yaw = c.hdg;
	o.vel = { std::cos(c.hdg) * c.v, std::sin(c.hdg) * c.v, 0 };
	o.color = c.color;
	return o;
}

bool World::ObstacleContact(const V3& p, double r, V3& normal, double& pen, V3& obstVel, int& kind) const
{
	if (flat) return false;
	bool hit = false; pen = 0;
	auto test = [&](const Obstacle& o)
	{
		V3 n; double pe;
		if (PointObstacle(o, p, r, n, pe) && pe > pen) { hit = true; pen = pe; normal = n; obstVel = o.vel; kind = o.kind; }
	};
	auto it = obsGrid.find(Key((int)std::floor(p.x / cell), (int)std::floor(p.y / cell)));
	if (it != obsGrid.end()) for (int oi : it->second) test(obstacles[oi]);
	for (const Car& c : cars)
		if (std::fabs(c.x - p.x) < 6 && std::fabs(c.y - p.y) < 6) test(CarBox(c));
	for (const Mover& m : movers)
	{
		if (!m.active || std::fabs(m.c.x - p.x) > 3 || std::fabs(m.c.y - p.y) > 3) continue;
		Obstacle o; o.kind = Obstacle::Car; o.c = m.c; o.h = m.h; o.yaw = m.yaw; o.vel = m.vel;
		test(o);
	}
	return hit;
}

// ------------------------------------------------------------------ traffic

void World::LanePos(int edge, int dir, double s, double laneOff, double& x, double& y, double& hdg) const
{
	const Edge& E = edges[edge];
	double sp = dir > 0 ? s : E.length - s;
	double cx, cy, h; E.PointAt(sp, cx, cy, h);
	double d = dir > 0 ? laneOff : -laneOff;
	x = cx - std::sin(h) * d; y = cy + std::cos(h) * d;
	hdg = dir > 0 ? h : WrapPi(h + kPi);
}

// Lateral position for a vehicle on an edge (relative to its own direction, right = negative)
static double LaneFor(const Car& c, const Edge& E, double u)
{
	if (c.kind == Car::Moto)
	{
		// motorbikes keep to the right edge (or the shoulder on national roads); wrong-way riders
		// come against the traffic along that same edge, i.e. on their own left
		if (c.wrongWay)   // against the traffic: tight along the kerb, on the shoulder of a national road, far edge of a dirt road
			return E.kind == Edge::National ? E.halfW + 0.7 : E.trail ? E.halfW - 0.5 : E.lanesEach * E.laneW - 0.25;
		const double edge = E.trail ? E.halfW * 0.45 : E.lanesEach * E.laneW - 0.7 - 0.5 * u;
		return -edge;
	}
	if (c.kind == Car::TukTuk) return -(E.trail ? 0.3 : E.lanesEach * E.laneW - 1.1);
	if (E.trail) return -0.3;
	return -(E.lanesEach == 2 && u < 0.5 ? 1.5 : 0.5) * E.laneW;
}

static double SpeedFor(const Car& c, const Edge& E, double u)
{
	switch (c.kind)
	{
	case Car::Moto: return std::min(E.speedLimit * (0.6 + 0.4 * u), E.trail ? 11.0 : 18.0);
	case Car::TukTuk: return std::min(E.speedLimit * 0.6, 9.0) * (0.8 + 0.2 * u);
	case Car::Truck: return E.speedLimit * (0.65 + 0.2 * u);
	default: return E.speedLimit * (0.75 + 0.3 * u); // Cambodian cars and SUVs often exceed the limit
	}
}

void World::SpawnTraffic(Rng& rng, int count)
{
	if (cambodia)
	{
		// Mostly motorbikes, then cars/SUVs, tuk-tuks and trucks; motorbikes and tuk-tuks also use laterite roads
		cars.clear();
		for (int i = 0; i < count; ++i)
		{
			Car c;
			const double r = rng.U();
			c.kind = r < 0.55 ? Car::Moto : r < 0.68 ? Car::Sedan : r < 0.78 ? Car::Suv : r < 0.9 ? Car::TukTuk : Car::Truck;
			const bool small = c.kind == Car::Moto || c.kind == Car::TukTuk;
			do { c.edge = rng.I(0, (int)edges.size() - 1); } while (edges[c.edge].trail && !small);
			if (c.kind == Car::Truck && edges[c.edge].city && rng.P(0.7)) c.kind = Car::Suv;
			c.dir = rng.P(0.5) ? 1 : -1;
			c.wrongWay = c.kind == Car::Moto && rng.P(0.08);
			const Edge& E = edges[c.edge];
			c.s = rng.U(0.0, E.length);
			c.vTarget = SpeedFor(c, E, rng.U()) * (c.wrongWay ? 0.7 : 1.0);
			c.v = c.vTarget;
			c.laneOff = LaneFor(c, E, rng.U());
			c.color = rng.I(0, 7);
			cars.push_back(c);
		}
		StepTraffic(0.0, 0.0);
		return;
	}
	cars.clear();
	for (int i = 0; i < count; ++i)
	{
		Car c;
		do { c.edge = rng.I(0, (int)edges.size() - 1); } while (edges[c.edge].trail);
		c.dir = rng.P(0.5) ? 1 : -1;
		const Edge& E = edges[c.edge];
		c.s = rng.U(0.0, E.length);
		c.vTarget = E.speedLimit * rng.U(0.75, 1.0);
		c.v = c.vTarget;
		c.laneOff = -(E.lanesEach == 2 && rng.P(0.5) ? 1.5 : 0.5) * E.laneW;
		c.color = rng.I(0, 7);
		cars.push_back(c);
	}
	StepTraffic(0.0, 0.0);
}

void World::StepTraffic(double dt, double t)
{
	for (Mover& m : movers)
	{
		if (!m.active && std::hypot(bikeX - m.triggerX, bikeY - m.triggerY) < m.triggerDist) { m.active = true; m.tActive = t; }
		if (m.active && t - m.tActive < m.walkTime) { m.c += m.vel * dt; m.c.z = GroundAt(m.c.x, m.c.y).z + m.h.z; }
	}
	for (size_t i = 0; i < cars.size(); ++i)
	{
		Car& c = cars[i];
		const Edge& E = edges[c.edge];
		double gap = 1e9, dv = 0;
		if (!c.ignoreOthers)
			for (size_t j = 0; j < cars.size(); ++j)
				if (j != i && cars[j].edge == c.edge && cars[j].dir == c.dir && cars[j].s > c.s && std::fabs(cars[j].laneOff - c.laneOff) < 1.0)
				{
					double g = cars[j].s - c.s - 4.6;
					if (g < gap) { gap = g; dv = c.v - cars[j].v; }
				}
		if (!c.ignoreOthers)
		{
			// The motorcycle, now or where it will be in 1.5 s, in front of this car
			const double ch = std::cos(c.hdg), sh = std::sin(c.hdg);
			for (double tau : { 0.0, 0.75, 1.5 })
			{
				double rx = bikeX + bikeVx * tau - (c.x + ch * c.v * tau), ry = bikeY + bikeVy * tau - (c.y + sh * c.v * tau);
				double dx = rx * ch + ry * sh, dy = -rx * sh + ry * ch;
				if (dx > 0 && dx < 40 && std::fabs(dy) < (cambodia ? c.Half().y + 0.55 : 2.0))
				{
					double cur = (bikeX - c.x) * ch + (bikeY - c.y) * sh;
					double g = std::max(0.5, (tau == 0.0 ? dx : std::min(dx, cur)) - 3.3);
					if (g < gap) { gap = g; dv = c.v - (bikeVx * ch + bikeVy * sh); }
					break;
				}
			}
		}
		double v0 = (c.stopUntil > t) ? 0.01 : c.vTarget;
		const double aMax = 1.5, b = 2.0;
		double sStar = 2.0 + c.v * 1.4 + c.v * dv / (2 * std::sqrt(aMax * b));
		double a = aMax * (1 - std::pow(c.v / std::max(v0, 0.01), 4) - (gap < 1e8 ? (sStar / std::max(gap, 0.5)) * (sStar / std::max(gap, 0.5)) : 0));
		a = Clamp(a, -8.0, aMax);
		c.braking = a < -1.0;
		c.v = std::max(0.0, c.v + a * dt);
		c.s += c.v * dt;
		if (c.s >= E.length)
		{
			int node = c.dir > 0 ? E.b : E.a;
			const Node& N = nodes[node];
			std::vector<int> opts;
			const bool small = c.kind == Car::Moto || c.kind == Car::TukTuk;
			for (int e2 : N.edges) if (e2 != c.edge && (!edges[e2].trail || small || !cambodia)) opts.push_back(e2);
			int ne = opts.empty() ? c.edge : opts[(size_t)(std::fmod(c.s * 7919.0 + i * 31.0, 1.0) * opts.size()) % opts.size()];
			if (c.nextEdge >= 0) { ne = c.nextEdge; c.nextEdge = -1; }
			c.s -= E.length;
			c.dir = (edges[ne].a == node) ? 1 : -1;
			if (ne == c.edge && opts.empty()) c.dir = -c.dir;
			c.edge = ne;
			c.vTarget = edges[ne].speedLimit * 0.9;
			c.laneOff = -0.5 * edges[ne].laneW;
			if (cambodia && !c.ignoreOthers)
			{
				const double u = std::fmod(i * 0.618034 + c.s * 0.1, 1.0);
				c.vTarget = SpeedFor(c, edges[ne], u) * (c.wrongWay ? 0.7 : 1.0);
				c.laneOff = LaneFor(c, edges[ne], u);
			}
		}
		LanePos(c.edge, c.dir, c.s, c.laneOff, c.x, c.y, c.hdg);
		c.z = Terrain(c.x, c.y);
		if (cambodia && !edges[c.edge].city) c.z += edges[c.edge].EmbankAt(c.dir > 0 ? c.s : edges[c.edge].length - c.s);
	}
}
} // namespace moto
