#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MotoSimGameMode.generated.h"

UCLASS()
class AMotoSimGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMotoSimGameMode();
	virtual void StartPlay() override;
};
