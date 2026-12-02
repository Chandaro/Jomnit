#include "WorldView.h"
#include "Core/World.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"

using namespace moto;

namespace
{
const FLinearColor White(1, 1, 1);

struct FMeshBuf
{
	TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;

	/** UVs are in metres (materials divide by their real tile size). Default: world XY (ground). */
	static FVector2D PlanarUV(const FVector& P) { return FVector2D(P.X, P.Y) / 100.0; }

	static FProcMeshTangent TangentFrom(const FVector& a, const FVector& b, const FVector& c, const FVector2D& ua, const FVector2D& ub, const FVector2D& uc, const FVector& n)
	{
		const FVector e1 = b - a, e2 = c - a;
		const double du1 = ub.X - ua.X, dv1 = ub.Y - ua.Y, du2 = uc.X - ua.X, dv2 = uc.Y - ua.Y;
		const double r = du1 * dv2 - du2 * dv1;
		FVector t = std::fabs(r) > 1e-12 ? (e1 * dv2 - e2 * dv1) / r : e1;
		t = (t - n * FVector::DotProduct(n, t)).GetSafeNormal();
		if (t.IsNearlyZero()) t = FVector::CrossProduct(n, FVector(0, 0, 1)).GetSafeNormal();
		if (t.IsNearlyZero()) t = FVector(1, 0, 0);
		return FProcMeshTangent(t, false);
	}

	// Unreal's front faces wind so that (b-a)x(c-a) points AWAY from the normal; flip when needed.
	void Tri(const FVector& a, const FVector& b, const FVector& c, const FVector& n, const FLinearColor& col)
	{
		int32 i = V.Num();
		const FVector2D ua = PlanarUV(a), ub = PlanarUV(b), uc = PlanarUV(c);
		const FProcMeshTangent tg = TangentFrom(a, b, c, ua, ub, uc, n);
		V.Add(a); V.Add(b); V.Add(c);
		UV.Add(ua); UV.Add(ub); UV.Add(uc);
		for (int k = 0; k < 3; ++k) { N.Add(n); C.Add(col); Tg.Add(tg); }
		if (FVector::DotProduct(FVector::CrossProduct(b - a, c - a), n) > 0) T.Append({ i, i + 2, i + 1 });
		else T.Append({ i, i + 1, i + 2 });
	}
	/** Quad a-b-c-d (in order around the edge). Normal points up for flat quads, else as given. uv4: UVs in metres. */
	void Quad(const FVector& a, const FVector& b, const FVector& c, const FVector& d, const FLinearColor& col = White,
		const FVector* nOverride = nullptr, const FVector2D* uv4 = nullptr)
	{
		FVector n = nOverride ? *nOverride : FVector::CrossProduct(b - a, d - a).GetSafeNormal();
		if (!nOverride && n.Z < 0) n = -n;
		const FVector2D ua = uv4 ? uv4[0] : PlanarUV(a), ub = uv4 ? uv4[1] : PlanarUV(b), uc = uv4 ? uv4[2] : PlanarUV(c), ud = uv4 ? uv4[3] : PlanarUV(d);
		const FProcMeshTangent tg = TangentFrom(a, b, d, ua, ub, ud, n);
		int32 i = V.Num();
		V.Add(a); V.Add(b); V.Add(c); V.Add(d);
		UV.Add(ua); UV.Add(ub); UV.Add(uc); UV.Add(ud);
		for (int k = 0; k < 4; ++k) { N.Add(n); C.Add(col); Tg.Add(tg); }
		if (FVector::DotProduct(FVector::CrossProduct(b - a, d - a), n) > 0) T.Append({ i, i + 2, i + 1, i, i + 3, i + 2 });
		else T.Append({ i, i + 1, i + 2, i, i + 2, i + 3 });
	}
	/** Box; side faces get UVs (along the face, height) in metres so wall textures keep real size. */
	void Box(const FVector& c, const FVector& h, double yawDeg, const FLinearColor& col, bool bottom = false)
	{
		const FQuat q(FRotator(0, yawDeg, 0));
		auto P = [&](double x, double y, double z) { return c + q.RotateVector(FVector(x * h.X, y * h.Y, z * h.Z)); };
		auto Nn = [&](double x, double y, double z) { return q.RotateVector(FVector(x, y, z)); };
		const double z0 = -(c.Z - h.Z) / 100.0, z1 = -(c.Z + h.Z) / 100.0, lx = 2 * h.X / 100.0, ly = 2 * h.Y / 100.0; // v grows downward
		FVector n;
		n = Nn(0, 0, 1);  Quad(P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1), col, &n);
		if (bottom) { n = Nn(0, 0, -1); Quad(P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1), col, &n); }
		const FVector2D fx[4] = { { 0, z0 }, { ly, z0 }, { ly, z1 }, { 0, z1 } };
		const FVector2D fy[4] = { { 0, z0 }, { 0, z1 }, { lx, z1 }, { lx, z0 } };
		const FVector2D fyb[4] = { { 0, z0 }, { lx, z0 }, { lx, z1 }, { 0, z1 } };
		const FVector2D fxb[4] = { { 0, z0 }, { 0, z1 }, { ly, z1 }, { ly, z0 } };
		n = Nn(1, 0, 0);  Quad(P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1), col, &n, fx);
		n = Nn(-1, 0, 0); Quad(P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1), P(-1, 1, -1), col, &n, fxb);
		n = Nn(0, 1, 0);  Quad(P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1), P(1, 1, -1), col, &n, fy);
		n = Nn(0, -1, 0); Quad(P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1), col, &n, fyb);
	}
	/** Flat ellipse in the ground plane (UE units). */
	void Disk(const FVector& c, double rx, double ry, double yawDeg, int segs, const FLinearColor& col)
	{
		const FQuat q(FRotator(0, yawDeg, 0));
		const FVector up(0, 0, 1);
		for (int i = 0; i < segs; ++i)
		{
			double a0 = 2 * kPi * i / segs, a1 = 2 * kPi * (i + 1) / segs;
			Tri(c, c + q.RotateVector(FVector(std::cos(a0) * rx, std::sin(a0) * ry, 0)), c + q.RotateVector(FVector(std::cos(a1) * rx, std::sin(a1) * ry, 0)), up, col);
		}
	}
	void Commit(UProceduralMeshComponent* PM, int32 Section, UMaterialInterface* Mat, bool bCollision)
	{
		if (V.Num() == 0) return;
		PM->CreateMeshSection_LinearColor(Section, V, T, N, UV, C, Tg, bCollision);
		PM->SetMaterial(Section, Mat);
	}
};

