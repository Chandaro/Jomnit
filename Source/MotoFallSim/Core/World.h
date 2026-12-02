// The road world: a city grid plus a hilly rural loop, with a physically meaningful road
// surface (ISO 8608 roughness, crown, curbs, markings, manholes, potholes, speed bumps,
// patches of gravel/oil/sand), per-surface tyre grip (dry/wet), static obstacles
// (buildings, parked cars, poles, trees, guardrails) and moving traffic.
#pragma once

#include "SimMath.h"
#include <vector>
#include <unordered_map>
#include <cstdint>

namespace moto
{
enum class Surface : int { Asphalt, Marking, Manhole, Gravel, Oil, Sand, Concrete, Curb, Grass, Dirt, Mud, Ice, Leaves,
	Laterite, Water, Steel, Wood, Count }; // Laterite = red Cambodian dirt road; Water = flooded road
const char* SurfaceName(Surface s);

struct Ground
{
	double z = 0;          // surface height (m)
	V3 n{ 0, 0, 1 };       // surface normal (smooth part)
	double mu = 1.0;       // tyre-road peak friction
	Surface surf = Surface::Asphalt;
	bool onRoad = false;
	double slideMu = 0.45; // friction for a fallen bike sliding on this surface
	double water = 0;      // flood water depth over the surface (m)
};

struct Node { double x = 0, y = 0; std::vector<int> edges; bool city = true; bool stopSign = false; };

struct Edge
{
	int a = 0, b = 0;                 // node ids (polyline goes a -> b)
	std::vector<double> px, py, ps;   // centreline every ~2 m, and arc length
	double length = 0;
	double laneW = 3.5;
	int lanesEach = 1;                // driving lanes per direction
	double parkW = 0;                 // parking strip each side (city)
	double halfW = 3.5;               // asphalt half width
	double sideW = 0;                 // sidewalk (city) or shoulder (rural) width
	double curbH = 0;                 // 0 = no curb (rural)
	double speedLimit = 13.9;         // m/s
	bool city = true;
	int iso = 1;                      // ISO 8608 class: 0=A 1=B 2=C 3=D 4=E
	bool trail = false;               // unpaved off-road track (dirt)
	// Cambodia: road class and its build
	enum Kind : int { Street, National, Laterite, Village };
	int kind = Street;
	double embank = 0;                // road raised above the rice paddies (m), ramps to the junction level
	double washA = 0, washL = 0.8;    // washboard corrugation amplitude (m) and wavelength (m), laterite roads
	double rutDepth = 0;              // two wheel ruts worn by cars/trucks (laterite)
	double edgeBreak = 0;             // width of the crumbling asphalt edge (national roads)
	struct Span { double s0, s1; };
	std::vector<Span> villages;       // concrete-slab sections through villages (on laterite roads)
	double embA = 0, embB = 0;        // embankment height at each end (junction level)
	double EmbankAt(double s) const;
	bool InVillage(double s) const { for (const Span& v : villages) if (s >= v.s0 && s <= v.s1) return true; return false; }
	std::vector<float> prof1, prof2;  // roughness along s, every kProfDs
	void PointAt(double s, double& x, double& y, double& hdg) const;
};

/** Oriented box (buildings, cars, guardrail pieces) or vertical cylinder (poles, trees). */
struct Obstacle
{
	enum Kind : int { Building, ParkedCar, Pole, Tree, Guardrail, Car, ParkedMoto, Cart, Palm };
	Kind kind = Building;
	V3 c;                // centre (m)
	double yaw = 0;
	V3 h{ 1, 1, 1 };     // half extents (box)
	bool cyl = false;    // cylinder: radius = h.x, half height = h.z
	V3 vel;              // world velocity (moving traffic)
	int color = 0;
};

/** A local surface feature. Shapes are ellipses in the road plane. */
struct Feature
{
	enum Type : int { Pothole, Manhole, SpeedBump, Gravel, Oil, Sand, WetPaint, Rock, MudPatch, Ice, Leaves,
		Flood, Rail, Planks, Washboard, LateriteSpill };
	// Flood: depth = water depth. Rail: yaw = rail direction, rx = half length. Planks: wooden bridge deck
	// (yaw = road direction), depth < 0 marks a missing plank at the centre. Washboard: depth = amplitude.
	Type type = Pothole;
	double x = 0, y = 0, rx = 0.5, ry = 0.5, yaw = 0;
	double depth = 0;    // m, negative = hole
	bool temp = false;   // added by a scenario, removed at episode end
};

/** Something that appears or moves across the road: a pedestrian, an animal, an opening car door. */
struct Mover
{
	enum Kind : int { Pedestrian, Animal, Door, Cow, Dog };
	Kind kind = Pedestrian;
	V3 c;              // centre (m)
	V3 h{ 0.25, 0.25, 0.85 };
	double yaw = 0;
	V3 vel;            // velocity once active
	double triggerX = 0, triggerY = 0, triggerDist = 30; // activates when the bike is this close to (triggerX, triggerY)
	bool active = false;
	double tActive = -1;
	double walkTime = 6; // seconds it keeps moving
};

struct Car
{
	int edge = 0; int dir = 1;   // dir +1 = a->b
	double s = 0, v = 0, vTarget = 13.9;
	double laneOff = -1.75;      // lateral offset from the centreline (right lane = negative)
	double x = 0, y = 0, z = 0, hdg = 0;
	bool ignoreOthers = false;   // a scripted car that pulls out regardless
	double stopUntil = -1;
	int color = 0;
	bool braking = false;
	int nextEdge = -1;           // forced choice at the next junction (scripted cars)
	enum Kind : int { Sedan, Moto, TukTuk, Truck, Suv };
	int kind = Sedan;
	bool wrongWay = false;       // rides against the traffic along the road edge
	V3 Half() const;             // half length, width, height
};

class World
{
public:
	static constexpr double kProfDs = 0.05;

