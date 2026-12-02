#include "MotoBike.h"
#include "Core/Moto.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"

using namespace moto;

namespace
{
/** Frame coordinates (m, y = left) -> actor-local Unreal coordinates (cm, Y = right). */
FVector L(double x, double y, double z) { return FVector(x * 100.0, -y * 100.0, z * 100.0); }
FVector L(const V3& p) { return L(p.x, p.y, p.z); }
}

AMotoBike::AMotoBike()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

UStaticMeshComponent* AMotoBike::Part(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& LocCm, const FVector& SizeM, const FRotator& Rot, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(Parent);
	C->SetRelativeLocation(LocCm);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(SizeM);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMaterial(0, Mat);
	C->RegisterComponent();
	return C;
}

UStaticMeshComponent* AMotoBike::Tube(USceneComponent* Parent, const FVector& A, const FVector& B, double DiaM, UMaterialInterface* Mat)
{
	const FVector d = B - A;
	return Part(Parent, Cyl, (A + B) / 2, FVector(DiaM, DiaM, d.Size() / 100.0), FRotationMatrix::MakeFromZ(d.GetSafeNormal()).Rotator(), Mat);
}

UProceduralMeshComponent* AMotoBike::Tyre(USceneComponent* Parent, double R, double Crown, UMaterialInterface* Mat)
{
	// Torus around the local Y axis (the axle): major radius R - crown, tube radius = crown
	UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
	PM->SetupAttachment(Parent);
	PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PM->RegisterComponent();
	const int NU = 48, NV = 16;
	const double Rm = (R - Crown) * 100.0, r = Crown * 100.0;
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	for (int i = 0; i <= NU; ++i)
		for (int j = 0; j <= NV; ++j)
		{
			const double u = 2 * kPi * i / NU, v = 2 * kPi * j / NV;
			const FVector n(std::cos(v) * std::cos(u), std::sin(v), std::cos(v) * std::sin(u));
			V.Add(FVector((Rm + r * std::cos(v)) * std::cos(u), r * std::sin(v), (Rm + r * std::cos(v)) * std::sin(u)));
			N.Add(n); UV.Add(FVector2D((double)i / NU * 8, (double)j / NV)); C.Add(FLinearColor::White);
			Tg.Add(FProcMeshTangent(FVector(-std::sin(u), 0, std::cos(u)), false));
		}
	for (int i = 0; i < NU; ++i)
		for (int j = 0; j < NV; ++j)
		{
			const int a = i * (NV + 1) + j, b = (i + 1) * (NV + 1) + j;
			T.Append({ a, a + 1, b, b, a + 1, b + 1 });
		}
	PM->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
	PM->SetMaterial(0, Mat);
	return PM;
}

void AMotoBike::BuildWheel(USceneComponent* Spin, double R, double Crown, bool bFront, bool bWire)
{
	Tyre(Spin, R, Crown, MRubber);
	const double rim = R - 1.35 * Crown;           // rim radius from the tyre size (17" sport, 12" scooter, 21" adventure)
	const double w = Crown * (bFront ? 1.3 : 1.4);  // rim width
	UMaterialInterface* RimMat = bWire ? MChrome : MDark;
	for (int s = -1; s <= 1; s += 2) Tyre(Spin, rim + 0.012, 0.014, RimMat)->SetRelativeLocation(FVector(0, s * w * 40.0, 0)); // rim flanges
	Part(Spin, Cyl, FVector::ZeroVector, FVector(rim * 2 - 0.01, rim * 2 - 0.01, w * 0.7), FRotator(0, 0, 90), MDark)->SetVisibility(!bWire); // rim well (cast)
	Part(Spin, Cyl, FVector::ZeroVector, FVector(0.09, 0.09, w + 0.04), FRotator(0, 0, 90), MAlu);           // hub
	if (bWire)
	{
		for (int k = 0; k < 28; ++k)
		{
			const double a = 2 * kPi * k / 28, a2 = a + 0.35;
			const double side = (k % 2 ? 1 : -1) * 3.0;
			Tube(Spin, FVector(std::cos(a) * 4.5, side, std::sin(a) * 4.5), FVector(std::cos(a2) * rim * 97, 0, std::sin(a2) * rim * 97), 0.0045, MChrome);
		}
	}
	else
	{
		for (int k = 0; k < 5; ++k)
		{
			const double a = 2 * kPi * k / 5;
			const FVector dir(std::cos(a), 0, std::sin(a));
			Part(Spin, Cube, dir * rim * 52, FVector(rim * 0.9, 0.025, 0.035), FRotationMatrix::MakeFromX(dir).Rotator(), MAlu); // cast spokes
		}
	}
	const double discF = FMath::Min(0.32, rim * 1.45), discR = FMath::Min(0.24, rim * 1.1);
	if (bFront)
	{
		for (int s = -1; s <= 1; s += 2)
			if (s < 0 || ForkHalf > 0.09) Part(Spin, Cyl, FVector(0, s * (ForkHalf * 100 - 3), 0), FVector(discF, discF, 0.006), FRotator(0, 0, 90), MDisc);
	}
	else if (!bSingleSidedSwing)
	{
		Part(Spin, Cyl, FVector(0, SwingHalf * 100 - 3.5, 0), FVector(discR, discR, 0.006), FRotator(0, 0, 90), MDisc);   // disc (right side)
		Part(Spin, Cyl, FVector(0, -(SwingHalf * 100 - 3.5), 0), FVector(discR * 0.95, discR * 0.95, 0.012), FRotator(0, 0, 90), MDark); // sprocket (left)
	}
}

