#include "SimRunner.h"
#include "MotoBike.h"
#include "WorldView.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace moto;

ASimRunner::ASimRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ASimRunner::SpawnLights()
{
	UWorld* W = GetWorld();
	if (ADirectionalLight* Sun = W->SpawnActor<ADirectionalLight>(FVector(0, 0, 10000), FRotator(-50.f, 125.f, 0.f)))
	{
		Sun->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* DL = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			DL->SetIntensity(6.5f);
			DL->SetAtmosphereSunLight(true);
			DL->SetDynamicShadowDistanceMovableLight(25000.f);
		}
	}
	W->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (ASkyLight* Sky = W->SpawnActor<ASkyLight>(FVector(0, 0, 500), FRotator::ZeroRotator))
		if (USkyLightComponent* SL = Sky->GetLightComponent())
		{
			SL->SetMobility(EComponentMobility::Movable);
			// Ambient light from a real photographed sky (Poly Haven HDRI) when imported
			if (UTextureCube* Hdri = LoadObject<UTextureCube>(nullptr, TEXT("/Game/Assets/Sky/kloofendal_48d_partly_cloudy_puresky.kloofendal_48d_partly_cloudy_puresky")))
			{
				SL->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
				SL->SetCubemap(Hdri);
				SL->bRealTimeCapture = false;
				SL->SetIntensity(0.85f);
			}
			else
			{
				SL->bRealTimeCapture = true;
				SL->SetIntensity(3.0f);
			}
			SL->RecaptureSky();
		}
	// Camera finish: filmic bloom, vignette, ambient occlusion, a touch of contrast
	if (APostProcessVolume* PP = W->SpawnActor<APostProcessVolume>())
	{
		PP->bUnbound = true;
		FPostProcessSettings& S = PP->Settings;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.35f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.35f;
		S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.65f;
		S.bOverride_AmbientOcclusionRadius = true; S.AmbientOcclusionRadius = 120.f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
		S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.05f, 1.05f, 1.05f, 1.f);
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.3f;
		S.bOverride_AutoExposureBias = true; S.AutoExposureBias = -0.4f;
	}
	if (AExponentialHeightFog* Fog = W->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 0), FRotator::ZeroRotator))
	{
		Fog->GetComponent()->SetFogDensity(0.006f);
		Fog->GetComponent()->SetFogHeightFalloff(0.05f);
	}
	W->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator);
}

void ASimRunner::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("seed="), Seed);
	FParse::Value(Cmd, TEXT("world="), WorldSeed);
	FParse::Value(Cmd, TEXT("crashprob="), CrashProb);
	bRecord = FParse::Param(Cmd, TEXT("record"));
	OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("data/watch"));

	Mats.Load();
	World.cambodia = FParse::Param(FCommandLine::Get(), TEXT("cambodia")); // Cambodian roads, traffic, loads
	World.Generate((uint64_t)WorldSeed);
	SpawnLights();
	View = GetWorld()->SpawnActor<AWorldView>();
	View->Build(World, Mats);
	Cam = GetWorld()->SpawnActor<ACameraActor>();
	Cam->GetCameraComponent()->SetFieldOfView(72.f);
	Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	StartEpisode();
	if (FParse::Param(FCommandLine::Get(), TEXT("showroom")))
	{
		// One bike of each type parked in a row along the start road, seen from the side
		bShowroom = true;
		Bike->SetActorHiddenInGame(true);
		Rng rng(99);
		const char* Types[5] = { "scooter", "commuter125", "sport", "cruiser", "adventure" };
		const double h = Ep.moto.Heading(), x0 = Ep.moto.X.x, y0 = Ep.moto.X.y;
		for (int k = 0; k < 5; ++k)
		{
			MotoParams P; std::string Name;
			do { Name = RandomizeBike(rng, P); } while (Name.rfind(Types[k], 0) != 0);
			Moto M; M.P = P; M.Reset(World, x0 + std::cos(h) * k * 2.7, y0 + std::sin(h) * k * 2.7, h, 0.0);
			AMotoBike* B = GetWorld()->SpawnActor<AMotoBike>();
			B->Init(Mats, P, FString(UTF8_TO_TCHAR(Types[k])));
			B->SetPose(M, 0.f);
			ShowBikes.Add(B);
		}
		const V3 mid(x0 + std::cos(h) * 5.4, y0 + std::sin(h) * 5.4, Ep.moto.X.z);
		ShowLook = ToUE(mid + V3(0, 0, 0.2));
		ShowCam = ToUE(mid + V3(-std::sin(h) * 10.5, std::cos(h) * 10.5, 1.6)); // left side (traffic side, no parked cars)
	}
}

