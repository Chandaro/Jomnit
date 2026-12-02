// Glue between the simulation core (metres, right-handed, y = north/left) and Unreal
// (centimetres, left-handed, Y = right). A world point (x, y, z) m -> (100x, -100y, 100z) cm.
#pragma once

#include "CoreMinimal.h"
#include "Core/SimMath.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

inline FVector ToUE(const moto::V3& p) { return FVector(p.x * 100.0, -p.y * 100.0, p.z * 100.0); }
inline FVector ToUE(double x, double y, double z) { return FVector(x * 100.0, -y * 100.0, z * 100.0); }
/** Mirror y: rotation R -> M R M, i.e. quaternion (w, x, y, z) -> (w, -x, y, -z). */
inline FQuat ToUE(const moto::Quat& q) { return FQuat(-q.x, q.y, -q.z, q.w); }
/** Heading (counter-clockwise from +x) -> Unreal yaw in degrees. */
inline double YawUE(double hdg) { return -hdg * 180.0 / moto::kPi; }

struct FSimMaterials
{
	UMaterialInterface* Surface = nullptr;
	UMaterialInterface* Building = nullptr;
	UMaterialInterface* Tex = nullptr;         // textured PBR (Poly Haven sets), UVs in metres
	UMaterialInterface* BuildingTex = nullptr;

	void Load()
	{
		Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sim/M_Surface.M_Surface"));
		Building = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sim/M_Building.M_Building"));
		Tex = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sim/M_Tex.M_Tex"));
		BuildingTex = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sim/M_BuildingTex.M_BuildingTex"));
		if (!Surface) Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Building) Building = Surface;
	}

	/** Textured material from a Poly Haven set in /Game/Assets/Tex/<Set>. Falls back to a plain colour. */
	UMaterialInstanceDynamic* MakeTex(UObject* Outer, const TCHAR* Set, float TileM, const FLinearColor& Tint,
		float RoughMul = 1.f, float NormalStrength = 1.f, bool bBuilding = false) const
	{
		UMaterialInterface* Base = bBuilding ? BuildingTex : Tex;
		auto T = [&](const TCHAR* Suffix) { return LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Assets/Tex/%s/%s_%s.%s_%s"), Set, Set, Suffix, Set, Suffix)); };
		UTexture* D = T(TEXT("diff"));
		if (!Base || !D) return Make(Outer, Tint * 0.3f, 0.8f);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
		M->SetTextureParameterValue(TEXT("Diffuse"), D);
		if (UTexture* N = T(TEXT("nor"))) M->SetTextureParameterValue(TEXT("Normal"), N);
		if (UTexture* R = T(TEXT("rough"))) M->SetTextureParameterValue(TEXT("Rough"), R);
		M->SetScalarParameterValue(TEXT("TileSize"), TileM);
		M->SetVectorParameterValue(TEXT("Tint"), Tint);
		M->SetScalarParameterValue(TEXT("RoughMul"), RoughMul);
		M->SetScalarParameterValue(TEXT("NormalStrength"), NormalStrength);
		return M;
	}

	UMaterialInstanceDynamic* Make(UObject* Outer, const FLinearColor& C, float Rough, float Grain = 0.35f, float Metal = 0.f) const
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Surface, Outer);
		M->SetVectorParameterValue(TEXT("Color"), C);
		M->SetScalarParameterValue(TEXT("Roughness"), Rough);
		M->SetScalarParameterValue(TEXT("Grain"), Grain);
		M->SetScalarParameterValue(TEXT("Metallic"), Metal);
		return M;
	}
};
