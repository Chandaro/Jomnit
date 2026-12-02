#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimUE.h"
#include "WorldView.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
namespace moto { class World; struct Car; struct Mover; }

/** A traffic car (visual; its motion comes from the simulation). */
UCLASS()
class ATrafficCar : public AActor
{
	GENERATED_BODY()
public:
	ATrafficCar();
	void Init(const FSimMaterials& M, const FLinearColor& Paint, int Kind = 0); // Kind = moto::Car::Kind
	void SetPose(const moto::Car& C, float Dt);
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BrakeL;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BrakeR;
	float WheelAngle = 0;
};

/** A pedestrian, a deer or an opening car door (visual; motion comes from the simulation). */
UCLASS()
class AMoverActor : public AActor
{
	GENERATED_BODY()
public:
	AMoverActor();
	void Init(const FSimMaterials& M, int Kind);
	void SetPose(const moto::Mover& Mv);
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	int Kind = 0;
};

/** Builds everything static in the world from moto::World, plus the per-episode road patches. */
UCLASS()
class AWorldView : public AActor
{
	GENERATED_BODY()
public:
	AWorldView();
	void Build(const moto::World& W, const FSimMaterials& M);
	void BuildTempFeatures(const moto::World& W);
	void SetWet(bool bWet);

	static FLinearColor CarPaint(int Index);

private:
	UProceduralMeshComponent* NewMesh(const TCHAR* Name, bool bCollision);
	UInstancedStaticMeshComponent* NewISM(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Mat);

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> GroundMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Roads;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Details;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Buildings;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Temp;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AsphaltMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MarkMat;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TempMats;
	FSimMaterials Mats;
};