void AMotoBike::Init(const FSimMaterials& M, const MotoParams& P, const FString& Type, const FString& Label)
{
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Sph = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const bool bScooter = Type == TEXT("scooter"), bCommuter = Type == TEXT("commuter125"), bCruiser = Type == TEXT("cruiser"), bAdv = Type == TEXT("adventure");
	const bool bSport = !bScooter && !bCommuter && !bCruiser && !bAdv;

	const FLinearColor PaintC = bScooter ? FLinearColor(0.30f, 0.62f, 0.52f) : bCommuter ? FLinearColor(0.02f, 0.07f, 0.32f)
		: bCruiser ? FLinearColor(0.10f, 0.005f, 0.012f) : bAdv ? FLinearColor(0.78f, 0.78f, 0.75f) : FLinearColor(0.45f, 0.015f, 0.01f);
	MPaint = M.Make(this, PaintC, bCruiser ? 0.1f : 0.18f, 0.02f, 0.35f);
	MDark = M.Make(this, FLinearColor(0.025f, 0.025f, 0.028f), 0.45f, 0.05f, 0.6f);
	MAlu = M.Make(this, FLinearColor(0.55f, 0.55f, 0.57f), 0.3f, 0.03f, 1.0f);
	MChrome = M.Make(this, FLinearColor(0.85f, 0.85f, 0.85f), 0.08f, 0.0f, 1.0f);
	MRubber = M.Make(this, FLinearColor(0.012f, 0.012f, 0.012f), 0.8f, 0.25f);
	MDisc = M.Make(this, FLinearColor(0.6f, 0.6f, 0.62f), 0.25f, 0.15f, 1.0f);
	UMaterialInterface* Seat = M.Make(this, FLinearColor(0.012f, 0.012f, 0.012f), 0.6f, 0.4f);
	UMaterialInterface* Lamp = M.Make(this, FLinearColor(0.95f, 0.95f, 0.9f), 0.05f, 0.0f);
	UMaterialInterface* Red = M.Make(this, FLinearColor(0.7f, 0.0f, 0.0f), 0.1f, 0.0f);
	UMaterialInterface* Glass = M.Make(this, FLinearColor(0.02f, 0.02f, 0.025f), 0.05f, 0.0f);
	UMaterialInterface* Plate = M.Make(this, FLinearColor(0.9f, 0.85f, 0.2f), 0.4f, 0.1f);
	UMaterialInterface* Sensor = M.Make(this, FLinearColor(0.02f, 0.5f, 0.1f), 0.4f, 0.0f);
	UMaterialInterface* Accent = M.Make(this, bAdv ? FLinearColor(0.65f, 0.16f, 0.0f) : FLinearColor(0.03f, 0.03f, 0.035f), 0.3f, 0.05f);
	UMaterialInterface* Suit = M.Make(this, bCruiser ? FLinearColor(0.06f, 0.035f, 0.02f) : FLinearColor(0.03f, 0.03f, 0.035f), 0.55f, 0.3f);
	UMaterialInterface* SuitAccent = bCruiser ? Suit : M.Make(this, bSport ? FLinearColor(0.5f, 0.02f, 0.01f) : FLinearColor(0.12f, 0.12f, 0.13f), 0.4f, 0.2f);
	UMaterialInterface* Helmet = M.Make(this, bCruiser ? FLinearColor(0.02f, 0.02f, 0.02f) : FLinearColor(0.8f, 0.8f, 0.82f), 0.12f, 0.0f, 0.3f);
	UMaterialInterface* Jeans = M.Make(this, FLinearColor(0.03f, 0.05f, 0.12f), 0.7f, 0.4f);
	UMaterialInterface* Legs = (bScooter || bCommuter || bCruiser) ? Jeans : Suit;

	// ---------------------------------------------------------------- geometry from the simulated bike
	const double wb = P.wheelbase, sx = wb / 1.40;
	const double headZ = bScooter ? 0.86 : bCommuter ? 0.92 : bCruiser ? 0.92 : bAdv ? 1.10 : 0.95;
	// the steering axis passes through the ground point wheelbase + trail ahead of the rear contact
	HeadM = FVector(wb + P.trail - std::tan(P.caster) * headZ, 0, headZ);
	PivotM = bScooter ? FVector(wb * 0.45, 0, 0.30) : FVector(wb * (bCruiser ? 0.38 : 0.40), 0, P.Rr + 0.09);
	SwingHalf = bScooter ? 0.10 : bCommuter ? 0.10 : bCruiser ? 0.13 : 0.12;
	SwingDia = bScooter ? 0.17 : bCommuter ? 0.04 : bCruiser ? 0.05 : 0.06;
	bSingleSidedSwing = bScooter;
	ForkHalf = bScooter ? 0.075 : bCommuter ? 0.085 : bCruiser ? 0.12 : 0.105;
	ForkDia = bScooter ? 0.035 : bCommuter ? 0.035 : bCruiser ? 0.055 : 0.05;
	const double seatZ = bScooter ? 0.78 : bCommuter ? 0.80 : bCruiser ? 0.68 : bAdv ? 0.88 : 0.84;
	const double torsoLean = Rad(bScooter ? 3.0 : bCommuter ? 12.0 : bCruiser ? -6.0 : bAdv ? 8.0 : 40.0);
	// handlebar grips relative to the top of the steering head (frame metres): back, up, half width
	const double gripDx = bSport ? 0.0 : bCruiser ? -0.25 : -0.10;
	const double gripDz = bSport ? 0.02 : bCruiser ? 0.22 : bAdv ? 0.20 : bScooter ? 0.18 : 0.16;
	const double gripHalf = bSport ? 0.33 : (bCruiser || bAdv) ? 0.42 : bScooter ? 0.33 : 0.36;
	const FVector peg = bScooter ? FVector(0.78 * sx, 0.15, 0.30) : bCommuter ? FVector(0.60 * sx, 0.21, 0.30)
		: bCruiser ? FVector(wb * 0.72, 0.30, 0.33) : bAdv ? FVector(0.55 * sx, 0.22, 0.38) : FVector(0.46, 0.23, 0.33);
	auto F = [&](double x, double y, double z) { return L(x, y, z); };
	auto FT = [&](const FVector& a, const FVector& b, double d, UMaterialInterface* Mt) { return Tube(Root, L(a.X, a.Y, a.Z), L(b.X, b.Y, b.Z), d, Mt); };
	// Mudguard as an arc of thin plates around a wheel (angles from forward, counter-clockwise towards up)
	auto Fender = [&](USceneComponent* Hub, double R, double a0, double a1, double Wd, UMaterialInterface* Mt)
	{
		const int n = 7;
		for (int k = 0; k < n; ++k)
		{
			const double a = Rad(a0 + (a1 - a0) * (k + 0.5) / n), seg = R * Rad(a1 - a0) / n * 1.08;
			const FVector pos(std::cos(a) * R * 100, 0, std::sin(a) * R * 100), tan(-std::sin(a), 0, std::cos(a));
			Part(Hub, Cube, pos, FVector(seg, Wd, 0.008), FRotationMatrix::MakeFromXZ(tan, pos.GetSafeNormal()).Rotator(), Mt);
		}
	};
	// Handlebar: two risers from the clamp to the grips, a cross bar, grips, levers and mirrors (all steer)
	BarsRoot = NewObject<USceneComponent>(this); BarsRoot->SetupAttachment(Root); BarsRoot->RegisterComponent();
	auto Bars = [&](UMaterialInterface* BarMat, double Dia)
	{
		Part(BarsRoot, Cube, FVector(0, 0, 0), FVector(0.10, ForkHalf * 2 + 0.06, 0.04), FRotator::ZeroRotator, MAlu); // top clamp
		const FVector gripC(gripDx * 100, 0, gripDz * 100);
		for (int s = -1; s <= 1; s += 2)
		{
			const FVector riser(0, s * 9.0, 4), mid(gripDx * 60, s * gripHalf * 55, gripDz * 100), grip(gripDx * 100, s * gripHalf * 100, gripDz * 100);
			if (bSport) Tube(BarsRoot, FVector(0, s * ForkHalf * 100, 0), grip, Dia, BarMat);   // clip-on
			else { Tube(BarsRoot, riser, mid, Dia, BarMat); Tube(BarsRoot, mid, grip - FVector(0, s * 6, 0), Dia, BarMat); }
			Tube(BarsRoot, grip - FVector(0, s * 6, 0), grip + FVector(0, s * 6, 0), 0.034, MRubber);      // grip
			Tube(BarsRoot, grip + FVector(4, -s * 4, 1), grip + FVector(8, s * 6, 0), 0.012, MAlu);       // lever
			Tube(BarsRoot, grip + FVector(0, -s * 7, 2), grip + FVector(-2, -s * 4, 22), 0.01, MDark);   // mirror stalk
			Part(BarsRoot, Sph, grip + FVector(-2, -s * 4, 24), FVector(0.03, 0.13, 0.07), FRotator::ZeroRotator, MDark); // mirror
			if (bAdv) Part(BarsRoot, Sph, grip + FVector(9, 0, 0), FVector(0.08, 0.12, 0.10), FRotator::ZeroRotator, Accent); // hand guard
		}
		if (!bSport) Tube(BarsRoot, FVector(gripDx * 60, -gripHalf * 50, gripDz * 100), FVector(gripDx * 60, gripHalf * 50, gripDz * 100), Dia, BarMat);
		(void)gripC;
	};

	// ---------------------------------------------------------------- per type bodywork
	const FVector H = HeadM, Pv = PivotM;
	if (bSport)
	{
		for (int s = -1; s <= 1; s += 2)
		{
			const FVector head(H.X, s * 0.07, H.Z - 0.03), pivot(Pv.X, s * 0.13, Pv.Z + 0.02), upper(Pv.X + 0.06, s * 0.13, 0.76), sub(0.02, s * 0.09, 0.83);
			FT(head, upper, 0.032, MPaint); FT(head, pivot, 0.032, MPaint); FT(upper, pivot, 0.028, MPaint);
			FT(upper, sub, 0.026, MDark); FT(pivot, sub, 0.022, MDark);
		}
		Part(Root, Cube, F(0.74, 0, 0.40), FVector(0.38, 0.36, 0.30), FRotator::ZeroRotator, MDark);
		Part(Root, Cube, F(0.88, 0, 0.62), FVector(0.24, 0.30, 0.18), FRotator(-30, 0, 0), MAlu);
		for (int s = -1; s <= 1; s += 2) Part(Root, Cyl, F(0.70, s * 0.19, 0.38), FVector(0.26, 0.26, 0.04), FRotator(0, 0, 90), MAlu);
		Part(Root, Cube, F(H.X - 0.06, 0, 0.62), FVector(0.05, 0.40, 0.30), FRotator(-20, 0, 0), MDark);     // radiator
		Part(Root, Sph, F(0.88, 0, 0.92), FVector(0.58, 0.40, 0.30), FRotator(-8, 0, 0), MPaint);              // tank
		Part(Root, Sph, F(0.42, 0, 0.87), FVector(0.55, 0.27, 0.12), FRotator(3, 0, 0), Seat);                 // seat
		Part(Root, Sph, F(0.06, 0, 0.88), FVector(0.48, 0.19, 0.15), FRotator(10, 0, 0), MPaint);              // tail
		Part(Root, Cube, F(-0.17, 0, 0.88), FVector(0.03, 0.12, 0.05), FRotator::ZeroRotator, Red);
		Part(Root, Cube, F(-0.25, 0, 0.62), FVector(0.015, 0.18, 0.13), FRotator(20, 0, 0), Plate);
		FT({ 0.98, -0.04, 0.50 }, { 0.75, -0.12, 0.24 }, 0.045, MChrome);
		FT({ 0.75, -0.12, 0.24 }, { 0.38, -0.20, 0.30 }, 0.05, MChrome);
		FT({ 0.38, -0.21, 0.32 }, { -0.08, -0.21, 0.55 }, 0.12, MChrome);                                   // under-tail style silencer
		Bars(MDark, 0.025);
		Part(BarsRoot, Sph, FVector(20, 0, -10), FVector(0.17, 0.19, 0.16), FRotator::ZeroRotator, Lamp);
		Part(BarsRoot, Cube, FVector(14, 0, 8), FVector(0.03, 0.24, 0.2), FRotator(-25, 0, 0), Glass);
		// fairing sides
		for (int s = -1; s <= 1; s += 2) Part(Root, Sph, F(H.X - 0.12, s * 0.17, 0.66), FVector(0.45, 0.06, 0.38), FRotator(-15, 0, 0), MPaint);
	}
	else if (bCommuter)
	{
		const FVector back(0.55 * sx, 0, 0.80), down(0.80 * sx, 0, 0.26);
		FT(H, back, 0.045, MDark); FT(back, Pv, 0.04, MDark); FT(H, down, 0.035, MDark); FT(down, Pv - FVector(0.05, 0, 0.12), 0.03, MDark);
		for (int s = -1; s <= 1; s += 2) FT({ Pv.X - 0.05, s * 0.10, Pv.Z + 0.25 }, { 0.02, s * 0.08, 0.78 }, 0.022, MDark);
		Part(Root, Cube, F(0.70 * sx, 0, 0.36), FVector(0.30, 0.26, 0.24), FRotator::ZeroRotator, MAlu);    // crankcase
		FT({ 0.76 * sx, 0, 0.44 }, { 0.90 * sx, 0, 0.60 }, 0.14, MAlu);                                     // forward-tilted single cylinder
		for (int k = 0; k < 4; ++k) FT({ (0.79 + k * 0.03) * sx, -0.08, 0.48 + k * 0.035 }, { (0.79 + k * 0.03) * sx, 0.08, 0.48 + k * 0.035 }, 0.02, MDark); // fins
		Part(Root, Sph, F(0.80 * sx, 0, 0.88), FVector(0.46, 0.32, 0.24), FRotator(-6, 0, 0), MPaint);     // tank
		for (int s = -1; s <= 1; s += 2) Part(Root, Cube, F(0.42 * sx, s * 0.14, 0.66), FVector(0.26, 0.02, 0.16), FRotator::ZeroRotator, MPaint); // side covers
		Part(Root, Sph, F(0.36 * sx, 0, 0.82), FVector(0.72, 0.27, 0.10), FRotator(2, 0, 0), Seat);        // long flat seat
		FT({ 0.20, 0.12, 0.84 }, { -0.05, 0.12, 0.84 }, 0.02, MChrome); FT({ 0.20, -0.12, 0.84 }, { -0.05, -0.12, 0.84 }, 0.02, MChrome); // grab rail
		Part(Root, Cube, F(-0.10, 0, 0.80), FVector(0.05, 0.10, 0.05), FRotator::ZeroRotator, Red);
		Part(Root, Cube, F(-0.18, 0, 0.66), FVector(0.015, 0.16, 0.11), FRotator(15, 0, 0), Plate);
		FT({ 0.90 * sx, -0.03, 0.52 }, { 0.70 * sx, -0.10, 0.20 }, 0.035, MChrome);
		FT({ 0.70 * sx, -0.10, 0.20 }, { 0.35 * sx, -0.15, 0.28 }, 0.04, MChrome);
		FT({ 0.36 * sx, -0.16, 0.30 }, { 0.0, -0.16, 0.42 }, 0.085, MDark);
		for (int s = -1; s <= 1; s += 2) FT({ Pv.X - 0.02, s * 0.11, Pv.Z + 0.02 }, { 0.10, s * 0.11, Pv.Z + 0.03 }, 0.06, MPaint); // chain guard / covers
		Bars(MChrome, 0.022);
		Part(BarsRoot, Sph, FVector(16, 0, -12), FVector(0.17, 0.17, 0.17), FRotator::ZeroRotator, MChrome);   // round headlight shell
		Part(BarsRoot, Cyl, FVector(24, 0, -12), FVector(0.15, 0.15, 0.02), FRotator(90, 0, 0), Lamp);
		Part(BarsRoot, Cyl, FVector(2, 0, 12), FVector(0.10, 0.10, 0.05), FRotator(-30, 0, 0), MDark);       // speedo
	}
	else if (bCruiser)
	{
		const FVector back(0.55 * sx, 0, 0.66), rear(0.10, 0, 0.62), low(H.X - 0.20, 0, 0.16);
		FT(H, back, 0.05, MDark); FT(back, rear, 0.04, MDark);
		for (int s = -1; s <= 1; s += 2) { const FVector lo(low.X, s * 0.07, low.Z); FT({ H.X, s * 0.03, H.Z - 0.05 }, lo, 0.035, MDark); FT(lo, { Pv.X, s * 0.10, 0.18 }, 0.035, MDark); }
		Part(Root, Cube, F(0.84 * sx, 0, 0.32), FVector(0.40, 0.24, 0.26), FRotator::ZeroRotator, MAlu);          // crankcase
		FT({ 0.88 * sx, 0, 0.42 }, { 1.03 * sx, 0, 0.66 }, 0.17, MAlu);                                         // V-twin front cylinder
		FT({ 0.80 * sx, 0, 0.42 }, { 0.65 * sx, 0, 0.66 }, 0.17, MAlu);                                         // rear cylinder
		Part(Root, Cube, F(1.05 * sx, 0, 0.69), FVector(0.14, 0.18, 0.08), FRotator(30, 0, 0), MChrome);
		Part(Root, Cube, F(0.63 * sx, 0, 0.69), FVector(0.14, 0.18, 0.08), FRotator(-30, 0, 0), MChrome);
		Part(Root, Cyl, F(0.84 * sx, -0.15, 0.55), FVector(0.24, 0.24, 0.05), FRotator(0, 0, 90), MChrome);   // air filter
		Part(Root, Sph, F(0.85 * sx, 0, 0.82), FVector(0.64, 0.34, 0.24), FRotator(-4, 0, 0), MPaint);          // teardrop tank
		FT({ 1.05 * sx, 0, 0.93 }, { 0.65 * sx, 0, 0.92 }, 0.02, MChrome);                                       // tank strip
		Part(Root, Sph, F(0.50 * sx, 0, 0.70), FVector(0.50, 0.36, 0.12), FRotator(-4, 0, 0), Seat);            // low scooped seat
		Part(Root, Sph, F(0.22 * sx, 0, 0.74), FVector(0.26, 0.24, 0.08), FRotator(6, 0, 0), Seat);             // pillion pad
		Part(Root, Cube, F(-0.30, 0, 0.62), FVector(0.04, 0.12, 0.05), FRotator::ZeroRotator, Red);
		FT({ 1.03 * sx, -0.06, 0.62 }, { 0.82 * sx, -0.18, 0.28 }, 0.05, MChrome);                              // shotgun pipes
		FT({ 0.82 * sx, -0.18, 0.28 }, { -0.20, -0.20, 0.30 }, 0.085, MChrome);
		FT({ 0.64 * sx, -0.08, 0.64 }, { 0.56 * sx, -0.21, 0.42 }, 0.05, MChrome);
		FT({ 0.56 * sx, -0.21, 0.42 }, { -0.20, -0.22, 0.42 }, 0.08, MChrome);
		for (int s = -1; s <= 1; s += 2) Part(Root, Cube, F(peg.X, s * (peg.Y - 0.02), peg.Z - 0.03), FVector(0.22, 0.10, 0.02), FRotator::ZeroRotator, MRubber); // floorboards
		Bars(MChrome, 0.03);
		Part(BarsRoot, Sph, FVector(22, 0, -16), FVector(0.23, 0.23, 0.23), FRotator::ZeroRotator, MChrome);     // big round headlight
		Part(BarsRoot, Cyl, FVector(33, 0, -16), FVector(0.19, 0.19, 0.02), FRotator(90, 0, 0), Lamp);
	}
	else if (bAdv)
	{
		const FVector back(0.60 * sx, 0, 0.88), down(0.95 * sx, 0, 0.30);
		for (int s = -1; s <= 1; s += 2)
		{
			FT({ H.X, s * 0.05, H.Z - 0.05 }, { back.X, s * 0.11, back.Z - 0.08 }, 0.035, MDark);
			FT({ back.X, s * 0.11, back.Z - 0.08 }, { Pv.X, s * 0.12, Pv.Z + 0.02 }, 0.035, MDark);
			FT({ H.X, s * 0.05, H.Z - 0.08 }, { down.X, s * 0.09, down.Z }, 0.03, MDark);
			FT({ Pv.X - 0.04, s * 0.10, Pv.Z + 0.26 }, { 0.0, s * 0.10, 0.86 }, 0.022, MDark);
			FT({ H.X - 0.02, s * 0.26, 0.70 }, { 0.95 * sx, s * 0.26, 0.38 }, 0.025, MDark);                     // crash bars
			Part(Root, Cube, F(0.05 * sx, s * 0.30, 0.64), FVector(0.46, 0.15, 0.36), FRotator::ZeroRotator, MAlu); // panniers
			Part(Root, Sph, F(0.88 * sx, s * 0.16, 0.90), FVector(0.40, 0.12, 0.26), FRotator(-6, 0, 0), Accent); // tank side panels
		}
		Part(Root, Cube, F(0.78 * sx, 0, 0.46), FVector(0.36, 0.36, 0.28), FRotator::ZeroRotator, MDark);        // parallel twin
		Part(Root, Cube, F(0.90 * sx, 0, 0.66), FVector(0.20, 0.36, 0.14), FRotator(-25, 0, 0), MAlu);
		Part(Root, Cube, F(0.80 * sx, 0, 0.26), FVector(0.50, 0.30, 0.02), FRotator(-6, 0, 0), MAlu);            // skid plate
		Part(Root, Sph, F(0.86 * sx, 0, 0.98), FVector(0.56, 0.42, 0.32), FRotator(-8, 0, 0), MPaint);          // tall tank
		Part(Root, Sph, F(0.45 * sx, 0, 0.93), FVector(0.62, 0.28, 0.11), FRotator(3, 0, 0), Seat);
		Part(Root, Cube, F(0.02, 0, 0.92), FVector(0.30, 0.22, 0.02), FRotator::ZeroRotator, MDark);              // rack
		Part(Root, Cube, F(-0.14, 0, 0.88), FVector(0.03, 0.10, 0.05), FRotator::ZeroRotator, Red);
		FT({ 0.96 * sx, -0.05, 0.50 }, { 0.70 * sx, -0.13, 0.36 }, 0.045, MAlu);                                 // high pipe
		FT({ 0.70 * sx, -0.13, 0.36 }, { 0.36 * sx, -0.18, 0.46 }, 0.05, MAlu);
		FT({ 0.36 * sx, -0.19, 0.48 }, { 0.0, -0.19, 0.66 }, 0.11, MAlu);
		Bars(MDark, 0.028);
		for (int s = -1; s <= 1; s += 2) Part(BarsRoot, Sph, FVector(22, s * 6, -8), FVector(0.10, 0.10, 0.08), FRotator::ZeroRotator, Lamp); // twin lights
		Part(BarsRoot, Sph, FVector(15, 0, -6), FVector(0.30, 0.40, 0.26), FRotator(-10, 0, 0), MPaint);         // fairing
		Part(BarsRoot, Cube, FVector(16, 0, 20), FVector(0.02, 0.32, 0.36), FRotator(-28, 0, 0), Glass);         // tall screen
		Part(BarsRoot, Cube, FVector(28, 0, -26), FVector(0.34, 0.16, 0.02), FRotator(18, 0, 0), Accent);        // beak
	}
	else // scooter: step-through body, engine and rear wheel swing together
	{
		Part(Root, Sph, F(H.X - 0.03, 0, 0.58), FVector(0.16, 0.46, 0.72), FRotator(-14, 0, 0), MPaint);       // leg shield
		const double fx0 = 0.62 * sx, fx1 = H.X - 0.10;
		Part(Root, Cube, F((fx0 + fx1) / 2, 0, 0.27), FVector(fx1 - fx0, 0.36, 0.05), FRotator::ZeroRotator, MDark); // floorboard
		Part(Root, Sph, F(0.36 * sx, 0, 0.62), FVector(0.86, 0.40, 0.38), FRotator(4, 0, 0), MPaint);          // rear body
		Part(Root, Sph, F(0.40 * sx, 0, 0.79), FVector(0.62, 0.29, 0.10), FRotator(2, 0, 0), Seat);
		Part(Root, Cube, F(-0.06, 0, 0.68), FVector(0.05, 0.14, 0.05), FRotator::ZeroRotator, Red);
		Part(Root, Cube, F(-0.12, 0, 0.52), FVector(0.015, 0.15, 0.10), FRotator(15, 0, 0), Plate);
		FT({ 0.42 * sx, -0.10, 0.24 }, { 0.10, -0.14, 0.30 }, 0.03, MChrome);                                   // exhaust
		FT({ 0.14, -0.15, 0.30 }, { -0.10, -0.15, 0.38 }, 0.10, MChrome);
		Bars(MDark, 0.022);
		Part(BarsRoot, Sph, FVector(gripDx * 100, 0, gripDz * 100), FVector(0.24, gripHalf * 1.55, 0.16), FRotator::ZeroRotator, MPaint); // headset cowl
		Part(BarsRoot, Sph, FVector(gripDx * 100 + 11, 0, gripDz * 100), FVector(0.07, 0.16, 0.08), FRotator::ZeroRotator, Lamp);
	}
	// footpegs (not on the scooter's floorboard or the cruiser's boards)
	if (!bScooter && !bCruiser)
		for (int s = -1; s <= 1; s += 2) Part(Root, Cyl, F(peg.X, s * peg.Y, peg.Z), FVector(0.03, 0.03, 0.12), FRotator(0, 0, 90), MAlu);
	Part(Root, Cube, L(P.sensor.x, P.sensor.y, P.sensor.z), FVector(0.06, 0.05, 0.025), FRotator::ZeroRotator, Sensor); // the MPU6050 box, where it really is

	// ---------------------------------------------------------------- swingarm, wheels, forks
	if (bSingleSidedSwing) Swingarm.Add(Tube(Root, F(Pv.X, SwingHalf, Pv.Z), F(0, SwingHalf, P.Rr), SwingDia, MDark));
	else for (int s = -1; s <= 1; s += 2) Swingarm.Add(Tube(Root, F(Pv.X, s * SwingHalf, Pv.Z), F(0, s * SwingHalf, P.Rr), SwingDia, bCruiser ? MDark : MAlu));
	const bool bWire = bCruiser || bAdv;
	RearHub = NewObject<USceneComponent>(this); RearHub->SetupAttachment(Root); RearHub->RegisterComponent();
	RearSpin = NewObject<USceneComponent>(this); RearSpin->SetupAttachment(RearHub); RearSpin->RegisterComponent();
	BuildWheel(RearSpin, P.Rr, P.crownR, false, bWire);
	FrontHub = NewObject<USceneComponent>(this); FrontHub->SetupAttachment(Root); FrontHub->RegisterComponent();
	FrontSpin = NewObject<USceneComponent>(this); FrontSpin->SetupAttachment(FrontHub); FrontSpin->RegisterComponent();
	BuildWheel(FrontSpin, P.Rf, P.crownF, true, bWire);
	// mudguards
	if (bCruiser) { Fender(FrontHub, P.Rf + 0.04, 15, 150, 0.17, MPaint); Fender(RearHub, P.Rr + 0.05, 55, 200, 0.26, MPaint); }
	else if (bScooter) { Fender(FrontHub, P.Rf + 0.04, 20, 140, 0.14, MPaint); Fender(RearHub, P.Rr + 0.05, 70, 150, 0.16, MDark); }
	else if (bAdv) { Fender(FrontHub, P.Rf + 0.04, 40, 120, 0.13, MPaint); Fender(RearHub, P.Rr + 0.04, 80, 130, 0.20, MDark); }
	else { Fender(FrontHub, P.Rf + 0.03, 35, 125, 0.14, bCommuter ? MChrome : MPaint); Fender(RearHub, P.Rr + 0.04, 75, 120, 0.20, MDark); }
	for (int s = -1; s <= 1; s += 2)
	{
		ForkTubes.Add(Part(Root, Cyl, FVector::ZeroVector, FVector(ForkDia, ForkDia, 0.5), FRotator::ZeroRotator, bScooter ? MDark : MChrome)); // upper
		ForkTubes.Add(Part(Root, Cyl, FVector::ZeroVector, FVector(ForkDia * 1.3, ForkDia * 1.3, 0.3), FRotator::ZeroRotator, bCruiser ? MChrome : MAlu)); // slider
		if (bCruiser || bCommuter) ForkTubes.Last()->SetMaterial(0, MChrome);
	}

	// ---------------------------------------------------------------- rider, posed for this bike
	const double g = FMath::Pow(FMath::Max(P.mRider, 40.0) / 75.0, 1.0 / 3.0); // girth from the rider's mass
	const FVector hip(0.58 * sx - 0.05, 0, seatZ + 0.10); // (P.cgRider also carries passengers and cargo)
	const FVector up(std::sin(torsoLean), 0, std::cos(torsoLean));
	const FVector shoulder = hip + up * 0.52;
	const FVector headC = shoulder + FVector(0.05, 0, 0.19) + up * 0.02;
	auto RiderTube = [&](const FVector& A, const FVector& B, double Dia, UMaterialInterface* Mt) { RiderParts.Add(FT(A, B, Dia, Mt)); };
	auto RPart = [&](UStaticMesh* Mesh, const FVector& At, const FVector& Size, const FRotator& Rot, UMaterialInterface* Mt) { RiderParts.Add(Part(Root, Mesh, L(At.X, At.Y, At.Z), Size, Rot, Mt)); };
	// two-bone joint: the knee/elbow lies off the line A-B towards 'bend'
	auto Joint = [](const FVector& A, const FVector& B, double Len, const FVector& Bend)
	{
		const FVector d = B - A; const double dl = FMath::Max(d.Size(), 1e-3);
		const double h = std::sqrt(FMath::Max(0.0, Len * Len - dl * dl / 4));
		const FVector dn = d / dl, n = (Bend - dn * FVector::DotProduct(Bend, dn)).GetSafeNormal();
		return A + d * 0.5 + n * h;
	};
	RPart(Sph, hip, FVector(0.36, 0.38 * g, 0.24), FRotator::ZeroRotator, Legs);
	const FRotator torsoRot = FRotationMatrix::MakeFromZ(L(up.X, up.Y, up.Z).GetSafeNormal()).Rotator();
	RPart(Sph, (hip + shoulder) * 0.5, FVector(0.30 * g, 0.42 * g, 0.62), torsoRot, Suit);
	RPart(Sph, (hip + shoulder) * 0.5 - FVector(0.03, 0, 0) + up * 0.04, FVector(0.26 * g, 0.30 * g, 0.50), torsoRot, SuitAccent);
	RiderTube(shoulder - up * 0.05, headC, 0.12, Suit);                                                       // neck
	RPart(Sph, headC, FVector(0.29, 0.26, 0.28), FRotator::ZeroRotator, Helmet);
	RPart(Sph, headC + FVector(0.10, 0, -0.01), FVector(0.10, 0.20, 0.10), FRotator::ZeroRotator, Glass);
	for (int s = -1; s <= 1; s += 2)
	{
		const FVector sh(shoulder.X, s * 0.19 * g, shoulder.Z - 0.04);
		const FVector grip(H.X + gripDx, s * (gripHalf - 0.03), H.Z + 0.03 + gripDz);
		const FVector elbow = Joint(sh, grip, 0.31, FVector(0, s * 0.6, -1));
		RiderTube(sh, elbow, 0.10 * g, Suit); RiderTube(elbow, grip, 0.085 * g, Suit);
		RPart(Sph, grip, FVector(0.08, 0.07, 0.07), FRotator::ZeroRotator, MDark);                           // glove
		const FVector hp(hip.X, s * 0.13 * g, hip.Z - 0.03), foot(peg.X + 0.02, s * (peg.Y + 0.02), peg.Z + 0.05);
		const FVector knee = Joint(hp, foot, 0.46, FVector(1, s * 0.4, 1));
		RiderTube(hp, knee, 0.15 * g, Legs); RiderTube(knee, foot, 0.11 * g, Legs);
		RPart(Cube, foot + FVector(0.02, 0, -0.03), FVector(0.25, 0.10, 0.10), FRotator::ZeroRotator, MRubber); // boot
	}

	// ---------------------------------------------------------------- passengers and cargo (Cambodia)
	int pax = 0;
	const int pi = Label.Find(TEXT("/p"));
	if (pi != INDEX_NONE && pi + 2 < Label.Len() && FChar::IsDigit(Label[pi + 2])) pax = Label[pi + 2] - TEXT('0');
	UMaterialInterface* Hair = M.Make(this, FLinearColor(0.01f, 0.01f, 0.01f), 0.7f, 0.3f);
	UMaterialInterface* Shirt = M.Make(this, FLinearColor(0.55f, 0.25f, 0.35f), 0.8f, 0.3f);
	UMaterialInterface* Skin = M.Make(this, FLinearColor(0.42f, 0.27f, 0.17f), 0.6f, 0.1f);
	for (int k = 1; k <= pax; ++k)
	{
		const double sc = k == 1 ? 0.95 : 0.7;                       // first passenger an adult, then children
		const FVector ph(hip.X - 0.30 * k, 0, seatZ + 0.06 + 0.04 * (k == 1));
		const FVector top = ph + FVector(-0.04, 0, 0.48 * sc);
		RPart(Sph, ph, FVector(0.32, 0.34, 0.2) * sc, FRotator::ZeroRotator, Jeans);
		RPart(Sph, (ph + top) * 0.5, FVector(0.26, 0.36, 0.56) * sc, FRotator::ZeroRotator, Shirt);
		RPart(Sph, top + FVector(0, 0, 0.16 * sc), FVector(0.2, 0.18, 0.22) * sc, FRotator::ZeroRotator, k == 1 ? Helmet : Hair); // children rarely wear helmets
		for (int s = -1; s <= 1; s += 2)
		{
			const FVector knee(ph.X + 0.3 * sc, s * 0.18, ph.Z - 0.08), foot2(knee.X + 0.05, s * 0.2, std::max(0.32, knee.Z - 0.42 * sc));
			RiderTube(FVector(ph.X, s * 0.1, ph.Z), knee, 0.12 * sc, Jeans); RiderTube(knee, foot2, 0.09 * sc, Skin);
			RiderTube(top - FVector(0, -s * 0.16 * sc, 0.06), top + FVector(0.25, s * 0.2, -0.25) * sc, 0.07 * sc, Skin); // arms round the person in front
		}
	}
	if (Label.Contains(TEXT("cargo")) || Label.Contains(TEXT("overload")))
	{
		// sacks strapped high on the rear rack
		UMaterialInterface* Sack = M.Make(this, FLinearColor(0.5f, 0.42f, 0.28f), 0.9f, 0.8f);
		const double cx = pax > 0 ? hip.X - 0.30 * pax - 0.35 : 0.02;
		Part(Root, Cube, L(cx, 0, seatZ + 0.22), FVector(0.5, 0.55, 0.35), FRotator::ZeroRotator, Sack);
		Part(Root, Cube, L(cx, 0, seatZ + 0.55), FVector(0.45, 0.5, 0.3), FRotator(0, 8, 0), Sack);
	}
}

