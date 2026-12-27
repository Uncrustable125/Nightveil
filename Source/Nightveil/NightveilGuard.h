#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/Character.h"
#include "NightveilProps.h"
#include "NightveilGuard.generated.h"

class ANightveilCharacter;
class UAnimSequence;
class UMaterialInterface;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EGuardState : uint8
{
	Patrol,
	Investigate,
	/** Fighting, or fleeing if unarmed. */
	Combat,
	Staggered,
	Grabbed,
	Down
};

UCLASS()
class NIGHTVEIL_API ANightveilGuardController : public AAIController
{
	GENERATED_BODY()
};

/**
 * A person in the world. By default a city guard: patrols, sees and hears the player, investigates, fights.
 * The same class also plays talkers, guests and the target through the Person settings; see ANightveilCivilian.
 */
UCLASS()
class NIGHTVEIL_API ANightveilGuard : public ACharacter, public INightveilInteractable
{
	GENERATED_BODY()

public:
	ANightveilGuard();

	// --- Person -------------------------------------------------------------------------------
	/** Shown in prompts: "Talk to Lord Pell". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") FString DisplayName;
	/** Dialogue in story.json that F starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") FString DialogueId;
	/** Speaker in story.json whose voice is used for shouts. Empty = picked for them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") FString VoiceId;
	/** Story part, for example "hask" for the target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") FName StoryRole;
	/** On the player's side: cannot be hurt, never raises the alarm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") bool bFriendly = false;
	/** Unarmed people run and scream instead of fighting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") bool bArmed = true;
	/** Raises the alarm just from seeing the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") bool bKnowsPlayer = true;
	/** Story effects gained by searching them, for example "key_cell" or "+coins:15". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") TArray<FString> CarriedItems;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Person") FString CarriedLabel;

	/** Material in Content/Nightveil/Materials and hat in Content/Nightveil/Meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Looks") FString Outfit = TEXT("M_Uniform");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Looks") FString Hat = TEXT("SM_GuardCap");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Looks") bool bBroadBuild = false;

	// --- Patrol -------------------------------------------------------------------------------
	/** Patrol route in the guard's local space. Drag the widgets in the level. Empty = stand watch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Patrol", meta = (MakeEditWidget))
	TArray<FVector> PatrolPoints;

	/** What to do at each patrol point: toast, wine, study or empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Patrol") TArray<FName> PatrolActions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Patrol") float PatrolWait = 2.5f;

	/** Where the arrested target is led away to, in local space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard|Patrol", meta = (MakeEditWidget)) FVector ArrestExit = FVector::ZeroVector;

	// --- Senses and combat --------------------------------------------------------------------
	UPROPERTY(EditAnywhere, Category = "Guard|Senses") float SightRange = 2000.f;
	UPROPERTY(EditAnywhere, Category = "Guard|Senses") float SightHalfAngle = 55.f;
	/** Seconds to be fully noticed at point blank while standing. */
	UPROPERTY(EditAnywhere, Category = "Guard|Senses") float NoticeTime = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float MaxHealth = 100.f;
	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float AttackDamage = 20.f;
	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float AttackRange = 190.f;
	/** Time from the start of the swing until it connects. This is the player's parry cue. */
	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float AttackWindup = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float AttackCooldown = 1.6f;
	UPROPERTY(EditAnywhere, Category = "Guard|Combat") float StaggerTime = 1.8f;

	/** Makes everyone within Radius that could hear it react to Location. */
	static void ReportNoise(UWorld* World, const FVector& Location, float Radius);

	// --- State --------------------------------------------------------------------------------
	EGuardState GetState() const { return State; }
	float GetSuspicion() const { return Suspicion; }
	float GetHealth() const { return Health; }
	bool IsActive() const { return State != EGuardState::Down; }
	bool IsCalm() const { return State == EGuardState::Patrol; }
	bool IsArmed() const { return bArmed; }
	bool WasKilled() const { return bKilled; }
	/** Where the body really is; a ragdoll leaves the actor behind. */
	FVector GetBodyLocation() const;

	/** True if Attacker could finish this person in one move: unnoticed from behind or above, or after a parry. */
	bool IsVulnerableTo(const AActor* Attacker) const;