// A sedan built from basic shapes (origin on the ground at the car centre, cm / m scale)
struct FCarPart { int Mesh; FVector Loc; FVector Size; FRotator Rot; int Mat; };
enum { CM_Cube, CM_Cyl, CM_Sph };
enum { MAT_Paint, MAT_Glass, MAT_Tyre, MAT_Alu, MAT_Black, MAT_Light, MAT_Red, MAT_Count };
const FCarPart kCar[] = {
	{ CM_Cube, { 0, 0, 55 }, { 4.45, 1.78, 0.55 }, { 0, 0, 0 }, MAT_Paint },        // lower body
	{ CM_Cube, { 158, 0, 84 }, { 1.15, 1.70, 0.10 }, { -7, 0, 0 }, MAT_Paint },     // bonnet
	{ CM_Cube, { -178, 0, 86 }, { 0.85, 1.68, 0.09 }, { 4, 0, 0 }, MAT_Paint },     // boot lid
	{ CM_Cube, { -20, 0, 112 }, { 2.05, 1.56, 0.44 }, { 0, 0, 0 }, MAT_Glass },     // cabin (side windows)
	{ CM_Cube, { 78, 0, 117 }, { 0.70, 1.54, 0.05 }, { -48, 0, 0 }, MAT_Glass },    // windscreen
	{ CM_Cube, { -125, 0, 117 }, { 0.72, 1.54, 0.05 }, { 45, 0, 0 }, MAT_Glass },   // rear window
	{ CM_Cube, { -22, 0, 136 }, { 1.62, 1.50, 0.06 }, { 0, 0, 0 }, MAT_Paint },     // roof
	{ CM_Cube, { -20, -79, 92 }, { 2.4, 0.04, 0.08 }, { 0, 0, 0 }, MAT_Black },     // window trim
	{ CM_Cube, { -20, 79, 92 }, { 2.4, 0.04, 0.08 }, { 0, 0, 0 }, MAT_Black },
	{ CM_Cube, { 224, 0, 45 }, { 0.10, 1.76, 0.24 }, { 0, 0, 0 }, MAT_Black },      // bumpers
	{ CM_Cube, { -224, 0, 45 }, { 0.10, 1.76, 0.24 }, { 0, 0, 0 }, MAT_Black },
	{ CM_Sph, { 222, -62, 72 }, { 0.06, 0.36, 0.14 }, { 0, 0, 0 }, MAT_Light },     // headlights
	{ CM_Sph, { 222, 62, 72 }, { 0.06, 0.36, 0.14 }, { 0, 0, 0 }, MAT_Light },
	{ CM_Cube, { -225, -62, 80 }, { 0.03, 0.36, 0.10 }, { 0, 0, 0 }, MAT_Red },     // tail lights
	{ CM_Cube, { -225, 62, 80 }, { 0.03, 0.36, 0.10 }, { 0, 0, 0 }, MAT_Red },
	{ CM_Cyl, { 135, -80, 33 }, { 0.66, 0.66, 0.24 }, { 0, 0, 90 }, MAT_Tyre },     // wheels
	{ CM_Cyl, { 135, 80, 33 }, { 0.66, 0.66, 0.24 }, { 0, 0, 90 }, MAT_Tyre },
	{ CM_Cyl, { -135, -80, 33 }, { 0.66, 0.66, 0.24 }, { 0, 0, 90 }, MAT_Tyre },
	{ CM_Cyl, { -135, 80, 33 }, { 0.66, 0.66, 0.24 }, { 0, 0, 90 }, MAT_Tyre },
	{ CM_Cyl, { 135, -82, 33 }, { 0.40, 0.40, 0.25 }, { 0, 0, 90 }, MAT_Alu },      // rims
	{ CM_Cyl, { 135, 82, 33 }, { 0.40, 0.40, 0.25 }, { 0, 0, 90 }, MAT_Alu },
	{ CM_Cyl, { -135, -82, 33 }, { 0.40, 0.40, 0.25 }, { 0, 0, 90 }, MAT_Alu },
	{ CM_Cyl, { -135, 82, 33 }, { 0.40, 0.40, 0.25 }, { 0, 0, 90 }, MAT_Alu },
};

// Road-relative point to UE position
FVector RoadPoint(const Edge& E, double s, double d, double dz, const World& W)
{
	double cx, cy, h; E.PointAt(s, cx, cy, h);
	double x = cx - std::sin(h) * d, y = cy + std::cos(h) * d;
	return ToUE(x, y, W.Terrain(x, y) + dz); // same rule as the physics
}
} // namespace

// ====================================================================== traffic car

ATrafficCar::ATrafficCar()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ATrafficCar::Init(const FSimMaterials& M, const FLinearColor& Paint, int Kind)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto Part = [&](UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FRotator& Rot, UMaterialInterface* Mat)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(Root);
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Size / 100.0);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMaterial(0, Mat);
		C->RegisterComponent();
		return C;
	};
	UStaticMesh* Sph = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Mats[MAT_Count] = {
		M.Make(this, Paint, 0.22f, 0.05f, 0.35f),
		M.Make(this, FLinearColor(0.015f, 0.02f, 0.025f), 0.04f, 0.0f, 0.2f),
		M.Make(this, FLinearColor(0.012f, 0.012f, 0.012f), 0.85f, 0.25f),
		M.Make(this, FLinearColor(0.6f, 0.6f, 0.62f), 0.3f, 0.05f, 1.0f),
		M.Make(this, FLinearColor(0.02f, 0.02f, 0.02f), 0.6f, 0.2f),
		M.Make(this, FLinearColor(0.95f, 0.95f, 0.9f), 0.05f, 0.0f),
		M.Make(this, FLinearColor(0.6f, 0.0f, 0.0f), 0.2f, 0.0f) };
	UStaticMesh* Meshes[3] = { Cube, Cyl, Sph };
	if (Kind == Car::Moto || Kind == Car::TukTuk || Kind == Car::Truck)
	{
		const int h = (int)(std::fabs(Paint.R * 1000 + Paint.G * 100)) % 4;
		UMaterialInterface* Shirt = M.Make(this, h == 0 ? FLinearColor(0.7f, 0.7f, 0.72f) : h == 1 ? FLinearColor(0.05f, 0.1f, 0.3f) : h == 2 ? FLinearColor(0.4f, 0.05f, 0.05f) : FLinearColor(0.1f, 0.1f, 0.1f), 0.8f, 0.3f);
		UMaterialInterface* Skin = M.Make(this, FLinearColor(0.42f, 0.27f, 0.17f), 0.6f, 0.1f);
		auto Wheel = [&](const FVector& At, double Dia, double Wd) { Wheels.Add(Part(Cyl, At, FVector(Dia, Dia, Wd), FRotator(0, 0, 90), Mats[MAT_Tyre])); };
		// a motorbike with its rider, at local x offset ox
		auto MotoRider = [&](double ox)
		{
			Wheel(FVector(ox + 62, 0, 28), 56, 10); Wheel(FVector(ox - 62, 0, 28), 56, 10);
			Parts.Add(Part(Cube, FVector(ox, 0, 52), FVector(105, 26, 28), FRotator::ZeroRotator, Mats[MAT_Paint]));
			Parts.Add(Part(Cube, FVector(ox - 20, 0, 74), FVector(62, 26, 8), FRotator::ZeroRotator, Mats[MAT_Black]));
			Parts.Add(Part(Cube, FVector(ox + 52, 0, 62), FVector(6, 8, 70), FRotator(-25, 0, 0), Mats[MAT_Alu]));
			Parts.Add(Part(Cube, FVector(ox + 42, 0, 98), FVector(6, 64, 4), FRotator::ZeroRotator, Mats[MAT_Black]));
			Parts.Add(Part(Sph, FVector(ox + 60, 0, 84), FVector(15, 15, 15), FRotator::ZeroRotator, Mats[MAT_Light]));
			Parts.Add(Part(Cube, FVector(ox - 12, 0, 112), FVector(26, 38, 52), FRotator(-10, 0, 0), Shirt));      // rider
			Parts.Add(Part(Sph, FVector(ox - 6, 0, 152), FVector(24, 22, 26), FRotator::ZeroRotator, h % 2 ? Mats[MAT_Light] : Skin));
			for (int sd = -1; sd <= 1; sd += 2)
			{
				Parts.Add(Part(Cube, FVector(ox + 8, sd * 16, 80), FVector(42, 13, 13), FRotator::ZeroRotator, Mats[MAT_Black]));
				Parts.Add(Part(Cube, FVector(ox + 22, sd * 22, 108), FVector(40, 9, 9), FRotator(20, 0, 0), Shirt));
			}
		};
		if (Kind == Car::Moto) { MotoRider(0); return; }
		if (Kind == Car::TukTuk)
		{
			// remork: a motorbike pulling a covered passenger trailer
			MotoRider(125);
			Parts.Add(Part(Cube, FVector(-60, 0, 58), FVector(230, 150, 14), FRotator::ZeroRotator, Mats[MAT_Paint]));
			Parts.Add(Part(Cube, FVector(-60, 0, 202), FVector(245, 160, 6), FRotator::ZeroRotator, Mats[MAT_Black]));
			for (int sd = -1; sd <= 1; sd += 2)
			{
				Parts.Add(Part(Cube, FVector(-60, sd * 60, 85), FVector(200, 30, 40), FRotator::ZeroRotator, Mats[MAT_Black])); // benches
				for (int k = -1; k <= 1; k += 2) Parts.Add(Part(Cyl, FVector(-60 + k * 110, sd * 74, 130), FVector(4, 4, 140), FRotator::ZeroRotator, Mats[MAT_Alu]));
				Wheel(FVector(-60, sd * 82, 30), 60, 14);
			}
			Parts.Add(Part(Cube, FVector(60, 0, 50), FVector(80, 6, 6), FRotator::ZeroRotator, Mats[MAT_Alu])); // hitch
			return;
		}
		// truck: cab, cargo box on a chassis, six wheels
		Parts.Add(Part(Cube, FVector(330, 0, 165), FVector(170, 240, 230), FRotator::ZeroRotator, Mats[MAT_Paint]));
		Parts.Add(Part(Cube, FVector(416, 0, 200), FVector(4, 220, 90), FRotator::ZeroRotator, Mats[MAT_Glass]));
		Parts.Add(Part(Cube, FVector(-80, 0, 205), FVector(640, 250, 270), FRotator::ZeroRotator, M.Make(this, FLinearColor(0.2f, 0.25f, 0.18f), 0.9f, 0.5f)));
		Parts.Add(Part(Cube, FVector(100, 0, 65), FVector(860, 90, 30), FRotator::ZeroRotator, Mats[MAT_Black]));
		for (double x : { 330.0, -150.0, -290.0 }) for (int sd = -1; sd <= 1; sd += 2) Wheel(FVector(x, sd * 105, 50), 100, 30);
		return;
	}
	if (Kind == Car::Suv) SetActorScale3D(FVector(1.07, 1.06, 1.25)); // taller, bigger (Lexus / Land Cruiser are common)
	for (const FCarPart& P : kCar)
	{
		UStaticMeshComponent* C = Part(Meshes[P.Mesh], P.Loc, P.Size * 100.0, P.Rot, Mats[P.Mat]);
		if (P.Mat == MAT_Tyre || P.Mat == MAT_Alu) Wheels.Add(C);
		else if (P.Mat == MAT_Red) { if (!BrakeL) BrakeL = C; else BrakeR = C; }
		else Parts.Add(C);
	}
}

