// Small double-precision math for the simulation core. No Unreal types, so the core also
// builds as a plain console program for fast testing (tools/simtest).
// World frame: x east, y north, z up (right-handed, metres). Bike frame: x forward, y left, z up.
#pragma once

#include <cmath>
#include <algorithm>

namespace moto
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kG = 9.81;

inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double Sign(double v) { return v > 0 ? 1.0 : (v < 0 ? -1.0 : 0.0); }
inline double Deg(double r) { return r * 180.0 / kPi; }
inline double Rad(double d) { return d * kPi / 180.0; }
inline double WrapPi(double a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }

struct V3
{
	double x = 0, y = 0, z = 0;
	V3() = default;
	V3(double ax, double ay, double az) : x(ax), y(ay), z(az) {}
	V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
	V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
	V3 operator-() const { return { -x, -y, -z }; }
	V3 operator*(double s) const { return { x * s, y * s, z * s }; }
	V3 operator/(double s) const { return { x / s, y / s, z / s }; }
	V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	V3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }
	double Dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
	V3 Cross(const V3& o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
	double Len() const { return std::sqrt(x * x + y * y + z * z); }
	double Len2() const { return x * x + y * y + z * z; }
	V3 Norm() const { double l = Len(); return l > 1e-12 ? *this / l : V3(0, 0, 0); }
};
inline V3 operator*(double s, const V3& v) { return v * s; }

struct Quat
{
	double w = 1, x = 0, y = 0, z = 0;
	Quat() = default;
	Quat(double aw, double ax, double ay, double az) : w(aw), x(ax), y(ay), z(az) {}
	static Quat AxisAngle(const V3& axis, double angle)
	{
		V3 a = axis.Norm(); double s = std::sin(angle / 2);
		return { std::cos(angle / 2), a.x * s, a.y * s, a.z * s };
	}
	/** Yaw about z, then pitch about the new y, then roll about the new x (bike: heading, pitch, lean). */
	static Quat FromYPR(double yaw, double pitch, double roll)
	{
		return AxisAngle({ 0, 0, 1 }, yaw) * AxisAngle({ 0, 1, 0 }, pitch) * AxisAngle({ 1, 0, 0 }, roll);
	}
	Quat operator*(const Quat& q) const
	{
		return { w * q.w - x * q.x - y * q.y - z * q.z,
		         w * q.x + x * q.w + y * q.z - z * q.y,
		         w * q.y - x * q.z + y * q.w + z * q.x,
		         w * q.z + x * q.y - y * q.x + z * q.w };
	}
	Quat Conj() const { return { w, -x, -y, -z }; }
	Quat Normalized() const { double n = std::sqrt(w * w + x * x + y * y + z * z); return { w / n, x / n, y / n, z / n }; }
	V3 Rotate(const V3& v) const
	{
		// v' = v + 2w(u x v) + 2 u x (u x v)
		V3 u(x, y, z);
		V3 t = u.Cross(v) * 2.0;
		return v + t * w + u.Cross(t);
	}
	V3 Unrotate(const V3& v) const { return Conj().Rotate(v); }
	/** Integrate with angular velocity given in the BODY frame. */
	Quat IntegrateBody(const V3& wb, double dt) const
	{
		double a = wb.Len() * dt;
		if (a < 1e-12) return *this;
		return ((*this) * AxisAngle(wb, a)).Normalized();
	}
};

struct M3
{
	double m[3][3] = { {0,0,0},{0,0,0},{0,0,0} };
	static M3 Diag(double a, double b, double c) { M3 r; r.m[0][0] = a; r.m[1][1] = b; r.m[2][2] = c; return r; }
	V3 operator*(const V3& v) const
	{
		return { m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
		         m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
		         m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z };
	}
	M3 operator+(const M3& o) const { M3 r; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][j] + o.m[i][j]; return r; }
	/** Inertia of a point mass at offset r (parallel axis term). */
	static M3 PointMass(double mass, const V3& r)
	{
		M3 o; double r2 = r.Len2();
		const double v[3] = { r.x, r.y, r.z };
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j)
				o.m[i][j] = mass * ((i == j ? r2 : 0.0) - v[i] * v[j]);
		return o;
	}
	M3 Inverse() const
	{
		const auto& a = m; M3 r;
		double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
		double id = 1.0 / det;
		r.m[0][0] = (a[1][1] * a[2][2] - a[1][2] * a[2][1]) * id; r.m[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * id; r.m[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * id;
		r.m[1][0] = (a[1][2] * a[2][0] - a[1][0] * a[2][2]) * id; r.m[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * id; r.m[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * id;
		r.m[2][0] = (a[1][0] * a[2][1] - a[1][1] * a[2][0]) * id; r.m[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * id; r.m[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * id;
		return r;
	}
};

/** Small deterministic random generator (same results in the UE build and the console test). */
struct Rng
{
	unsigned long long s = 0x9E3779B97F4A7C15ull;
	explicit Rng(unsigned long long seed = 1) { s ^= seed * 0xD1B54A32D192ED03ull; Next(); Next(); }
	unsigned long long Next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
	double U() { return (Next() >> 11) * (1.0 / 9007199254740992.0); }
	double U(double a, double b) { return a + (b - a) * U(); }
	int I(int a, int b) { return a + (int)(U() * (b - a + 1)) ; } // inclusive
	bool P(double p) { return U() < p; }
	double N() { double u1 = std::max(U(), 1e-12), u2 = U(); return std::sqrt(-2 * std::log(u1)) * std::cos(2 * kPi * u2); }
};
} // namespace moto