void AMotoBike::ShowRider(bool bShow)
{
	for (USceneComponent* C : RiderParts) C->SetVisibility(bShow, true);
}

void AMotoBike::SetPose(const Moto& B, float Dt)
{
	const FQuat Q = ToUE(B.q);
	SetActorLocationAndRotation(ToUE(B.FrameToWorld(V3(0, 0, 0))), Q);

	const double eps = B.P.caster;
	const FVector axisLocal(-std::sin(eps), 0, std::cos(eps));
	const FQuat steerQ(axisLocal, -B.steer); // mirrored frame: left steer is negative in Unreal

	// Wheels: forward rolling turns the top of the wheel forward (negative pitch in Unreal)
	SpinF -= B.wf.w * Dt * 180.0 / kPi;
	SpinR -= B.wr.w * Dt * 180.0 / kPi;
	RearHub->SetWorldLocationAndRotation(ToUE(B.RearAxle()), Q);
	RearSpin->SetRelativeRotation(FRotator(std::fmod(SpinR, 360.0), 0, 0));
	FrontHub->SetWorldLocationAndRotation(ToUE(B.FrontAxle()), Q * steerQ);
	FrontSpin->SetRelativeRotation(FRotator(std::fmod(SpinF, 360.0), 0, 0));

	// Swingarm from the pivot to the rear axle
	const FVector ra = ToUE(B.RearAxle());
	for (int i = 0; i < Swingarm.Num(); ++i)
	{
		const double s = bSingleSidedSwing ? 1 : ((i == 0) ? -1 : 1);
		const FVector pivot = ToUE(B.FrameToWorld(V3(PivotM.X, s * SwingHalf, PivotM.Z)));
		const FVector axle = ra + Q.RotateVector(FVector(0, -s * SwingHalf * 100.0, 0));
		const FVector d = axle - pivot;
		Swingarm[i]->SetWorldLocationAndRotation((pivot + axle) / 2, FRotationMatrix::MakeFromZ(d.GetSafeNormal()).ToQuat());
		Swingarm[i]->SetWorldScale3D(FVector(SwingDia, SwingDia, d.Size() / 100.0));
	}

	// Fork legs from the steering head down to the axle, each side of the wheel
	const FVector fa = ToUE(B.FrontAxle());
	const FQuat FQ = Q * steerQ;
	for (int k = 0; k < 2; ++k)
	{
		const double s = (k == 0) ? -1 : 1;
		const FVector side = FQ.RotateVector(FVector(0, s * ForkHalf * 100.0, 0));
		const FVector head = ToUE(B.FrameToWorld(V3(HeadM.X, 0, HeadM.Z))) + side;
		const FVector foot = fa + side;
		const FVector d = head - foot;
		const FQuat O = FRotationMatrix::MakeFromZ(d.GetSafeNormal()).ToQuat();
		ForkTubes[k * 2]->SetWorldLocationAndRotation(foot + d * 0.62, O);
		ForkTubes[k * 2]->SetWorldScale3D(FVector(ForkDia, ForkDia, d.Size() * 0.76 / 100.0));
		ForkTubes[k * 2 + 1]->SetWorldLocationAndRotation(foot + d * 0.17, O);
		ForkTubes[k * 2 + 1]->SetWorldScale3D(FVector(ForkDia * 1.3, ForkDia * 1.3, d.Size() * 0.36 / 100.0));
	}
	BarsRoot->SetWorldLocationAndRotation(ToUE(B.FrameToWorld(V3(HeadM.X + 0.01, 0, HeadM.Z + 0.03))), FQ);
}