void ATrafficCar::SetPose(const moto::Car& C, float Dt)
{
	SetActorLocationAndRotation(ToUE(C.x, C.y, C.z), FRotator(0, YawUE(C.hdg), 0));
	WheelAngle += (float)(C.v * Dt / 0.32 * 180.0 / kPi);
	for (UStaticMeshComponent* W : Wheels) W->SetRelativeRotation(FRotator(-WheelAngle, 0, 90));
	const float s = C.braking ? 1.6f : 1.0f;
	if (BrakeL) BrakeL->SetRelativeScale3D(FVector(0.03, 0.36, 0.10) * s);
	if (BrakeR) BrakeR->SetRelativeScale3D(FVector(0.03, 0.36, 0.10) * s);
}

// ====================================================================== movers

AMoverActor::AMoverActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void AMoverActor::Init(const FSimMaterials& M, int InKind)
{
	Kind = InKind;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sph = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto Part = [&](UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FRotator& Rot, UMaterialInterface* Mat)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh); C->SetupAttachment(Root);
		C->SetRelativeLocation(Loc); C->SetRelativeRotation(Rot); C->SetRelativeScale3D(Size);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMaterial(0, Mat); C->RegisterComponent();
	};
	// Origin at the centre of the simulated box; sizes in metres
	if (Kind == Mover::Pedestrian)
	{
		UMaterialInterface* Coat = M.Make(this, FLinearColor(0.15f, 0.2f, 0.35f), 0.7f, 0.3f);
		UMaterialInterface* Jeans = M.Make(this, FLinearColor(0.05f, 0.07f, 0.12f), 0.8f, 0.3f);
		UMaterialInterface* Skin = M.Make(this, FLinearColor(0.55f, 0.38f, 0.28f), 0.6f, 0.1f);
		Part(Cyl, FVector(0, 0, 25), FVector(0.38, 0.26, 0.6), FRotator::ZeroRotator, Coat);
		Part(Sph, FVector(0, 0, 70), FVector(0.22, 0.2, 0.25), FRotator::ZeroRotator, Skin);
		for (int s = -1; s <= 1; s += 2) Part(Cyl, FVector(0, s * 9, -45), FVector(0.13, 0.13, 0.8), FRotator::ZeroRotator, Jeans);
	}
	else if (Kind == Mover::Animal)
	{
		UMaterialInterface* Fur = M.Make(this, FLinearColor(0.25f, 0.14f, 0.07f), 0.9f, 0.6f);
		Part(Sph, FVector(0, 0, 10), FVector(1.4, 0.45, 0.55), FRotator::ZeroRotator, Fur);
		Part(Cyl, FVector(75, 0, 35), FVector(0.16, 0.16, 0.6), FRotator(-40, 0, 0), Fur);
		Part(Sph, FVector(95, 0, 62), FVector(0.35, 0.18, 0.2), FRotator::ZeroRotator, Fur);
		for (int i = 0; i < 4; ++i)
			Part(Cyl, FVector(i < 2 ? 50 : -50, (i % 2) ? 14 : -14, -35), FVector(0.07, 0.07, 0.75), FRotator::ZeroRotator, Fur);
	}
	else if (Kind == Mover::Cow)
	{
		// white zebu / grey water buffalo
		UMaterialInterface* Hide = M.Make(this, std::fmod(GetUniqueID() * 0.37, 1.0) < 0.6 ? FLinearColor(0.75f, 0.72f, 0.66f) : FLinearColor(0.08f, 0.08f, 0.09f), 0.9f, 0.5f);
		Part(Sph, FVector(0, 0, 15), FVector(2.0, 0.7, 0.85), FRotator::ZeroRotator, Hide);
		Part(Sph, FVector(15, 0, 50), FVector(0.5, 0.4, 0.35), FRotator::ZeroRotator, Hide);          // hump
		Part(Sph, FVector(110, 0, 25), FVector(0.55, 0.32, 0.38), FRotator(-20, 0, 0), Hide);         // head
		for (int i = 0; i < 4; ++i) Part(Cyl, FVector(i < 2 ? 65 : -65, (i % 2) ? 20 : -20, -45), FVector(0.1, 0.1, 0.65), FRotator::ZeroRotator, Hide);
	}
	else if (Kind == Mover::Dog)
	{
		UMaterialInterface* Fur = M.Make(this, FLinearColor(0.35f, 0.22f, 0.1f), 0.9f, 0.6f);
		Part(Sph, FVector(0, 0, 5), FVector(0.7, 0.25, 0.3), FRotator::ZeroRotator, Fur);
		Part(Sph, FVector(38, 0, 20), FVector(0.25, 0.17, 0.2), FRotator::ZeroRotator, Fur);
		for (int i = 0; i < 4; ++i) Part(Cyl, FVector(i < 2 ? 22 : -22, (i % 2) ? 8 : -8, -15), FVector(0.05, 0.05, 0.3), FRotator::ZeroRotator, Fur);
	}
	else
	{
		UMaterialInterface* Paint = M.Make(this, FLinearColor(0.35f, 0.36f, 0.38f), 0.25f, 0.05f, 0.35f);
		UMaterialInterface* Glass = M.Make(this, FLinearColor(0.02f, 0.02f, 0.025f), 0.05f, 0.0f);
		Part(Cube, FVector(0, 0, -10), FVector(0.06, 1.0, 0.7), FRotator::ZeroRotator, Paint);
		Part(Cube, FVector(0, 0, 45), FVector(0.03, 0.9, 0.4), FRotator::ZeroRotator, Glass);
	}
}