	void Generate(uint64_t seed);

	// ---- Queries used by the bike physics ----
	Ground GroundAt(double x, double y) const;
	double Terrain(double x, double y) const;
	/** Point (sphere radius r) against obstacles and traffic. Returns the deepest contact. */
	bool ObstacleContact(const V3& p, double r, V3& normal, double& pen, V3& obstVel, int& kind) const;

	// ---- Episode conditions ----
	bool wet = false;
	bool flat = false;        // test mode: endless flat dry asphalt, no obstacles
	bool cambodia = false;    // Cambodian roads, traffic and terrain (set before Generate)
	std::vector<double> nodeEmb; // junction height above the terrain (embankment level)
	double muDry = 1.05;     // tyre/asphalt peak friction this episode (tyre + road quality)
	std::vector<Feature> features;
	void ClearTempFeatures();
	void AddFeature(const Feature& f);

	// ---- Traffic ----
	std::vector<Car> cars;
	std::vector<Mover> movers;
	double bikeX = 1e9, bikeY = 1e9, bikeVx = 0, bikeVy = 0; // so drivers can see the motorcycle
	void SpawnTraffic(Rng& rng, int count);
	void StepTraffic(double dt, double t);
	Obstacle CarBox(const Car& c) const;
	void LanePos(int edge, int dir, double s, double laneOff, double& x, double& y, double& hdg) const;

	// ---- Data for rendering and routing ----
	std::vector<Node> nodes;
	std::vector<Edge> edges;
	std::vector<Obstacle> obstacles;
	double cityHalf = 300;   // city extends +-cityHalf
	double extent = 1200;    // world half size
	int OtherNode(int e, int n) const { return edges[e].a == n ? edges[e].b : edges[e].a; }

private:
	void AddCity(Rng& rng);
	void AddRural(Rng& rng);
	int AddEdge(int a, int b, const std::vector<double>& xs, const std::vector<double>& ys, Rng& rng, bool city);
	void MakeProfile(Edge& e, Rng& rng);
	void BuildGrids();
	void BuildSegGrid();
	bool ClearOfRoads(double x, double y, double clearance, int ownEdge) const;
	void AddRoadside(Rng& rng);
	void AddTrails(Rng& rng);
	void AddCambodiaExtras(Rng& rng);
	bool NearestRoad(double x, double y, int& edge, double& s, double& d, double& cx, double& cy) const;
	double Rough(const Edge& e, double s, double d) const;
	double FeatureHeight(double x, double y, Surface& surf, bool& hasSurf, double& water) const;
	bool PointObstacle(const Obstacle& o, const V3& p, double r, V3& n, double& pen) const;

	struct SegRef { int e; int i; };
	double cell = 16.0;
	std::unordered_map<int64_t, std::vector<SegRef>> segGrid;
	std::unordered_map<int64_t, std::vector<int>> obsGrid;
	std::unordered_map<int64_t, std::vector<int>> featGrid;
	int64_t Key(int ix, int iy) const { return ((int64_t)ix << 32) ^ (uint32_t)iy; }
	double hillA[4]{}, hillKx[4]{}, hillKy[4]{}, hillPh[4]{};
};
} // namespace moto
