// The pause menu's behaviour for ANightveilCharacter. NightveilHUD draws it.
#include "NightveilCharacter.h"
#include "NightveilMission.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

const TArray<FString>& ANightveilCharacter::GetMenuItems()
{
	static const TArray<FString> Items = { TEXT("Resume"), TEXT("Restart mission"), TEXT("Quit game") };
	return Items;
}

void ANightveilCharacter::ToggleMenu()
{
	if (bMenuOpen)
	{
		CloseMenu();
		return;
	}
	// The same key first puts away whatever is being read.
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (bJournalOpen)
	{
		ToggleJournal();
		return;
	}
	if (Mission && Mission->IsReading())
	{
		Mission->CloseNote();
		return;
	}

	CloseWheel();
	bAimingBlink = false;
	bMenuOpen = true;
	MenuIndex = 0;
	bMenuAsking = false;
	bMenuHovered = false;
	UGameplayStatics::SetGamePaused(this, true);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}

void ANightveilCharacter::CloseMenu()
{
	if (!bMenuOpen)
	{
		return;
	}
	bMenuOpen = false;
	// The key that chose "Resume" is still held down: do not let it also swing the sword or jump.
	MenuCooldown = 0.2f;
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void ANightveilCharacter::SelectMenuItem(int32 Index)
{
	const int32 Count = GetMenuItems().Num();
	Index = (Index + Count) % Count;
	if (bMenuOpen && Index != MenuIndex)
	{
		MenuIndex = Index;
		bMenuAsking = false;
	}
}

void ANightveilCharacter::PickMenuItem()
{
	if (!bMenuOpen)
	{
		return;
	}
	if (MenuIndex == 0)
	{
		CloseMenu();
		return;
	}
	// There are no saved games, so ask before throwing progress away.
	if (!bMenuAsking)
	{
		bMenuAsking = true;
		return;
	}
	CloseMenu();
	if (MenuIndex == 1)
	{
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
	}
	else
	{
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
	}
}
