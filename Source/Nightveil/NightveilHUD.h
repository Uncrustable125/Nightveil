#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "NightveilHUD.generated.h"

class ANightveilCharacter;
class UNightveilMission;

/** Canvas HUD: vitals, gear wheel, prompts, guard awareness, subtitles, dialogue, journal, notes and results. */
UCLASS()
class NIGHTVEIL_API ANightveilHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Bar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Color);
	void Label(const FString& Text, const FLinearColor& Color, float X, float Y, float Scale);
	void Centered(const FString& Text, const FLinearColor& Color, float Y, float Scale);
	/** Draws text broken into lines no wider than Width. Returns the Y below the last line. */
	float Wrapped(const FString& Text, const FLinearColor& Color, float X, float Y, float Width, float Scale, bool bCenter = false);
	void Panel(float X, float Y, float W, float H);

	void DrawVitals(const ANightveilCharacter& Player);
	void DrawAwareness();
	void DrawPrompts(const ANightveilCharacter& Player);
	void DrawWheel(const ANightveilCharacter& Player);
	void DrawTracker(const UNightveilMission& Mission);
	void DrawSpeech(const UNightveilMission& Mission);
	void DrawDialogue(const UNightveilMission& Mission);
	void DrawNote(const UNightveilMission& Mission);
	void DrawJournal(const ANightveilCharacter& Player, const UNightveilMission& Mission);
	void DrawResults(const UNightveilMission& Mission);
	void DrawHelp();
	void DrawMenu(ANightveilCharacter& Player);

	/** Screen height relative to 1080p. */
	float S = 1.f;
	/** The mouse only takes over the menu when it moves. */
	FVector2D LastMouse = FVector2D(-1.0, -1.0);
};
