// Motorcycle multibody model (rigid frame + rider, two suspended wheels, tyre forces,
// wheel spin, brakes, engine, aero, gyroscopic torque, crash-contact points).
// Frame coordinates: origin at the rear tyre contact at design ride height, x forward, y left, z up.
#pragma once

#include "SimMath.h"
#include "World.h"
#include <string>

namespace moto
{
struct MotoParams
{
	// Geometry (Cossalter: sport/naked bikes ~1.40 m wheelbase, 23-25 deg caster, ~0.10 m trail)
	double wheelbase = 1.40, caster = Rad(24.0), trail = 0.10;
	double Rf = 0.300, Rr = 0.310;        // tyre outer radius (120/70-17, 180/55-17)
	double crownF = 0.060, crownR = 0.090; // tyre cross-section (crown) radius
	// Mass (bike 165 kg sprung + 38 kg wheels, rider 75 kg)
	double mBike = 165, mRider = 75, muF = 16, muR = 22;
	V3 cgBike{ 0.66, 0, 0.55 }, cgRider{ 0.58, 0, 1.00 };
	V3 boxBike{ 1.9, 0.5, 0.8 }, boxRider{ 0.5, 0.45, 0.8 };
	// Suspension (wheel rates) and tyre vertical stiffness
	double kF = 20000, cF = 1100, travelF = 0.12, sagF = 0.035;
	double kR = 30000, cR = 1400, travelR = 0.13, sagR = 0.035;
	double kTyre = 190000, cTyre = 250;
	// Tyres (normalised by load): cornering, camber and longitudinal stiffness per rad / per unit slip
	double kAlphaF = 12, kAlphaR = 14, kGammaF = 0.9, kGammaR = 0.8, kKappa = 20, sigma = 0.20;
	double IwF = 0.60, IwR = 0.85;        // wheel spin inertia (kg m^2)
	// Powertrain, brakes, drag
	double powerMax = 70000, driveForceMax = 3600, brakeTorqueF = 950, brakeTorqueR = 420;
	double CdA = 0.55, crr = 0.015;
	bool abs = true;
	// IMU mounting point (under the seat)
	V3 sensor{ 0.50, 0, 0.62 };
};

/** Domain randomization: pick a bike type (scooter, 125, sport, cruiser, adventure), jitter its
    physical parameters, the rider's weight and where the IMU is mounted. Returns "<type>/<mount>". */
std::string RandomizeBike(struct Rng& rng, MotoParams& P, bool cambodia = false);
/** Cambodian loads: 0-3 passengers (adults or children) and/or cargo on the rack, lumped into the
    rider mass and centre of mass. Returns "", "/p1", "/p2c", "/cargo"... for the bike label. */
std::string AddLoad(struct Rng& rng, MotoParams& P);

struct MotoControls
{
	double steerTarget = 0;  // rad, positive = steer left
	double throttle = 0;     // 0..1
	double brakeF = 0, brakeR = 0; // 0..1 lever / pedal
	bool feetDown = false;   // rider's feet on the ground (low speed support)
};

struct WheelState
{
	double s = 0, vs = 0;    // suspension compression and rate
	double w = 0;            // spin (rad/s)
	double yDef = 0, xDef = 0; // tyre lateral / longitudinal deflection
	// outputs for inspection
	double Fz = 0, Fx = 0, Fy = 0, slipAngle = 0, slipRatio = 0, camber = 0, mu = 1;
	bool saturated = false, locked = false, inContact = false;
	V3 contact;
	Surface surf = Surface::Asphalt;
};

struct ImuSample
{
	V3 acc;   // specific force (m/s^2), sensor frame = frame axes: x fwd, y left, z up
	V3 gyro;  // rad/s
};

class Moto
{
public:
	MotoParams P;
	// State
	V3 X;              // centre of mass, world (m)
	Quat q;            // frame orientation
	V3 v;              // COM velocity, world
	V3 wB;             // angular velocity, frame axes
	double steer = 0;
	WheelState wf, wr;
	bool riderOn = true;
	MotoControls ctl;
	V3 extForce;          // e.g. a side-wind gust (world, N)

	// Contact info
	bool bodyContact = false;     // a part other than the tyres touched something
	bool obstacleContact = false;
	int obstacleKind = -1;
	double maxContactForce = 0;
	double obstacleClosing = 0;  // fastest approach speed into an obstacle this step (m/s)

	void Reset(const World& w, double x, double y, double heading, double speed, double lean = 0);
	/** Advance by dt (internally sub-stepped at 1 kHz). Returns the averaged IMU sample. */
	ImuSample Step(const World& w, double dt);
	void DropRider();

	// Derived quantities
	double Lean() const;      // rad, positive = leaning right
	double Heading() const;
	double Pitch() const;
	double Speed() const { return std::sqrt(v.x * v.x + v.y * v.y); }
	double ForwardSpeed() const { return v.Dot(q.Rotate({ 1, 0, 0 })); }
	V3 FrameToWorld(const V3& p) const { return X + q.Rotate(p - cg); }
	V3 FrontAxle() const;
	V3 RearAxle() const;
	V3 RiderPos() const { return FrameToWorld(P.cgRider); }
	double mass = 0;
	V3 cg;            // COM in frame coordinates

private:
	void MassProps();
	void SubStep(const World& w, double dt, V3& accOut, V3& wdotOut);
	void Wheel(const World& w, bool front, double dt, V3& F, V3& T);
	void Contacts(const World& w, V3& F, V3& T);
	M3 I, Iinv;
	V3 lastAcc;               // COM acceleration of the previous substep (for the unsprung masses)
	double preF = 0, preR = 0; // spring preloads
};
} // namespace moto