void AMoverActor::SetPose(const Mover& Mv)
{
	SetActorLocationAndRotation(ToUE(Mv.c), FRotator(0, YawUE(Mv.yaw), 0));
	SetActorHiddenInGame(Kind == Mover::Door && !Mv.active); // a door is closed until it opens
}

// ====================================================================== world

AWorldView::AWorldView()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

FLinearColor AWorldView::CarPaint(int i)
{
	static const FLinearColor P[8] = {
		{ 0.8f, 0.8f, 0.82f }, { 0.02f, 0.02f, 0.025f }, { 0.35f, 0.36f, 0.38f }, { 0.45f, 0.02f, 0.02f },
		{ 0.03f, 0.08f, 0.3f }, { 0.6f, 0.6f, 0.58f }, { 0.12f, 0.2f, 0.12f }, { 0.5f, 0.3f, 0.05f } };
	return P[((i % 8) + 8) % 8];
}

UProceduralMeshComponent* AWorldView::NewMesh(const TCHAR* Name, bool bCollision)
{
	UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this, Name);
	PM->SetupAttachment(RootComponent);
	PM->bUseComplexAsSimpleCollision = true;
	PM->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	PM->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	PM->RegisterComponent();
	AddInstanceComponent(PM);
	return PM;
}

UInstancedStaticMeshComponent* AWorldView::NewISM(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Mat)
{
	UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this, Name);
	I->SetupAttachment(RootComponent);
	I->SetStaticMesh(Mesh);
	I->SetMaterial(0, Mat);
	I->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	I->SetCollisionProfileName(TEXT("BlockAll"));
	I->RegisterComponent();
	AddInstanceComponent(I);
	return I;
}

void AWorldView::SetWet(bool bWet)
{
	if (AsphaltMat)
	{
		// Wet asphalt: darker and mirror-like (water fills the texture)
		AsphaltMat->SetVectorParameterValue(TEXT("Tint"), bWet ? FLinearColor(0.42f, 0.42f, 0.44f) : FLinearColor(0.8f, 0.8f, 0.82f));
		AsphaltMat->SetScalarParameterValue(TEXT("RoughMul"), bWet ? 0.18f : 1.0f);
		AsphaltMat->SetScalarParameterValue(TEXT("NormalStrength"), bWet ? 0.35f : 1.0f);
	}
	if (MarkMat) MarkMat->SetScalarParameterValue(TEXT("Roughness"), bWet ? 0.1f : 0.6f);
}

// Railway crossing (metre gauge rails on concrete panels) or a wooden plank bridge over a canal
static void AddRailOrPlanks(const World& W, const Feature& f, FMeshBuf& Steel, FMeshBuf& Wood, FMeshBuf& Water, FMeshBuf& Panels)
{
	const double c = std::cos(f.yaw), sn = std::sin(f.yaw);
	auto At = [&](double lx, double ly, double dz) { const double x = f.x + lx * c - ly * sn, y = f.y + lx * sn + ly * c; return ToUE(x, y, W.GroundAt(x, y).z + dz); };
	if (f.type == Feature::Rail)
	{
		for (double lx = -f.rx; lx < f.rx; lx += 1.0)
		{
			const double l2 = std::min(f.rx, lx + 1.0);
			Panels.Quad(At(lx, -1.25, 0.003), At(l2, -1.25, 0.003), At(l2, 1.25, 0.003), At(lx, 1.25, 0.003));
			for (int k = -1; k <= 1; k += 2)
				Steel.Quad(At(lx, k * 0.53 - 0.032, 0.006), At(l2, k * 0.53 - 0.032, 0.006), At(l2, k * 0.53 + 0.032, 0.006), At(lx, k * 0.53 + 0.032, 0.006));
		}
		return;
	}
	// planks across the deck (gaps every 25 cm, a missing one if depth < 0), water in the canal beside it
	for (double lx = -f.rx; lx < f.rx - 0.2; lx += 0.25)
	{
		if (f.depth < 0 && std::fabs(lx + 0.12) < 0.13) continue;
		const double x = f.x + (lx + 0.12) * c, y = f.y + (lx + 0.12) * sn;
		Wood.Box(ToUE(x, y, W.GroundAt(x, y).z - 0.03), FVector(11.5, f.ry * 100, 3.5), YawUE(f.yaw), White);
	}
	for (int k = -1; k <= 1; k += 2)
	{
		const double x = f.x - sn * k * (f.ry + 2.5), y = f.y + c * k * (f.ry + 2.5);
		Water.Disk(ToUE(x, y, W.Terrain(x, y) - 0.6), f.rx * 100 + 200, 250, YawUE(f.yaw), 20, White);
	}
}

