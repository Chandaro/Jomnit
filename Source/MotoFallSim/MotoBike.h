#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimUE.h"
#include "MotoBike.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UCapsuleComponent;
class UProceduralMeshComponent;
namespace moto { class Moto; struct V3; struct MotoParams; }

/** Visual motorcycle, posed every frame from the simulation (no Unreal physics). */
UCLASS()
class AMotoBike : public AActor
{
	GENERATED_BODY()
public:
	AMotoBike();
	/** Builds the bike to match the simulated one: Type is "scooter", "commuter125", "sport", "cruiser" or "adventure". */
	void Init(const FSimMaterials& M, const moto::MotoParams& P, const FString& Type, const FString& Label = FString()); // Label: "type/mount/p2/cargo"
	void SetPose(const moto::Moto& B, float Dt);
	void ShowRider(bool bShow);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> FrontHub;   // follows axle + steering (no spin)
	UPROPERTY() TObjectPtr<USceneComponent> RearHub;
	UPROPERTY() TObjectPtr<USceneComponent> FrontSpin;  // spins with the wheel
	UPROPERTY() TObjectPtr<USceneComponent> RearSpin;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ForkTubes;
	UPROPERTY() TObjectPtr<USceneComponent> BarsRoot;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Swingarm;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> RiderParts;

private:
	UStaticMeshComponent* Part(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& LocM, const FVector& SizeM, const FRotator& Rot, UMaterialInterface* Mat);
	UStaticMeshComponent* Tube(USceneComponent* Parent, const FVector& AM, const FVector& BM, double DiaM, UMaterialInterface* Mat);
	UProceduralMeshComponent* Tyre(USceneComponent* Parent, double R, double Crown, UMaterialInterface* Mat);
	void BuildWheel(USceneComponent* Spin, double R, double Crown, bool bFront, bool bWire);
	double SpinF = 0, SpinR = 0;
	// geometry used while posing (frame metres)
	FVector HeadM = FVector(1.08, 0, 0.95), PivotM = FVector(0.56, 0, 0.40);
	double SwingHalf = 0.12, SwingDia = 0.06, ForkHalf = 0.105, ForkDia = 0.05;
	bool bSingleSidedSwing = false;
	UPROPERTY() TObjectPtr<UStaticMesh> Cube;
	UPROPERTY() TObjectPtr<UStaticMesh> Cyl;
	UPROPERTY() TObjectPtr<UStaticMesh> Sph;
	UPROPERTY() TObjectPtr<UMaterialInterface> MPaint;
	UPROPERTY() TObjectPtr<UMaterialInterface> MDark;
	UPROPERTY() TObjectPtr<UMaterialInterface> MAlu;
	UPROPERTY() TObjectPtr<UMaterialInterface> MChrome;
	UPROPERTY() TObjectPtr<UMaterialInterface> MRubber;
	UPROPERTY() TObjectPtr<UMaterialInterface> MDisc;
};

/** The rider after separating from the bike: a physics body that tumbles and slides. */
UCLASS()
class ARiderDummy : public AActor
{
	GENERATED_BODY()
public:
	ARiderDummy();
	void Init(const FSimMaterials& M, const FVector& VelocityCmS, const FVector& AngVelRadS);
	UPROPERTY() TObjectPtr<UCapsuleComponent> Capsule;
};