// ====================================================================== rider dummy

ARiderDummy::ARiderDummy()
{
	PrimaryActorTick.bCanEverTick = false;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(24.f, 88.f);
	Capsule->SetCollisionProfileName(TEXT("PhysicsActor"));
	Capsule->BodyInstance.bUseCCD = true;
	RootComponent = Capsule;
}

void ARiderDummy::Init(const FSimMaterials& M, const FVector& VelocityCmS, const FVector& AngVelRadS)
{
	UStaticMesh* CubeM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* SphM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* CylM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Suit = M.Make(this, FLinearColor(0.03f, 0.03f, 0.035f), 0.55f, 0.3f);
	UMaterialInterface* Accent = M.Make(this, FLinearColor(0.5f, 0.02f, 0.01f), 0.4f, 0.2f);
	UMaterialInterface* Helmet = M.Make(this, FLinearColor(0.8f, 0.8f, 0.82f), 0.12f, 0.0f, 0.3f);
	auto Add = [&](UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FRotator& Rot, UMaterialInterface* Mat)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh); C->SetupAttachment(Capsule);
		C->SetRelativeLocation(Loc); C->SetRelativeRotation(Rot); C->SetRelativeScale3D(Size);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMaterial(0, Mat); C->RegisterComponent();
	};
	Add(SphM, FVector(0, 0, 25), FVector(0.32, 0.44, 0.62), FRotator::ZeroRotator, Suit);
	Add(SphM, FVector(-4, 0, 30), FVector(0.25, 0.30, 0.45), FRotator::ZeroRotator, Accent);
	Add(SphM, FVector(0, 0, 72), FVector(0.29, 0.27, 0.29), FRotator::ZeroRotator, Helmet);
	for (int s = -1; s <= 1; s += 2)
	{
		Add(CylM, FVector(0, s * 11, -50), FVector(0.14, 0.14, 0.8), FRotator::ZeroRotator, Suit);
		Add(CylM, FVector(0, s * 26, 20), FVector(0.09, 0.09, 0.55), FRotator(0, 0, s * 12), Suit);
		Add(CubeM, FVector(6, s * 11, -88), FVector(0.24, 0.1, 0.09), FRotator::ZeroRotator, Suit);
	}
	Capsule->SetSimulatePhysics(true);
	Capsule->SetMassOverrideInKg(NAME_None, 75.f, true);
	Capsule->SetLinearDamping(0.05f);
	Capsule->SetAngularDamping(0.3f);
	Capsule->SetPhysicsLinearVelocity(VelocityCmS);
	Capsule->SetPhysicsAngularVelocityInRadians(AngVelRadS);
}
