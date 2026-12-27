#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NightveilMission.generated.h"

class ANightveilCharacter;
class ANightveilGuard;
class FJsonObject;
class USoundAttenuation;
class USoundBase;

enum class EObjectiveState : uint8
{
	Hidden,
	Active,
	Done,
	/** No longer possible or relevant. */
	Closed
};

/** One line of story text with what it requires and changes. Shared by dialogue, options, objectives and notes. */
struct FStoryConditions
{
	TArray<FString> Needs;
	TArray<FString> Not;
	TArray<FString> Set;
	int32 Cost = 0;
};

struct FMissionObjective
{
	FString Text;
	FStoryConditions When;
	TArray<FString> Done;
	TArray<FString> Closed;
	bool bOptional = false;
	EObjectiveState State = EObjectiveState::Hidden;
};

struct FDialogueOption
{
	FString Text;
	FString Goto;
	FStoryConditions When;
};

struct FSubtitle
{
	FString Speaker;
	FString Text;
	double Expires = 0.0;
	TWeakObjectPtr<AActor> Source;
};

struct FToast
{
	FString Text;
	double Expires = 0.0;
};

/**
 * Runs the story: remembers facts, tracks objectives, plays dialogue and scenes, counts stats.
 * All text comes from Content/Nightveil/Story/story.json. Facts are plain words; everything else reacts to them.
 */
UCLASS()
class NIGHTVEIL_API UNightveilMission : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNightveilMission* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UNightveilMission, STATGROUP_Tickables); }

	/** Turns on objectives and the title card. Called by the mission director actor in the level. */
	void BeginMission();
	bool IsRunning() const { return bRunning; }
	bool IsComplete() const { return HasFact(TEXT("mission_complete")); }

	// --- Facts ---------------------------------------------------------------------------------
	bool HasFact(const FString& Fact) const { return Facts.Contains(Fact); }
	/** Applies story effects: "fact" becomes true, "+coins:50" changes a player supply. */
	void Apply(const TArray<FString>& Effects);
	void SetFact(const FString& Fact);
	bool Allows(const FStoryConditions& When) const;
	TMulticastDelegate<void(const FString&)> OnFact;

	// --- Objectives ----------------------------------------------------------------------------
	const TArray<FMissionObjective>& GetObjectives() const { return Objectives; }
	EObjectiveState GetObjectiveState(const FString& Id) const;

	// --- Dialogue ------------------------------------------------------------------------------
	void StartDialogue(const FString& Id, ANightveilGuard* Speaker);
	bool InDialogue() const { return !DialogueId.IsEmpty(); }
	const FString& GetDialogueSpeaker() const { return LineSpeaker; }
	const FString& GetDialogueText() const { return LineText; }
	const TArray<FDialogueOption>& GetOptions() const { return Options; }
	void Choose(int32 Index);
	/** Skips ahead when there is nothing to choose. */
	void Advance();
	void EndDialogue();

	// --- Notes ---------------------------------------------------------------------------------
	void ShowNote(const FString& Id);
	void CloseNote() { NoteTitle.Reset(); NoteText.Reset(); }
	bool IsReading() const { return !NoteText.IsEmpty(); }
	const FString& GetNoteTitle() const { return NoteTitle; }
	const FString& GetNoteText() const { return NoteText; }

	// --- Speech --------------------------------------------------------------------------------
	/** A short reaction such as "alert". Cast members say it in their own voice. */
	void Bark(ANightveilGuard* Speaker, const FString& Kind);
	/** Plays a scripted exchange. Cast is in order of first appearance in the scene. */
	void PlayScene(const FString& Id, const TArray<TWeakObjectPtr<ANightveilGuard>>& Cast);
	bool IsScenePlaying(const FString& Id) const;
	/** Heard to the end, rather than broken off. */
	bool IsSceneFinished(const FString& Id) const { return FinishedScenes.Contains(Id); }
	const TArray<FSubtitle>& GetSubtitles() const { return Subtitles; }
	const TArray<FToast>& GetToasts() const { return Toasts; }
	void Toast(const FString& Text);

	// --- Sound ---------------------------------------------------------------------------------
	static void PlaySound(const UObject* Context, const TCHAR* Name, const FVector& Location, float Volume = 1.f);
	static void PlaySound2D(const UObject* Context, const TCHAR* Name, float Volume = 1.f);

	// --- Results -------------------------------------------------------------------------------
	void NotePersonDown(ANightveilGuard* Person, bool bKilled, FName Cause);
	void NoteSpotted() { ++TimesSpotted; }
	void NoteBodyFound() { ++BodiesFound; }
	bool IsHighChaos() const { return Kills >= 6; }
	int32 GetKills() const { return Kills; }
	int32 GetKnockouts() const { return Knockouts; }
	int32 GetTimesSpotted() const { return TimesSpotted; }
	int32 GetBodiesFound() const { return BodiesFound; }
	float GetMissionTime() const { return MissionTime; }
	const FString& GetOutcome() const { return Outcome; }
	const FString& GetTitle() const { return Title; }
	const FString& GetIntro() const { return Intro; }
	FString GetEnding() const;

private:
	struct FScene
	{
		FString Id;
		TArray<TWeakObjectPtr<ANightveilGuard>> Cast;
		int32 Line = 0;
		float Wait = 0.f;
	};

	bool LoadStory();
	void UpdateObjectives(bool bAnnounce);
	void GotoNode(const FString& Node);
	bool SceneNextLine(FScene& Scene);
	/** Plays a voice line if it exists. Returns how long the line should stay up. */
	float Speak(const FString& LineId, const FString& Text, AActor* Source);
	FString SpeakerName(const FString& Who) const;
	ANightveilCharacter* Player() const;

	TSharedPtr<FJsonObject> Story;
	TSet<FString> Facts;
	TArray<FMissionObjective> Objectives;
	TArray<FString> ObjectiveIds;
	TArray<FDialogueOption> Options;
	TArray<FSubtitle> Subtitles;
	TArray<FToast> Toasts;
	TArray<FScene> Scenes;
	TSet<FString> FinishedScenes;
	TMap<TWeakObjectPtr<AActor>, double> LastBark;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> DialogueVoice;

	TWeakObjectPtr<ANightveilGuard> DialogueSpeaker;
	FString DialogueId, NodeNext, LineSpeaker, LineText;
	FString NoteTitle, NoteText;
	FString Title, Intro, Outcome;
	float MissionTime = 0.f;
	int32 Kills = 0;
	int32 Knockouts = 0;
	int32 TimesSpotted = 0;
	int32 BodiesFound = 0;
	bool bRunning = false;
};