void ASimRunner::StartEpisode()
{
	Ep = Episode();
	// splitmix64 scramble: neighbouring ride seeds would otherwise start the xorshift generator in similar states
	uint64_t EpSeed = (uint64_t)Seed * 1000003ull + (uint64_t)EpisodeIndex + 0x9E3779B97F4A7C15ull;
	EpSeed = (EpSeed ^ (EpSeed >> 30)) * 0xBF58476D1CE4E5B9ull; EpSeed = (EpSeed ^ (EpSeed >> 27)) * 0x94D049BB133111EBull; EpSeed ^= EpSeed >> 31;
	Ep.Start(World, EpSeed, CrashProb, FParse::Param(FCommandLine::Get(), TEXT("rural")) ? 0.0 : (World.cambodia ? 0.45 : 0.65));
	View->BuildTempFeatures(World);
	View->SetWet(World.wet);
	// traffic: one actor per vehicle, built for its kind (car, SUV, motorbike, tuk-tuk, truck)
	for (ATrafficCar* C : Cars) if (C) C->Destroy();
	Cars.Reset();
	for (int32 i = 0; i < (int32)World.cars.size(); ++i)
	{
		ATrafficCar* C = GetWorld()->SpawnActor<ATrafficCar>();
		C->Init(Mats, AWorldView::CarPaint(World.cars[(size_t)i].color), World.cars[(size_t)i].kind);
		Cars.Add(C);
	}
	for (AMoverActor* Mv : Movers) if (Mv) Mv->Destroy();
	Movers.Reset();
	for (const Mover& Mv : World.movers)
	{
		AMoverActor* A = GetWorld()->SpawnActor<AMoverActor>();
		A->Init(Mats, Mv.kind);
		Movers.Add(A);
	}
	// a new bike every ride, built to match the simulated one (type, size, wheels, rider, IMU mount)
	if (Bike) Bike->Destroy();
	Bike = GetWorld()->SpawnActor<AMotoBike>();
	const std::string BikeType = Ep.res.bike.substr(0, Ep.res.bike.find('/'));
	Bike->Init(Mats, Ep.moto.P, FString(UTF8_TO_TCHAR(BikeType.c_str())), FString(UTF8_TO_TCHAR(Ep.res.bike.c_str())));
	Bike->ShowRider(true);
	if (Dummy) { Dummy->Destroy(); Dummy = nullptr; }
	EndHold = -1;
	bCamInit = false;
	UE_LOG(LogTemp, Display, TEXT("Ride %d: %hs, %hs, %s road"), EpisodeIndex, Ep.res.scenario.c_str(), Ep.res.bike.c_str(), World.wet ? TEXT("wet") : TEXT("dry"));
}

void ASimRunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (bShowroom)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->GetViewTarget() != Cam) PC->SetViewTarget(Cam);
		Cam->SetActorLocationAndRotation(ShowCam, (ShowLook - ShowCam).Rotation());
		return;
	}

	if (!Ep.done)
	{
		Acc += Dt;
		int steps = 0;
		while (Acc >= Ep.dt && !Ep.done && steps < 40)
		{
			const bool wasOn = Ep.moto.riderOn;
			Ep.Step();
			Acc -= Ep.dt; ++steps;
			if (wasOn && !Ep.moto.riderOn && !Dummy)
			{
				// Rider separates: hand him to the physics engine with his current velocity
				const V3 rp = Ep.moto.RiderPos();
				const V3 vr = Ep.moto.v + Ep.moto.q.Rotate(Ep.moto.wB).Cross(rp - Ep.moto.X);
				const V3 w = Ep.moto.q.Rotate(Ep.moto.wB);
				Dummy = GetWorld()->SpawnActor<ARiderDummy>(ToUE(rp), FRotator(ToUE(Ep.moto.q)));
				if (Dummy) Dummy->Init(Mats, ToUE(vr), FVector(-w.x, w.y, -w.z));
				Bike->ShowRider(false);
			}
		}
		if (Ep.done)
		{
			EndHold = 2.5;
			if (bRecord)
			{
				const FString Name = FString::Printf(TEXT("ride_%04d_%hs.csv"), EpisodeIndex, Ep.res.crashType.c_str());
				FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Ep.csv.c_str())), *(OutDir / Name));
			}
		}
	}
	else if ((EndHold -= Dt) <= 0)
	{
		++EpisodeIndex;
		StartEpisode();
	}

	Bike->SetPose(Ep.moto, Dt);
	for (int32 i = 0; i < (int32)World.cars.size() && i < Cars.Num(); ++i) Cars[i]->SetPose(World.cars[(size_t)i], Dt);
	for (int32 i = 0; i < (int32)World.movers.size() && i < Movers.Num(); ++i) Movers[i]->SetPose(World.movers[(size_t)i]);
	UpdateCamera(Dt);
	Hud();
}

void ASimRunner::UpdateCamera(float Dt)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->GetViewTarget() != Cam) PC->SetViewTarget(Cam);
	const Moto& m = Ep.moto;
	// Follow the direction of travel, not the tumbling bike
	if (m.Speed() > 1.5) CamYaw = std::atan2(m.v.y, m.v.x);
	else if (m.riderOn) CamYaw = m.Heading();
	const V3 target = m.FrameToWorld(V3(0.7, 0, 0.6));
	// -sidecam: look at the bike from its right side (to check the model)
	static const bool bSide = FParse::Param(FCommandLine::Get(), TEXT("sidecam"));
	const V3 want = bSide ? target + V3(std::sin(CamYaw) * 4.2, -std::cos(CamYaw) * 4.2, 0.6)
		: target + V3(-std::cos(CamYaw) * 6.5, -std::sin(CamYaw) * 6.5, 2.1);
	const FVector WantUE = ToUE(want);
	if (!bCamInit) { CamPos = WantUE; bCamInit = true; }
	CamPos += (WantUE - CamPos) * FMath::Min(1.f, Dt * 5.f);
	const FVector Look = ToUE(target + V3(0, 0, 0.3));
	Cam->SetActorLocationAndRotation(CamPos, (Look - CamPos).Rotation());
}

void ASimRunner::Hud()
{
	if (!GEngine) return;
	const Moto& m = Ep.moto;
	const FColor C = Ep.res.crashType != "none" ? FColor(255, 80, 60) : FColor(230, 230, 230);
	FString Status = Ep.res.crashType != "none" ? FString::Printf(TEXT("FALL: %hs"), Ep.res.crashType.c_str()) : FString(TEXT("riding"));
	GEngine->AddOnScreenDebugMessage(1, 0.f, C, FString::Printf(TEXT("Ride %d  |  %hs  |  %hs  |  %s road (grip %.2f)  |  ABS %s  |  %s"),
		EpisodeIndex, Ep.res.bike.c_str(), Ep.res.scenario.c_str(), World.wet ? TEXT("WET") : TEXT("dry"), World.wet ? World.muDry * 0.68 : World.muDry,
		m.P.abs ? TEXT("on") : TEXT("off"), *Status), true, FVector2D(1.3f, 1.3f));
	GEngine->AddOnScreenDebugMessage(2, 0.f, FColor(200, 220, 255), FString::Printf(TEXT("%3.0f km/h   lean %+5.1f deg   steer %+4.1f deg   front %s%s  rear %s%s   surface: %hs"),
		m.Speed() * 3.6, Deg(m.Lean()), Deg(m.steer),
		m.wf.saturated ? TEXT("SLIDING") : TEXT("grip"), m.wf.locked ? TEXT(" LOCKED") : TEXT(""),
		m.wr.saturated ? TEXT("SLIDING") : TEXT("grip"), m.wr.locked ? TEXT(" LOCKED") : TEXT(""),
		SurfaceName(m.wf.surf)), true, FVector2D(1.15f, 1.15f));
}