void AWorldView::Build(const World& W, const FSimMaterials& M)
{
	Mats = M;
	GroundMesh = NewMesh(TEXT("Ground"), true);
	Roads = NewMesh(TEXT("Roads"), true);
	Details = NewMesh(TEXT("Details"), false);
	Buildings = NewMesh(TEXT("Buildings"), true);
	Temp = NewMesh(TEXT("Temp"), false);

	AsphaltMat = M.MakeTex(this, TEXT("asphalt_02"), 4.0f, FLinearColor(0.8f, 0.8f, 0.82f));
	MarkMat = M.Make(this, FLinearColor(0.75f, 0.75f, 0.72f), 0.6f, 0.3f);
	UMaterialInstanceDynamic* GrassM = M.MakeTex(this, TEXT("leafy_grass"), 3.0f, W.cambodia ? FLinearColor(0.55f, 0.85f, 0.3f) : FLinearColor(0.5f, 0.72f, 0.38f)); // Cambodia: rice paddies
	UMaterialInstanceDynamic* LaterM = M.Make(this, FLinearColor(0.42f, 0.15f, 0.06f), 0.95f, 1.0f);   // red laterite
	UMaterialInstanceDynamic* SlopeM = M.MakeTex(this, TEXT("leafy_grass"), 2.0f, FLinearColor(0.45f, 0.6f, 0.3f));
	UMaterialInstanceDynamic* WoodM = M.Make(this, FLinearColor(0.22f, 0.14f, 0.07f), 0.8f, 0.8f);
	UMaterialInstanceDynamic* SteelM = M.Make(this, FLinearColor(0.5f, 0.5f, 0.52f), 0.3f, 0.2f, 1.0f);
	UMaterialInstanceDynamic* WaterM = M.Make(this, FLinearColor(0.09f, 0.07f, 0.045f), 0.03f, 0.1f);  // muddy brown water
	UMaterialInstanceDynamic* Concrete = M.MakeTex(this, TEXT("concrete_pavement"), 2.5f, FLinearColor(0.95f, 0.95f, 0.95f));
	UMaterialInstanceDynamic* CurbM = M.MakeTex(this, TEXT("concrete_pavement"), 1.2f, FLinearColor(1.1f, 1.1f, 1.08f));
	UMaterialInstanceDynamic* GravelM = M.MakeTex(this, TEXT("asphalt_02"), 2.0f, FLinearColor(1.1f, 0.95f, 0.75f));
	UMaterialInstanceDynamic* ManholeM = M.Make(this, FLinearColor(0.06f, 0.06f, 0.06f), 0.45f, 0.5f, 0.7f);
	UMaterialInstanceDynamic* HoleM = M.Make(this, FLinearColor(0.018f, 0.016f, 0.014f), 0.95f, 0.9f);
	UMaterialInstanceDynamic* BumpM = M.Make(this, FLinearColor(0.55f, 0.42f, 0.03f), 0.7f, 0.3f);
	UMaterialInstanceDynamic* BuildingPlaster = M.MakeTex(this, TEXT("beige_wall_001"), 3.0f, FLinearColor(1, 1, 1), 1.f, 1.f, true);
	UMaterialInstanceDynamic* BuildingBrick = M.MakeTex(this, TEXT("brick_wall_003"), 2.5f, FLinearColor(1, 1, 1), 1.f, 1.f, true);

	// ---------------- terrain (8 m grid), slightly below the roads
	{
		FMeshBuf B;
		const double ext = W.extent, step = 8.0;
		const int n = (int)(2 * ext / step);
		TArray<FVector> Row0, Row1;
		const double below = 0.15; // just under every road surface (city asphalt slopes down to the kerb)
		auto Pt = [&](int i, int j) { double x = -ext + i * step, y = -ext + j * step; return ToUE(x, y, W.Terrain(x, y) - below); };
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j)
			{
				float tint = 0.85f + 0.3f * (float)((i * 7349 + j * 9157) % 100) / 100.f;
				B.Quad(Pt(i, j), Pt(i + 1, j), Pt(i + 1, j + 1), Pt(i, j + 1), FLinearColor(tint, tint, tint));
			}
		B.Commit(GroundMesh, 0, GrassM, true);
	}

	// ---------------- roads, sidewalks, curbs, shoulders, junctions, markings
	FMeshBuf Asph, Side, Curb, Shoulder, Mark, Plot, Park, Dirt, Later, Village, Slope;
	auto trimAt = [&](int node, int self)
	{
		double t = 0;
		for (int e2 : W.nodes[node].edges) if (e2 != self) t = std::max(t, W.edges[e2].halfW);
		return t;
	};
	for (int e = 0; e < (int)W.edges.size(); ++e)
	{
		const Edge& E = W.edges[e];
		const double hw = E.halfW;
		const double tA = trimAt(E.a, e), tB = trimAt(E.b, e);
		const double ds = 2.0;
		if (W.cambodia && !E.city)
		{
			// Sample the physics ground across the road: road, shoulder, embankment slope down to the paddies
			auto GP = [&](double s, double d)
			{
				double cx, cy, h; E.PointAt(s, cx, cy, h);
				const double x = cx - std::sin(h) * d, y = cy + std::cos(h) * d;
				return ToUE(x, y, W.GroundAt(x, y).z + 0.004);
			};
			for (double s = 0; s < E.length - 1e-6; s += ds)
			{
				const double s2 = std::min(E.length, s + ds), sm = 0.5 * (s + s2);
				const bool village = E.kind == Edge::Laterite && E.InVillage(sm);
				const double rw = village ? 2.0 : hw, sw = E.sideW;
				const bool nearEnd = sm < 12.0 || sm > E.length - 12.0;
				const double st[11] = { -(rw + sw + 3.2), -(rw + sw + 1.6), -(rw + sw), -rw, -rw * 0.5, 0.0, rw * 0.5, rw, rw + sw, rw + sw + 1.6, rw + sw + 3.2 };
				for (int k = 0; k < 10; ++k)
				{
					const double d0 = st[k], d1 = st[k + 1], dm = std::fabs(0.5 * (d0 + d1));
					const bool road = dm < rw, shoulder = !road && dm < rw + sw;
					if (!road && nearEnd) continue;
					FMeshBuf& Tgt = road ? (E.kind == Edge::National ? Asph : village ? Village : Later) : shoulder ? Later : Slope;
					const FVector2D uv[4] = { { d0, s }, { d0, s2 }, { d1, s2 }, { d1, s } };
					Tgt.Quad(GP(s, d0), GP(s2, d0), GP(s2, d1), GP(s, d1), White, nullptr, uv);
				}
				// faded dashed centre line on national roads
				if (E.kind == Edge::National && std::fmod(s, 9.0) < 3.0 && !nearEnd)
					Mark.Quad(GP(s, -0.06) + FVector(0, 0, 0.5), GP(s2, -0.06) + FVector(0, 0, 0.5), GP(s2, 0.06) + FVector(0, 0, 0.5), GP(s, 0.06) + FVector(0, 0, 0.5));
			}
			continue;
		}
		if (E.trail)
		{
			for (double s = 0; s < E.length - 1e-6; s += ds)
			{
				double s2 = std::min(E.length, s + ds);
				for (int k = 0; k < 2; ++k)
				{
					double d0 = -hw + hw * k, d1 = d0 + hw;
					const FVector2D uvD[4] = { { d0, s }, { d0, s2 }, { d1, s2 }, { d1, s } };
					Dirt.Quad(RoadPoint(E, s, d0, 0.006, W), RoadPoint(E, s2, d0, 0.006, W), RoadPoint(E, s2, d1, 0.006, W), RoadPoint(E, s, d1, 0.006, W), White, nullptr, uvD);
				}
			}
			continue;
		}
		// asphalt: 4 strips across
		for (double s = 0; s < E.length - 1e-6; s += ds)
		{
			double s2 = std::min(E.length, s + ds);
			for (int k = 0; k < 4; ++k)
			{
				double d0 = -hw + 2 * hw * k / 4, d1 = -hw + 2 * hw * (k + 1) / 4;
				const FVector2D uvR[4] = { { d0, s }, { d0, s2 }, { d1, s2 }, { d1, s } };
				Asph.Quad(RoadPoint(E, s, d0, -0.02 * std::fabs(d0) + 0.004, W), RoadPoint(E, s2, d0, -0.02 * std::fabs(d0) + 0.004, W),
				          RoadPoint(E, s2, d1, -0.02 * std::fabs(d1) + 0.004, W), RoadPoint(E, s, d1, -0.02 * std::fabs(d1) + 0.004, W), White, nullptr, uvR);
			}
			if (s + ds < tA || s > E.length - tB) continue;
			for (int side = -1; side <= 1; side += 2)
			{
				const double dIn = side * hw, dOut = side * (hw + E.sideW);
				if (E.curbH > 0)
				{
					const double zEdge = -0.02 * hw + 0.004, zTop = 0.03;
					FVector n = (RoadPoint(E, s, dOut, 0, W) - RoadPoint(E, s, dIn, 0, W)).GetSafeNormal();
					n = -n;
					const FVector2D uvF[4] = { { s, -zEdge }, { s2, -zEdge }, { s2, -zTop }, { s, -zTop } };
					Curb.Quad(RoadPoint(E, s, dIn, zEdge, W), RoadPoint(E, s2, dIn, zEdge, W), RoadPoint(E, s2, dIn, zTop, W), RoadPoint(E, s, dIn, zTop, W), White, &n, uvF);
					const double dCurb = side * (hw + 0.15);
					const FVector2D uvC[4] = { { dIn, s }, { dIn, s2 }, { dCurb, s2 }, { dCurb, s } };
					Curb.Quad(RoadPoint(E, s, dIn, zTop, W), RoadPoint(E, s2, dIn, zTop, W), RoadPoint(E, s2, dCurb, zTop, W), RoadPoint(E, s, dCurb, zTop, W), White, nullptr, uvC);
					const FVector2D uvS[4] = { { dCurb, s }, { dCurb, s2 }, { dOut, s2 }, { dOut, s } };
					Side.Quad(RoadPoint(E, s, dCurb, zTop, W), RoadPoint(E, s2, dCurb, zTop, W), RoadPoint(E, s2, dOut, zTop, W), RoadPoint(E, s, dOut, zTop, W), White, nullptr, uvS);
				}
				else
				{
					const double z0 = -0.02 * hw, z1 = z0 - 0.04 * E.sideW;
					const FVector2D uvG[4] = { { dIn, s }, { dIn, s2 }, { dOut, s2 }, { dOut, s } };
					Shoulder.Quad(RoadPoint(E, s, dIn, z0 + 0.002, W), RoadPoint(E, s2, dIn, z0 + 0.002, W), RoadPoint(E, s2, dOut, z1, W), RoadPoint(E, s, dOut, z1, W), White, nullptr, uvG);
				}
			}
		}
		// markings (same rules as the physics in World::GroundAt)
		auto line = [&](double off, double w, bool dashed)
		{
			for (double s = tA + 0.5; s < E.length - tB - 0.5; s += 1.0)
			{
				if (dashed && std::fmod(s, 9.0) >= 3.0) continue;
				double s2 = std::min(s + 1.0, E.length - tB - 0.5);
				double z0 = -0.02 * std::fabs(off) + 0.009;
				Mark.Quad(RoadPoint(E, s, off - w / 2, z0, W), RoadPoint(E, s2, off - w / 2, z0, W), RoadPoint(E, s2, off + w / 2, z0, W), RoadPoint(E, s, off + w / 2, z0, W));
			}
		};
		line(0.0, 0.12, !E.city || E.lanesEach == 1);
		if (E.lanesEach == 2) { line(E.laneW, 0.12, true); line(-E.laneW, 0.12, true); }
		double edgeLine = E.city ? E.lanesEach * E.laneW : hw - 0.25;
		line(edgeLine, 0.15, false); line(-edgeLine, 0.15, false);
		if (E.city)
			for (int end = 0; end < 2; ++end)
			{
				double s0 = end == 0 ? 4.0 : E.length - 8.0, s1 = s0 + 4.0;
				for (double d = -hw + 0.3; d < hw - 0.3; d += 1.0)
				{
					double dd = d - std::fmod(d + 50.0, 1.0); // stripe start aligned like the physics
					double a = std::max(dd, -hw + 0.3), b = std::min(dd + 0.5, hw - 0.3);
					if (b <= a) continue;
					Mark.Quad(RoadPoint(E, s0, a, 0.009, W), RoadPoint(E, s1, a, 0.009, W), RoadPoint(E, s1, b, 0.009, W), RoadPoint(E, s0, b, 0.009, W));
				}
			}
	}
	// junction patches cover overlapping road ends
	for (const Node& Nd : W.nodes)
	{
		if (Nd.edges.size() < 3) continue;
		double r = 0;
		for (int e2 : Nd.edges) r = std::max(r, W.edges[e2].halfW);
		double z = W.Terrain(Nd.x, Nd.y) + 0.007;
		if (Nd.city) Asph.Quad(ToUE(Nd.x - r, Nd.y - r, z), ToUE(Nd.x + r, Nd.y - r, z), ToUE(Nd.x + r, Nd.y + r, z), ToUE(Nd.x - r, Nd.y + r, z));
		else if (W.cambodia)
		{
			bool paved = false;
			for (int e2 : Nd.edges) if (W.edges[e2].kind == Edge::National) paved = true;
			const int ni = (int)(&Nd - W.nodes.data());
			(paved ? Asph : Later).Disk(ToUE(Nd.x, Nd.y, z + W.nodeEmb[(size_t)ni] - 0.07), 1200, 1200, 0, 32, White);
		}
		else Asph.Disk(ToUE(Nd.x, Nd.y, z), 1200, 1200, 0, 32, White); // 12 m apron, same as the physics
	}
	// city blocks: plots (concrete) or parks (grass)
	{
		const int N = 6; const double Bk = 2 * W.cityHalf / (N - 1);
		auto hwCol = [&](int i) { return i == N / 2 ? 7.0 : 5.7; };
		for (int i = 0; i + 1 < N; ++i)
			for (int j = 0; j + 1 < N; ++j)
			{
				double x0 = -W.cityHalf + i * Bk + hwCol(i) + 3.0, x1 = -W.cityHalf + (i + 1) * Bk - hwCol(i + 1) - 3.0;
				double y0 = -W.cityHalf + j * Bk + hwCol(j) + 3.0, y1 = -W.cityHalf + (j + 1) * Bk - hwCol(j + 1) - 3.0;
				bool built = false;
				for (const Obstacle& o : W.obstacles)
					if (o.kind == Obstacle::Building && o.c.x > x0 && o.c.x < x1 && o.c.y > y0 && o.c.y < y1) { built = true; break; }
				FMeshBuf& Tgt = built ? Plot : Park;
				Tgt.Quad(ToUE(x0, y0, 0.029), ToUE(x1, y0, 0.029), ToUE(x1, y1, 0.029), ToUE(x0, y1, 0.029));
			}
	}
	Asph.Commit(Roads, 0, AsphaltMat, true);
	Dirt.Commit(Roads, 6, M.Make(this, FLinearColor(0.20f, 0.15f, 0.10f), 0.95f, 1.0f), true);
	Side.Commit(Roads, 1, Concrete, true);
	Curb.Commit(Roads, 2, CurbM, true);
	Shoulder.Commit(Roads, 3, GravelM, true);
	Plot.Commit(Roads, 4, Concrete, true);
	Park.Commit(Roads, 5, GrassM, true);
	Mark.Commit(Details, 0, MarkMat, false);
	Later.Commit(Roads, 7, LaterM, true);
	Village.Commit(Roads, 8, Concrete, true);
	Slope.Commit(Roads, 9, SlopeM, true);

	// ---------------- road features
	{
		FMeshBuf Man, Hole, Bump, Mud, Rocks, Wood, Steel, Spill, Water, Panels;
		for (const Feature& f : W.features)
		{
			Ground g = W.GroundAt(f.x, f.y);
			if (f.type == Feature::Manhole) Man.Disk(ToUE(f.x, f.y, g.z + 0.011), f.rx * 100, f.rx * 100, 0, 16, White);
			else if (f.type == Feature::Rock) Rocks.Box(ToUE(f.x, f.y, g.z - f.depth * 0.5), FVector(f.rx * 100, f.rx * 90, f.depth * 60), std::fmod(f.x * 57.0, 90.0), White);
			else if (f.type == Feature::MudPatch) Mud.Disk(ToUE(f.x, f.y, g.z - f.depth + 0.012), f.rx * 100, f.ry * 100, YawUE(f.yaw), 18, White);
			else if (f.type == Feature::Pothole) Hole.Disk(ToUE(f.x, f.y, g.z - f.depth + 0.010), f.rx * 100, f.ry * 100, YawUE(f.yaw), 12, White);
			else if (f.type == Feature::LateriteSpill) Spill.Disk(ToUE(f.x, f.y, g.z + 0.012), f.rx * 100, f.ry * 100, YawUE(f.yaw), 18, White);
			else if (f.type == Feature::Rail || f.type == Feature::Planks) AddRailOrPlanks(W, f, Steel, Wood, Water, Panels);
			else if (f.type == Feature::SpeedBump)
			{
				const int n = 8;
				for (int i = 0; i < n; ++i)
				{
					double u0 = -1 + 2.0 * i / n, u1 = -1 + 2.0 * (i + 1) / n;
					auto P = [&](double u, double v)
					{
						double lx = u * f.rx, ly = v * f.ry;
						double x = f.x + lx * std::cos(f.yaw) - ly * std::sin(f.yaw), y = f.y + lx * std::sin(f.yaw) + ly * std::cos(f.yaw);
						double c2 = std::cos(kPi / 2 * u); return ToUE(x, y, W.Terrain(x, y) + f.depth * c2 * c2 + 0.006);
					};
					Bump.Quad(P(u0, -1), P(u1, -1), P(u1, 1), P(u0, 1));
				}
			}
		}
		Man.Commit(Details, 1, ManholeM, false);
		Hole.Commit(Details, 2, HoleM, false);
		Mud.Commit(Details, 4, M.Make(this, FLinearColor(0.07f, 0.05f, 0.03f), 0.15f, 0.6f), false);
		Rocks.Commit(Details, 5, M.Make(this, FLinearColor(0.28f, 0.27f, 0.25f), 0.85f, 0.9f), false);
		Bump.Commit(Details, 3, BumpM, false);
		Wood.Commit(Details, 6, WoodM, false);
		Steel.Commit(Details, 7, SteelM, false);
		Spill.Commit(Details, 8, LaterM, false);
		Water.Commit(Details, 9, WaterM, false);
		Panels.Commit(Details, 10, Concrete, false); // rail crossing panels
	}

	// ---------------- buildings
	{
		FMeshBuf Plaster, Brick;
		static const FLinearColor Tint[8] = { { 1.0f, 0.97f, 0.92f }, { 0.85f, 0.8f, 0.75f }, { 0.95f, 0.95f, 1.0f }, { 0.9f, 0.85f, 0.8f },
			{ 1.0f, 0.95f, 0.85f }, { 0.8f, 0.82f, 0.85f }, { 1.0f, 1.0f, 1.0f }, { 0.92f, 0.88f, 0.8f } };
		for (const Obstacle& o : W.obstacles)
			if (o.kind == Obstacle::Building)
				((o.color % 3 == 0) ? Brick : Plaster).Box(ToUE(o.c), FVector(o.h.x * 100, o.h.y * 100, o.h.z * 100), YawUE(o.yaw), Tint[o.color % 8]);
		Plaster.Commit(Buildings, 0, BuildingPlaster, true);
		Brick.Commit(Buildings, 1, BuildingBrick, true);
	}

	// ---------------- trees, poles, guardrails, parked cars (instanced)
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sph = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	// Scanned Poly Haven tree and Jersey barrier (Nanite), with simple fallbacks if not imported
	UStaticMesh* TreeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Assets/Models/island_tree_01/island_tree_01_1k/StaticMeshes/island_tree_01_1k.island_tree_01_1k"));
	UStaticMesh* BarrierMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Assets/Models/concrete_road_barrier/concrete_road_barrier_1k/StaticMeshes/concrete_road_barrier_1k.concrete_road_barrier_1k"));
	// Imported (glTF) materials are not flagged for instancing, so these are placed as separate
	// components; Nanite keeps that cheap.
	auto Place = [&](UStaticMesh* Mesh, const FTransform& Xf, bool bCollide)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(RootComponent);
		C->SetWorldTransform(Xf);
		C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		C->RegisterComponent();
		AddInstanceComponent(C);
	};
	const bool Trees = TreeMesh != nullptr, Barriers = BarrierMesh != nullptr;
	UMaterialInterface* LeafMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sim/M_Leaves.M_Leaves"));
	const int32 LeafSlot = TreeMesh ? TreeMesh->GetMaterialIndex(TEXT("island_tree_01_leaves")) : INDEX_NONE;
	UInstancedStaticMeshComponent* Trunks = Trees ? nullptr : NewISM(TEXT("Trunks"), Cyl, M.Make(this, FLinearColor(0.09f, 0.06f, 0.035f), 0.95f, 0.6f));
	UInstancedStaticMeshComponent* Leaves = Trees ? nullptr : NewISM(TEXT("Leaves"), Sph, M.Make(this, FLinearColor(0.04f, 0.1f, 0.025f), 0.9f, 0.8f));
	UInstancedStaticMeshComponent* Poles = NewISM(TEXT("Poles"), Cyl, M.Make(this, FLinearColor(0.25f, 0.26f, 0.27f), 0.5f, 0.1f, 0.8f));
	UInstancedStaticMeshComponent* Trunks2 = NewISM(TEXT("PalmTrunks"), Cyl, M.Make(this, FLinearColor(0.12f, 0.1f, 0.08f), 0.95f, 0.8f));
	UInstancedStaticMeshComponent* Crowns = NewISM(TEXT("PalmCrowns"), Sph, M.Make(this, FLinearColor(0.07f, 0.2f, 0.04f), 0.85f, 0.9f));
	Trunks2->SetCollisionEnabled(ECollisionEnabled::NoCollision); Crowns->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UInstancedStaticMeshComponent* Lamps = NewISM(TEXT("Lamps"), Cube, M.Make(this, FLinearColor(0.9f, 0.9f, 0.8f), 0.3f, 0.0f));
	UInstancedStaticMeshComponent* Rails = NewISM(TEXT("Rails"), Cube, M.Make(this, FLinearColor(0.55f, 0.56f, 0.58f), 0.35f, 0.15f, 0.9f));
	UInstancedStaticMeshComponent* Posts = NewISM(TEXT("Posts"), Cube, M.Make(this, FLinearColor(0.4f, 0.4f, 0.42f), 0.5f, 0.2f, 0.8f));
	// Parked cars: one instanced component per (shape, material); paint per colour
	UStaticMesh* CarMeshes[3] = { Cube, Cyl, Sph };
	UMaterialInterface* CarMats[MAT_Count] = { nullptr,
		M.Make(this, FLinearColor(0.015f, 0.02f, 0.025f), 0.04f, 0.0f, 0.2f),
		M.Make(this, FLinearColor(0.012f, 0.012f, 0.012f), 0.85f, 0.25f),
		M.Make(this, FLinearColor(0.6f, 0.6f, 0.62f), 0.3f, 0.05f, 1.0f),
		M.Make(this, FLinearColor(0.02f, 0.02f, 0.02f), 0.6f, 0.2f),
		M.Make(this, FLinearColor(0.95f, 0.95f, 0.9f), 0.05f, 0.0f),
		M.Make(this, FLinearColor(0.3f, 0.0f, 0.0f), 0.2f, 0.0f) };
	TMap<int32, UInstancedStaticMeshComponent*> CarISM; // key = mesh * 100 + material (paint: 10 + colour)
	auto CarComp = [&](int Mesh, int Mat, int Color)
	{
		const int key = Mesh * 100 + (Mat == MAT_Paint ? 10 + Color : Mat);
		if (UInstancedStaticMeshComponent** F = CarISM.Find(key)) return *F;
		UMaterialInterface* Mt = Mat == MAT_Paint ? M.Make(this, CarPaint(Color), 0.22f, 0.05f, 0.35f) : CarMats[Mat];
		UInstancedStaticMeshComponent* I = NewISM(*FString::Printf(TEXT("Car_%d"), key), CarMeshes[Mesh], Mt);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CarISM.Add(key, I);
		return I;
	};

	for (const Obstacle& o : W.obstacles)
	{
		const FVector c = ToUE(o.c);
		switch (o.kind)
		{
		case Obstacle::Tree:
		{
			const double r = o.h.x * 200, hgt = o.h.z * 200;
			if (Trees)
			{
				// Bigger trunk radius -> bigger tree (the scanned tree is ~5 m tall)
				const double sc = 1.1 + (o.h.x - 0.15) / 0.15 * 0.9;
				const double yaw = std::fmod(std::fabs(o.c.x * 37.0 + o.c.y * 11.0), 360.0);
				Place(TreeMesh, FTransform(FRotator(0, yaw, 0), c - FVector(0, 0, o.h.z * 100), FVector(sc)), false);
				// Leaves: our masked cut-out material (the glTF's own leaf map had no transparency)
				if (LeafMat && LeafSlot != INDEX_NONE)
					if (UStaticMeshComponent* Last = Cast<UStaticMeshComponent>(GetInstanceComponents().Last())) Last->SetMaterial(LeafSlot, LeafMat);
				break;
			}
			Trunks->AddInstance(FTransform(FRotator::ZeroRotator, c, FVector(r / 100, r / 100, hgt / 100)));
			const double crown = 280 + r * 4;
			Leaves->AddInstance(FTransform(FRotator::ZeroRotator, c + FVector(0, 0, hgt / 2 + crown * 0.3), FVector(crown / 100, crown / 100, crown * 1.2 / 100)));
			break;
		}
		case Obstacle::Pole:
			Poles->AddInstance(FTransform(FRotator::ZeroRotator, c, FVector(0.24, 0.24, o.h.z * 2)));
			Lamps->AddInstance(FTransform(FRotator::ZeroRotator, c + FVector(0, 0, o.h.z * 100), FVector(0.6, 0.25, 0.15)));
			break;
		case Obstacle::Guardrail:
		{
			const FRotator R(0, YawUE(o.yaw), 0);
			if (Barriers)
			{
				// Jersey barriers (1.55 m each) along this piece, standing on the ground
				const FVector dir = FQuat(R).GetForwardVector();
				const int nb = FMath::Max(1, (int)std::round(o.h.x * 2 / 1.55));
				for (int k = 0; k < nb; ++k)
				{
					const double off = (k + 0.5) * (o.h.x * 200 / nb) - o.h.x * 100;
					Place(BarrierMesh, FTransform(R, c + dir * off - FVector(0, 0, o.h.z * 100), FVector(1.0)), true);
				}
				break;
			}
			Rails->AddInstance(FTransform(R, c + FVector(0, 0, 18), FVector(o.h.x * 2, 0.04, 0.32)));
			Posts->AddInstance(FTransform(R, c + FVector(0, 0, -5), FVector(0.1, 0.1, 0.8)));
			break;
		}
		case Obstacle::ParkedMoto:
		{
			// parked motorbike: wheels, body, seat
			const FRotator R(0, YawUE(o.yaw), 0); const FQuat Q(R);
			const FVector base = c - FVector(0, 0, o.h.z * 100);
			for (int k = -1; k <= 1; k += 2) CarComp(CM_Cyl, MAT_Tyre, 0)->AddInstance(FTransform(FRotator(FQuat(R) * FQuat(FRotator(0, 0, 90))), base + Q.RotateVector(FVector(k * 62, 0, 27)), FVector(0.54, 0.54, 0.1)));
			CarComp(CM_Cube, MAT_Paint, o.color % 8)->AddInstance(FTransform(R, base + FVector(0, 0, 55), FVector(1.15, 0.3, 0.35)));
			CarComp(CM_Cube, MAT_Black, 0)->AddInstance(FTransform(R, base + Q.RotateVector(FVector(-15, 0, 78)), FVector(0.6, 0.26, 0.08)));
			break;
		}
		case Obstacle::Cart:
		{
			const FRotator R(0, YawUE(o.yaw), 0);
			CarComp(CM_Cube, MAT_Alu, 0)->AddInstance(FTransform(R, c - FVector(0, 0, 20), FVector(o.h.x * 2, o.h.y * 2, 0.9)));
			CarComp(CM_Cube, MAT_Paint, (o.color + 3) % 8)->AddInstance(FTransform(R, c + FVector(0, 0, 110), FVector(o.h.x * 2.4, o.h.y * 2.6, 0.04))); // sunshade
			break;
		}
		case Obstacle::Palm:
		{
			// sugar palm: tall thin trunk and a round crown of fronds
			Trunks2->AddInstance(FTransform(FRotator::ZeroRotator, c, FVector(0.28, 0.28, o.h.z * 2)));
			// crown: a ball of fronds plus drooping fronds around it
			Crowns->AddInstance(FTransform(FRotator::ZeroRotator, c + FVector(0, 0, o.h.z * 100 + 40), FVector(2.4, 2.4, 2.0)));
			for (int k = 0; k < 7; ++k)
			{
				const double a = k * 51.4 + std::fmod(o.c.x * 13.0, 50.0);
				const FVector dir = FRotator(0, a, 0).Vector();
				Crowns->AddInstance(FTransform(FRotator(-25, a, 0), c + FVector(0, 0, o.h.z * 100 + 20) + dir * 150, FVector(3.0, 0.9, 0.35)));
			}
			break;
		}
		case Obstacle::ParkedCar:
		{
			const FRotator R(0, YawUE(o.yaw), 0);
			const FQuat Q(R);
			const FVector base = c - FVector(0, 0, o.h.z * 100);
			for (const FCarPart& P : kCar)
				CarComp(P.Mesh, P.Mat, o.color % 8)->AddInstance(FTransform(FRotator(FQuat(R) * FQuat(P.Rot)), base + Q.RotateVector(P.Loc), P.Size));
			break;
		}
		default: break;
		}
	}

	TempMats.Add(M.Make(this, FLinearColor(0.3f, 0.27f, 0.22f), 0.95f, 1.0f));   // gravel
	TempMats.Add(M.Make(this, FLinearColor(0.005f, 0.005f, 0.006f), 0.04f, 0.2f)); // oil
	TempMats.Add(M.Make(this, FLinearColor(0.55f, 0.45f, 0.3f), 0.95f, 0.8f));    // sand
	TempMats.Add(M.Make(this, FLinearColor(0.8f, 0.8f, 0.78f), 0.05f, 0.2f));     // wet paint
	TempMats.Add(HoleM);
	TempMats.Add(M.Make(this, FLinearColor(0.07f, 0.05f, 0.03f), 0.15f, 0.6f));  // mud
	TempMats.Add(M.Make(this, FLinearColor(0.28f, 0.27f, 0.25f), 0.85f, 0.9f));  // rock
	TempMats.Add(M.Make(this, FLinearColor(0.55f, 0.6f, 0.65f), 0.02f, 0.05f));  // black ice: glassy sheen
	TempMats.Add(M.Make(this, FLinearColor(0.45f, 0.2f, 0.04f), 0.5f, 1.0f));    // fallen leaves
	TempMats.Add(WaterM);                                                          // 9 flood water
	TempMats.Add(LaterM);                                                          // 10 laterite spill / washboard
	TempMats.Add(SteelM);                                                          // 11 rails
	TempMats.Add(WoodM);                                                           // 12 planks
	TempMats.Add(M.MakeTex(this, TEXT("concrete_pavement"), 2.5f, FLinearColor(0.95f, 0.95f, 0.95f))); // 13 rail panels
}