	// --- Things that happen to them -----------------------------------------------------------
	void ReceiveSword(float Damage, const FVector& Direction, AActor* Attacker);
	void ReceiveBolt(float Damage, const FVector& Direction, AActor* Attacker, FName Cause = TEXT("bolt"));
	void ReceiveDart();
	void ReceiveGust(const FVector& Push);
	/** bOpen: parried, so the next sword hit or takedown finishes the guard. A plain flinch is not an opening. */
	void Stagger(float Duration, bool bOpen = false);
	void SetGrabbed(bool bGrabbed, AActor* By);
	void TakeDown(bool bLethal, const FVector& Impulse, FName Cause = TEXT("blade"));
	void HearNoise(const FVector& Location);
	void EnterCombat(bool bAlertOthers = true);
	void SetRevealed(bool bRevealed);
	void PickUpBody();
	void DropBody(const FVector& Location, float Yaw);
	/** Back to the starting post with no memory of the player. Used after the player dies. */
	void Calm();

	/** Plays A_Guard_<Name> on the whole body. Zero seconds = until stopped. */
	void PlayGesture(const FString& Name, float Seconds = 0.f);
	void StopGesture();

	// --- Interaction --------------------------------------------------------------------------
	virtual FString GetPrompt(const ANightveilCharacter* InPlayer) const override;
	virtual void Interact(ANightveilCharacter* InPlayer) override;
	virtual FVector GetFocusPoint() const override;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void SetState(EGuardState NewState);
	bool CanSee(const FVector& Target, const AActor* Subject, float Range) const;
	bool CanSeePlayer() const;
	void UpdateSenses(float DeltaSeconds);
	void LookForBodies(float DeltaSeconds);
	void TickPatrol(float DeltaSeconds);
	void TickInvestigate(float DeltaSeconds);
	void TickCombat(float DeltaSeconds);
	void TickFlee(float DeltaSeconds);
	void OnReachedStop(int32 Index);
	void UpdateArrest();
	/** bBlamePlayer: the player did this with their own hands, so seeing it blows any cover. */
	void AlertWitnesses(bool bBlamePlayer);
	void GiveCarriedItems();
	void GoTo(const FVector& Location, float Speed, float Acceptance = 60.f);
	bool HasArrived() const;
	void StopMoving();
	void FacePlayer(float DeltaSeconds, float Speed);
	void BeginAttack();
	void ResolveAttack();
	void Hurt(float Damage, const FVector& Direction, AActor* Attacker, FName Cause);
	void Bark(const TCHAR* Kind);

	UPROPERTY(VisibleAnywhere, Category = "Guard") TObjectPtr<UStaticMeshComponent> Sword;
	UPROPERTY(VisibleAnywhere, Category = "Guard") TObjectPtr<UStaticMeshComponent> HatMesh;

	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequence>> AttackAnims;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> HitAnim;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RevealMaterial;

	TWeakObjectPtr<ANightveilCharacter> Player;
	TArray<FVector> WorldPatrol;
	FTransform Post;
	FTransform MeshRest;
	FVector LastKnownLocation = FVector::ZeroVector;
	FVector ArrestTarget = FVector::ZeroVector;
	EGuardState State = EGuardState::Patrol;
	FTimerHandle AttackTimer;
	FTimerHandle ActionTimer;
	float Health = 100.f;
	float Suspicion = 0.f;
	float StateTime = 0.f;
	float WaitTime = 0.f;
	float UnseenTime = 0.f;
	float CooldownLeft = 0.f;
	float StaggerLeft = 0.f;
	float RepathIn = 0.f;
	float BodyScanIn = 0.f;
	int32 PatrolIndex = 0;
	int32 PatrolMisses = 0;
	int32 AttackIndex = 0;
	bool bKilled = false;
	bool bOpenToCounter = false;
	bool bSeesPlayer = false;
	bool bTravelling = false;
	bool bBodyFound = false;
	bool bCarried = false;
	bool bSearched = false;
	bool bArrested = false;
};

/** An unarmed person. Harmless unless bKnowsPlayer is set. */
UCLASS()
class NIGHTVEIL_API ANightveilCivilian : public ANightveilGuard
{
	GENERATED_BODY()

public:
	ANightveilCivilian();
};
