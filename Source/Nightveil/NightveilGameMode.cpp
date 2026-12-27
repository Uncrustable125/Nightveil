#include "NightveilGameMode.h"
#include "NightveilCharacter.h"
#include "NightveilHUD.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ANightveilGameMode::ANightveilGameMode()
{
	DefaultPawnClass = ANightveilCharacter::StaticClass();
	HUDClass = ANightveilHUD::StaticClass();
}

void ANightveilGameMode::RespawnAfterDeath(float Delay)
{
	GetWorldTimerManager().SetTimer(RestartTimer, this, &ANightveilGameMode::RespawnPlayer, Delay, false);
}

void ANightveilGameMode::RespawnPlayer()
{
	if (ANightveilCharacter* Player = Cast<ANightveilCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->Respawn();
	}
}
