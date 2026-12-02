// Rider model and episode runner (scenario, hazards, crash detection, labels, IMU log).
#pragma once

#include "Moto.h"
#include <string>
#include <vector>

namespace moto
{
struct SteerGains { double eta = 0.65, zeta = 0.9, h = 0.65, ki = 1.5, vMin = 3.0; };
extern SteerGains gSteer;
class Moto;
double SteerLaw(const Moto& m, double phid, double& rollInt, double wn, double dt);

struct PathPt { double x, y, s, vLim, k; int edge; bool stop; };

struct RiderStyle
{
	double latAcc = 4.0;     // chosen cornering acceleration (m/s^2)
	double decel = 3.0;      // comfortable braking (m/s^2)
	double accel = 2.5;
	double maxLean = Rad(45);
	double speedFactor = 1.0;
	double reaction = 1.0;   // s, perception-reaction time for hazards
	double rollWn = 3.0;     // roll control bandwidth (rad/s)
	double laneBias = 0.0;   // m, preferred offset in the lane
	double panicBrake = 0.9; // lever force in an emergency
};

class Rider
{
public:
	RiderStyle st;
	std::vector<PathPt> path;
	int idx = 0;                 // nearest path point
	double stopWait = -1;        // waiting at a stop sign until this time
	double hazardSince = -1;     // time a hazard became visible
	bool emergency = false;
	double phiTarget = 0;
	double rollInt = 0;
	// scripted rider errors (set by the scenario)
	double grabFrontAt = -1, grabRearAt = -1, rearReleaseAt = -1, grabStart = -1;
	bool grabWhenUpright = false;
	double forceSteerAt = -1, forceSteer = 0, forceSteerDur = 1.4;
	double forceThrottleAt = -1, forceThrottleDur = 0; // too much throttle while leaned over // misjudged full-lock turn at walking pace
	bool feetFail = false;
	double driftTarget = 0;      // extra lateral offset (m)
	double evade = 0;
	double laneU = 0;            // Cambodia: how far right of the lane centre this rider keeps (0..1)            // swerve offset (m) when something comes head-on in my lane

	void Init(const World& w, Rng& rng, int edge, int dir, double s0, double laneOff);
	void Update(const World& w, Moto& m, double t, double dt);
	double SAt() const { return path.empty() ? 0 : path[idx].s; }
	/** Distance along the path to the next point with |curvature| > kMin, or -1. */
	int NextCurve(double kMin, double minAhead, double maxAhead) const;

private:
	void Extend(const World& w);
	void ComputeCurvature(size_t from);
	void SpeedProfile(int from);
	int curEdge = 0, curDir = 1, lastNode = -1;
	double laneOff = -1.75;
	Rng* rng = nullptr;
	Rng ownRng{ 7 };
};

struct EpisodeResult
{
	std::string scenario;
	std::string crashType = "none";
	double crashT = -1, confirmT = -1;
	double crashSpeed = 0, crashLean = 0, finalTilt = 0, duration = 0;
	int nearFalls = 0;
	bool wet = false;
	bool trail = false;
	double mu = 1.0;
	std::string bike;     // "<type>/<imu mount>"
};

class Episode
{
public:
	World* world = nullptr;
	Moto moto;
	Rider rider;
	Rng rng{ 1 };
	double t = 0;
	double dt = 0.005;
	bool done = false;
	EpisodeResult res;
	std::string csv;              // the IMU log (header + rows)

	void Start(World& w, uint64_t seed, double crashProb, double cityShare = 0.65);
	void Step();                  // advance one 5 ms frame, log one IMU row

private:
	void SetupScenario(double crashProb);
	double lastNormal = 0;
	double abnormalSince = -1;
	bool crashed = false;
	double restSince = -1;
	double endT = 60;
	double onsetLean = 0, onsetSpeed = 0;
	bool inNear = false;
	int scriptedCar = -1;
	double pulloutAt = -1;
	int pulloutNode = -1;
	double tipAt = -1;
	int special = 0;            // 1 U-turn, 2 edge drop, 3 gust, 4 rear seize
	double specialT = -1, specialA = 0, specialB = 0;
	bool specialDone = false;
};
} // namespace moto