void AWorldView::BuildTempFeatures(const World& W)
{
	Temp->ClearAllMeshSections();
	FMeshBuf B[14];
	for (const Feature& f : W.features)
	{
		if (!f.temp) continue;
		Ground g = W.GroundAt(f.x, f.y);
		if (f.type == Feature::Flood) { B[9].Disk(ToUE(f.x, f.y, g.z + g.water + 0.005), f.rx * 100, f.ry * 100, YawUE(f.yaw), 28, White); continue; }
		if (f.type == Feature::LateriteSpill || f.type == Feature::Washboard) { B[10].Disk(ToUE(f.x, f.y, g.z + 0.012), f.rx * 100, f.ry * 100, YawUE(f.yaw), 20, White); continue; }
		if (f.type == Feature::Rail || f.type == Feature::Planks) { AddRailOrPlanks(W, f, B[11], B[12], B[9], B[13]); continue; }
		int k = f.type == Feature::Gravel ? 0 : f.type == Feature::Oil ? 1 : f.type == Feature::Sand ? 2 : f.type == Feature::WetPaint ? 3
		      : f.type == Feature::MudPatch ? 5 : f.type == Feature::Rock ? 6 : f.type == Feature::Ice ? 7 : f.type == Feature::Leaves ? 8 : 4;
		if (k == 6) { B[6].Box(ToUE(f.x, f.y, g.z - f.depth * 0.5), FVector(f.rx * 100, f.rx * 90, f.depth * 60), 20, White); continue; }
		double z = (k == 4 ? g.z - f.depth : g.z) + 0.012;
		B[k].Disk(ToUE(f.x, f.y, z), f.rx * 100, f.ry * 100, YawUE(f.yaw), 20, White);
	}
	for (int k = 0; k < 14; ++k) B[k].Commit(Temp, k, TempMats[k], false);
}
