#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/Interface.h"
#include "NightveilProps.generated.h"

class ANightveilCharacter;
class ANightveilGuard;
class UBoxComponent;
class UStaticMeshComponent;

UINTERFACE()
class UNightveilInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Anything the player can press F on. */
class INightveilInteractable
{
	GENERATED_BODY()

public:
	/** Text shown on the HUD. Empty means nothing to do here right now. */
	virtual FString GetPrompt(const ANightveilCharacter* Player) const = 0;
	virtual void Interact(ANightveilCharacter* Player) = 0;
	/** Where the player has to look. */
	virtual FVector GetFocusPoint() const = 0;
};

/** Pickups, levers, notes, safes: one prompt, optional requirement, story effects. */
UCLASS()
class NIGHTVEIL_API ANightveilUsable : public AActor, public INightveilInteractable
{
	GENERATED_BODY()

public:
	ANightveilUsable();

	/** For example "Take coins" or "Pull the lever". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") FString Prompt = TEXT("Take");
	/** Fact needed first, for example "safe_code". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") FString RequiresFact;
	/** Shown while the requirement is not met. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") FString LockedPrompt;
	/** Story effects: "fact" or "+coins:25". See the top of story.json. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") TArray<FString> Effects;
	/** Note to open, by its name in story.json. Notes can be read again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") FString NoteId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") FString Sound = TEXT("SFX_Pickup");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Usable") bool bDisappears = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Usable") TObjectPtr<UStaticMeshComponent> Mesh;

	virtual FString GetPrompt(const ANightveilCharacter* Player) const override;
	virtual void Interact(ANightveilCharacter* Player) override;
	virtual FVector GetFocusPoint() const override;

private:
	bool bUsed = false;
};

/** Swinging door. People open it for themselves; the player may need a key. The actor's origin is the hinge, the door runs along +X. */
UCLASS()
class NIGHTVEIL_API ANightveilDoor : public AActor, public INightveilInteractable
{
	GENERATED_BODY()

public:
	ANightveilDoor();

	/** Fact that unlocks it, for example "key_cell". Empty = never locked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FString RequiresFact;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FString LockedPrompt = TEXT("Locked");
	/** Effects the first time the player opens it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") TArray<FString> OpenEffects;
	/** Other people open this door by walking up to it. Turn off for cells. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") bool bPeopleCanOpen = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") float OpenAngle = 95.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door") TObjectPtr<UStaticMeshComponent> Mesh;

	virtual void Tick(float DeltaSeconds) override;
	virtual FString GetPrompt(const ANightveilCharacter* Player) const override;
	virtual void Interact(ANightveilCharacter* Player) override;
	virtual FVector GetFocusPoint() const override;
	bool IsOpen() const { return bOpen; }

private:
	void SetOpen(bool bNewOpen);

	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<USceneComponent> Hinge;
	float Angle = 0.f;
	float CloseIn = 0.f;
	float ScanIn = 0.f;
	bool bOpen = false;
	bool bOpenedByPlayer = false;
};

/** Invisible box that does something when the player walks in. Scale the actor to size it. */
UCLASS()
class NIGHTVEIL_API ANightveilZone : public AActor
{
	GENERATED_BODY()

public:
	ANightveilZone();

	/** Story effects when the player enters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") TArray<FString> EnterEffects;
	/** Guards leave the player alone here until trouble starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") bool bPublic = false;
	/** Guards leave an invited guest alone here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") bool bGuestsOnly = false;
	/** Dying brings the player back to the last checkpoint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") bool bCheckpoint = false;
	/** Set when the player carries someone with a matching StoryRole here, for example hask -> hask_delivered. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") FName DeliverRole;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone") FString DeliverFact;

	UPROPERTY(VisibleAnywhere, Category = "Zone") TObjectPtr<UBoxComponent> Box;

	bool Contains(const FVector& Location) const;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool bInside = false;
};

/** Falls when the fact "chandelier_dropped" is set and crushes whoever is below. */
UCLASS()
class NIGHTVEIL_API ANightveilChandelier : public AActor
{
	GENERATED_BODY()

public:
	ANightveilChandelier();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chandelier") float FloorHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chandelier") float CrushRadius = 240.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chandelier") TObjectPtr<UStaticMeshComponent> Mesh;

	virtual void Tick(float DeltaSeconds) override;

private:
	void Crash();
	float Speed = 0.f;
	bool bLanded = false;
};

/** A conversation between people in the level that starts when the player comes near. */
UCLASS()
class NIGHTVEIL_API ANightveilOverheard : public AActor
{
	GENERATED_BODY()

public:
	ANightveilOverheard();

	/** Scene name in story.json. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overheard") FString Scene;
	/** Who speaks, in order of first line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overheard") TArray<TObjectPtr<ANightveilGuard>> Cast;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overheard") float Radius = 1100.f;

	virtual void Tick(float DeltaSeconds) override;

private:
};

/** Put one in a level to run the mission from story.json there. */
UCLASS()
class NIGHTVEIL_API ANightveilMissionDirector : public AActor
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
};
