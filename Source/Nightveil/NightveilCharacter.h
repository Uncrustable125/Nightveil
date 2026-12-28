#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NightveilArmsAnimInstance.h"
#include "NightveilCharacter.generated.h"

class ANightveilGuard;
class UAnimSequence;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FInputActionValue;

/** What the left hand is holding. */
UENUM(BlueprintType)
enum class EOffhand : uint8
{
	Blink,
	Crossbow,
	SleepDart,
	Pistol,
	WindBlast,
	DarkVision
};

struct FGearInfo
{
	EOffhand Gear;
	FString Name;
	FString Hint;
	/** Supply it uses up, or none for powers that use mana. */
	FName Ammo;
};

/**
 * First-person assassin.
 * Movement and input live in NightveilCharacter.cpp; sword, takedowns, Blink and dark vision in NightveilCharacterCombat.cpp;
 * gear wheel, guns, supplies, interaction and checkpoints in NightveilCharacterGear.cpp.
 */
UCLASS()
class NIGHTVEIL_API ANightveilCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ANightveilCharacter();

	// --- Tuning -----------------------------------------------------------------------------
	UPROPERTY(EditAnywhere, Category = "Movement") float WalkSpeed = 430.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SprintSpeed = 720.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SneakSpeed = 240.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SlideSpeed = 1050.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SlideTime = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Movement") float MantleReach = 210.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float LeanDistance = 45.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float LeanAngle = 10.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float LookSensitivity = 1.f;

	UPROPERTY(EditAnywhere, Category = "Combat") float MaxHealth = 100.f;
	UPROPERTY(EditAnywhere, Category = "Combat") float SwordDamage = 35.f;
	UPROPERTY(EditAnywhere, Category = "Combat") float SwordReach = 190.f;
	UPROPERTY(EditAnywhere, Category = "Combat") float ParryWindow = 0.25f;
	UPROPERTY(EditAnywhere, Category = "Combat") float TakedownReach = 190.f;
	UPROPERTY(EditAnywhere, Category = "Combat") float ChokeTime = 1.6f;
	UPROPERTY(EditAnywhere, Category = "Combat") int32 MaxBolts = 10;

	UPROPERTY(EditAnywhere, Category = "Powers") float MaxMana = 100.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float BlinkRange = 1200.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float BlinkTime = 0.14f;
	UPROPERTY(EditAnywhere, Category = "Powers") float BlinkCost = 20.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float DarkVisionCost = 20.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float DarkVisionTime = 10.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float WindBlastCost = 30.f;
	UPROPERTY(EditAnywhere, Category = "Powers") float WindBlastRange = 700.f;

	// --- Actions (bound to input; also callable from Blueprint and tests) ---------------------
	UFUNCTION(BlueprintCallable, Category = "Actions") void SetSprinting(bool bNewSprinting);
	UFUNCTION(BlueprintCallable, Category = "Actions") void ToggleSneak();
	UFUNCTION(BlueprintCallable, Category = "Actions") void JumpOrMantle();
	UFUNCTION(BlueprintCallable, Category = "Actions") bool TryMantle(float MinHeight = 45.f);
	UFUNCTION(BlueprintCallable, Category = "Actions") void SetLean(float Direction);
	UFUNCTION(BlueprintCallable, Category = "Actions") void Attack();
	UFUNCTION(BlueprintCallable, Category = "Actions") void SetBlocking(bool bNewBlocking);
	UFUNCTION(BlueprintCallable, Category = "Actions") void BeginChoke();
	UFUNCTION(BlueprintCallable, Category = "Actions") void EndChoke();
	UFUNCTION(BlueprintCallable, Category = "Actions") void BeginOffhand();
	UFUNCTION(BlueprintCallable, Category = "Actions") void EndOffhand();
	UFUNCTION(BlueprintCallable, Category = "Actions") void SelectOffhand(EOffhand NewOffhand);
	UFUNCTION(BlueprintCallable, Category = "Actions") void ToggleDarkVision();

	void OpenWheel();
	void CloseWheel();
	void CycleGear(int32 Step);
	void PressNumber(int32 Number);
	void PressInteract();
	void ToggleJournal();

	/** Pauses the game and shows Resume, Restart and Quit. */
	void ToggleMenu();
	void CloseMenu();
	void SelectMenuItem(int32 Index);
	void PickMenuItem();
	void SetMenuHovered(bool bHovered) { bMenuHovered = bHovered; }
	bool IsMenuOpen() const { return bMenuOpen; }
	int32 GetMenuIndex() const { return MenuIndex; }
	/** Restart and Quit ask once before they act. */
	bool IsMenuAsking() const { return bMenuAsking; }
	static const TArray<FString>& GetMenuItems();

	void Confirm();
	void DrinkElixir(bool bMana);
	bool BuyUpgrade(int32 Index);
	void TalkTo(ANightveilGuard* Person);
	void Carry(ANightveilGuard* Body);
	void DropCarried();
	void AddSupply(FName Name, int32 Amount);
	void SetCheckpoint(const FTransform& Where);
	void Respawn();
	/** Guards now know who the player is, invitation or not. */
	void BlowCover();

	/** A guard's swing connects. Resolves parry, block or damage. */
	void ReceiveMelee(ANightveilGuard* Guard, float Damage);

	/** Guard that can be silently taken down right now, or null. */
	ANightveilGuard* FindTakedownTarget() const;

	// --- State for HUD, guards and tests ------------------------------------------------------
	bool IsDead() const { return Health <= 0.f; }
	bool IsSprinting() const;
	bool IsSliding() const { return SlideLeft > 0.f; }
	bool IsMantling() const { return bScripted && !bBlinking; }
	bool IsBlinking() const { return bBlinking; }
	bool IsBlocking() const { return bBlocking; }
	bool IsDarkVisionOn() const { return DarkVisionLeft > 0.f; }
	bool IsAimingBlink() const { return bAimingBlink; }
	bool IsChoking() const { return ChokeVictim.IsValid(); }
	float GetChokeProgress() const { return ChokeTime > 0.f ? ChokeElapsed / ChokeTime : 0.f; }
	float GetHealth() const { return Health; }
	float GetMana() const { return Mana; }
	int32 GetBolts() const { return Bolts; }
	EOffhand GetOffhand() const { return Offhand; }
	static const TArray<FGearInfo>& GetGear();
	static const TArray<FString>& GetUpgradeNames();
	bool HasUpgrade(int32 Index) const { return (Upgrades & (1 << Index)) != 0; }
	int32 GetSupply(FName Name) const;
	bool IsWheelOpen() const { return bWheelOpen; }
	int32 GetWheelSlot() const;
	FVector2D GetWheelCursor() const { return WheelCursor; }
	void MoveWheelCursor(const FVector2D& Delta);
	bool IsJournalOpen() const { return bJournalOpen; }
	/** Dialogue, notes, the journal and the results screen take over the controls. */
	bool IsInputBlocked() const;
	/** True while guards have no reason to stop the player: public places, or the party with an invitation. */
	bool IsTolerated() const;
	FString GetFocusPrompt() const;
	ANightveilGuard* GetCarried() const { return Carried.Get(); }
	ANightveilGuard* GetTalkingTo() const { return TalkingTo.Get(); }
	FVector GetEyeLocation() const;
	float GetHurtFlash() const { return HurtFlash; }
	bool ShowHelp() const { return bShowHelp; }
	UNightveilArmsAnimInstance* GetArms() const;
	USkeletalMeshComponent* GetArmsMesh() const { return ArmsMesh; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;

protected:
	virtual void BeginPlay() override;

private:
	// Input handlers
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnLean(const FInputActionValue& Value);
	UInputAction* MakeAction(const TCHAR* Name, bool bAxis2D = false, bool bAxis1D = false);

	// Movement
	void StartSlide();
	void StopSlide();
	void UpdateSpeed();
	void UpdateCamera(float DeltaSeconds);
	void UpdateArms();
	void UpdateFootsteps(float DeltaSeconds);
	void StartScriptedMove(const FVector& Via, const FVector& End, float Duration);
	void UpdateScriptedMove(float DeltaSeconds);
	bool CapsuleFits(const FVector& Location, float HalfHeight) const;

	// Combat and powers
	void StartSlash();
	void ResolveSlash();
	void Takedown(ANightveilGuard* Guard);
	void UpdateChoke(float DeltaSeconds);
	void UpdateBlinkAim();
	bool FindBlinkTarget(FVector& OutLocation) const;
	void Blink();
	void FireCrossbow(bool bDart);
	void FirePistol();
	void CastWindBlast();
	void UpdateFocus();
	void UpdateCover(float DeltaSeconds);
	void UpdatePowers(float DeltaSeconds);
	void SetDarkVision(bool bOn);
	void Hurt(float Damage);
	void Die();

	UAnimSequence* Anim(FName Name) const;
	void PlayArms(FName Name, ENightveilArmMask Mask, float Rate = 1.f);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> ArmsPivot;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USkeletalMeshComponent> ArmsMesh;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Blade;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Crossbow;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> BlinkMarker;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> BlinkLight;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Pistol;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> MuzzleLight;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> InputMapping;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInputAction>> InputActions;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequence>> ArmsAnims;

	TWeakObjectPtr<ANightveilGuard> ChokeVictim;
	TWeakObjectPtr<ANightveilGuard> TakedownVictim;
	TWeakObjectPtr<ANightveilGuard> Carried;
	TWeakObjectPtr<ANightveilGuard> TalkingTo;
	TWeakObjectPtr<AActor> Focus;
	TMap<FName, int32> Supplies;
	FTransform Checkpoint;
	FVector2D WheelCursor = FVector2D::ZeroVector;
	FTimerHandle SlashTimer;
	FTimerHandle TakedownTimer;

	EOffhand Offhand = EOffhand::Blink;
	FVector ScriptStart = FVector::ZeroVector;
	FVector ScriptVia = FVector::ZeroVector;
	FVector ScriptEnd = FVector::ZeroVector;
	FVector BlinkTarget = FVector::ZeroVector;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	FRotator Sway = FRotator::ZeroRotator;
	FVector2D MoveInput = FVector2D::ZeroVector;

	float Health = 100.f;
	float Mana = 100.f;
	float ManaRegenTarget = 100.f;
	float ManaRegenDelay = 0.f;
	float EyeHeight = 168.f;
	float LeanInput = 0.f;
	float LeanAlpha = 0.f;
	float SlideLeft = 0.f;
	float ScriptTime = 0.f;
	float ScriptDuration = 0.f;
	float BlockTime = 0.f;
	float SlashLockLeft = 0.f;
	float ComboResetLeft = 0.f;
	float BusyLeft = 0.f;
	float ReloadLeft = 0.f;
	float ChokeElapsed = 0.f;
	float DarkVisionLeft = 0.f;
	float StepDistance = 0.f;
	float LandDip = 0.f;
	float HurtFlash = 0.f;
	float TimeAlive = 0.f;
	int32 Bolts = 10;
	int32 ComboIndex = 0;
	int32 Upgrades = 0;
	int32 TidestonesFound = 0;
	float CoverCheckIn = 0.f;
	bool bWheelOpen = false;
	bool bJournalOpen = false;
	bool bMenuOpen = false;
	bool bMenuAsking = false;
	bool bMenuHovered = false;
	int32 MenuIndex = 0;
	float MenuCooldown = 0.f;
	bool bInPublic = false;
	bool bInGuestArea = false;
	bool bWantsSprint = false;
	bool bBlocking = false;
	/** Block is held but could not start yet (mid-takedown, climbing). */
	bool bBlockHeld = false;
	bool bScripted = false;
	bool bBlinking = false;
	bool bAimingBlink = false;
	bool bBlinkValid = false;
	bool bSlashQueued = false;
	bool bShowHelp = true;
};
