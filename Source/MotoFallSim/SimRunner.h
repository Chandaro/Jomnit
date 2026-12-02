#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimUE.h"
#include "Core/Sim.h"
#include "SimRunner.generated.h"

class AMotoBike;
class ARiderDummy;
class AWorldView;
class ATrafficCar;
class ACameraActor;
class AMoverActor;

/**
 * Watch mode: runs the simulation core (Core/Sim) in real time and shows it.
 * Command line: -seed=N -world=N -crashprob=0.6 -record (saves each ride's IMU CSV)
 */
UCLASS()
class ASimRunner : public AActor
{
	GENERATED_BODY()
public:
	ASimRunner();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void StartEpisode();
	void SpawnLights();
	void UpdateCamera(float Dt);
	void Hud();

	moto::World World;
	moto::Episode Ep;
	FSimMaterials Mats;
	int32 Seed = 1, WorldSeed = 1234, EpisodeIndex = 0;
	float CrashProb = 0.6f;
	bool bRecord = false;
	FString OutDir;
	double Acc = 0;
	double EndHold = -1;
	FVector CamPos = FVector::ZeroVector;
	double CamYaw = 0;
	bool bCamInit = false;
	bool bShowroom = false;   // -showroom: one parked bike of each type, fixed camera
	FVector ShowCam = FVector::ZeroVector, ShowLook = FVector::ZeroVector;
	UPROPERTY() TArray<TObjectPtr<AMotoBike>> ShowBikes;
	moto::ImuSample LastImu;

	UPROPERTY() TObjectPtr<AWorldView> View;
	UPROPERTY() TObjectPtr<AMotoBike> Bike;
	UPROPERTY() TObjectPtr<ARiderDummy> Dummy;
	UPROPERTY() TObjectPtr<ACameraActor> Cam;
	UPROPERTY() TArray<TObjectPtr<ATrafficCar>> Cars;
	UPROPERTY() TArray<TObjectPtr<AMoverActor>> Movers;
};
