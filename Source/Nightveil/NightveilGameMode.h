#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NightveilGameMode.generated.h"

UCLASS()
class NIGHTVEIL_API ANightveilGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANightveilGameMode();

	/** Puts the player back at the last checkpoint after a delay. Progress is kept; guards forget the player. */
	void RespawnAfterDeath(float Delay);

private:
	void RespawnPlayer();
	FTimerHandle RestartTimer;
};
