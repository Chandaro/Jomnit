#include "MotoSimGameMode.h"
#include "SimRunner.h"
#include "Engine/World.h"

AMotoSimGameMode::AMotoSimGameMode()
{
	DefaultPawnClass = nullptr; // the camera follows the bike instead
}

void AMotoSimGameMode::StartPlay()
{
	Super::StartPlay();
	GetWorld()->SpawnActor<ASimRunner>();
}
