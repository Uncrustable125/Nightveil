// Gear wheel, guns, wind blast, supplies, upgrades, interaction, carrying and checkpoints for ANightveilCharacter.
#include "NightveilCharacter.h"
#include "Nightveil.h"
#include "NightveilGuard.h"
#include "NightveilMission.h"
#include "NightveilProps.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	constexpr float PistolReload = 1.f;
	constexpr float WheelTimeScale = 0.12f;
	constexpr float InteractReach = 240.f;
}

// --- Gear wheel -----------------------------------------------------------------------------------

const TArray<FGearInfo>& ANightveilCharacter::GetGear()
{
	// Wheel order, clockwise from the top. Number keys follow the same order.
	static const TArray<FGearInfo> Gear = {
		{ EOffhand::Blink, TEXT("Blink"), TEXT("Hold to aim, release to travel"), NAME_None },
		{ EOffhand::Crossbow, TEXT("Crossbow"), TEXT("Quiet. Kills the unaware"), TEXT("bolts") },
		{ EOffhand::SleepDart, TEXT("Sleep Darts"), TEXT("Quiet. Knocks out anyone"), TEXT("darts") },
		{ EOffhand::Pistol, TEXT("Pistol"), TEXT("Deadly, and heard for streets"), TEXT("bullets") },
		{ EOffhand::WindBlast, TEXT("Wind Blast"), TEXT("Throws everyone in front of you"), NAME_None },
		{ EOffhand::DarkVision, TEXT("Dark Vision"), TEXT("See people through walls"), NAME_None }
	};
	return Gear;
}

void ANightveilCharacter::OpenWheel()
{
	if (!IsDead() && !IsInputBlocked() && !bWheelOpen)
	{
		bAimingBlink = false;
		bWheelOpen = true;
		WheelCursor = FVector2D::ZeroVector;
		UGameplayStatics::SetGlobalTimeDilation(this, WheelTimeScale);
	}
}

void ANightveilCharacter::CloseWheel()
{
	if (bWheelOpen)
	{
		const int32 Slot = GetWheelSlot();
		bWheelOpen = false;
		UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
		if (GetGear().IsValidIndex(Slot))
		{
			SelectOffhand(GetGear()[Slot].Gear);
		}
	}
}

int32 ANightveilCharacter::GetWheelSlot() const
{
	if (WheelCursor.Size() < 0.35f)
	{
		return INDEX_NONE;
	}
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(WheelCursor.X, WheelCursor.Y));
	const int32 Count = GetGear().Num();
	return ((FMath::RoundToInt32(Angle * Count / 360.f) % Count) + Count) % Count;
}

void ANightveilCharacter::MoveWheelCursor(const FVector2D& Delta)
{
	WheelCursor += Delta;
	if (WheelCursor.Size() > 1.f)
	{
		WheelCursor.Normalize();
	}
}

void ANightveilCharacter::CycleGear(int32 Step)
{
	if (IsInputBlocked())
	{
		return;
	}
	const int32 Count = GetGear().Num();
	const int32 Current = GetGear().IndexOfByPredicate([this](const FGearInfo& G) { return G.Gear == Offhand; });
	SelectOffhand(GetGear()[(Current + Step + Count) % Count].Gear);
}

void ANightveilCharacter::PressNumber(int32 Number)
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (Mission && Mission->InDialogue())
	{
		Mission->Choose(Number - 1);
	}
	else if (bJournalOpen)
	{
		BuyUpgrade(Number - 1);
	}
	else if (GetGear().IsValidIndex(Number - 1) && !IsDead())
	{
		SelectOffhand(GetGear()[Number - 1].Gear);
	}
}

// --- Supplies and upgrades ------------------------------------------------------------------------

int32 ANightveilCharacter::GetSupply(FName Name) const
{
	return Name == TEXT("bolts") ? Bolts : Supplies.FindRef(Name);
}

void ANightveilCharacter::AddSupply(FName Name, int32 Amount)
{
	if (Name == TEXT("bolts"))
	{
		Bolts = FMath::Max(0, Bolts + Amount);
	}
	else
	{
		int32& Count = Supplies.FindOrAdd(Name);
		Count = FMath::Max(0, Count + Amount);
	}
	if (Amount <= 0)
	{
		return;
	}
	if (UNightveilMission* Mission = UNightveilMission::Get(this))
	{
		const FString Label = Name.ToString().Replace(TEXT("_"), TEXT(" "));
		Mission->Toast(FString::Printf(TEXT("+%d %s"), Amount, *Label));
		if (Name == TEXT("tidestones"))
		{
			Mission->Toast(TEXT("Press J to awaken a power"));
			if (++TidestonesFound >= 3)
			{
				Mission->SetFact(TEXT("all_tidestones"));
			}
		}
	}
}

const TArray<FString>& ANightveilCharacter::GetUpgradeNames()
{
	static const TArray<FString> Names = {
		TEXT("Far Blink: travel 40% further"),
		TEXT("True Sight: dark vision lasts twice as long"),
		TEXT("Gale: wind blast knocks people out cold"),
		TEXT("Vitality: 50 more health")
	};
	return Names;
}

bool ANightveilCharacter::BuyUpgrade(int32 Index)
{
	if (!GetUpgradeNames().IsValidIndex(Index) || HasUpgrade(Index) || GetSupply(TEXT("tidestones")) <= 0)
	{
		return false;
	}
	AddSupply(TEXT("tidestones"), -1);
	Upgrades |= 1 << Index;
	switch (Index)
	{
	case 0: BlinkRange *= 1.4f; break;
	case 1: DarkVisionTime *= 2.f; break;
	case 3: MaxHealth += 50.f; Health += 50.f; break;
	default: break;
	}
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Done"));
	return true;
}

void ANightveilCharacter::DrinkElixir(bool bMana)
{
	const FName Name = bMana ? TEXT("mana_elixirs") : TEXT("health_elixirs");
	float& Value = bMana ? Mana : Health;
	const float Max = bMana ? MaxMana : MaxHealth;
	if (IsDead() || IsInputBlocked() || GetSupply(Name) <= 0 || Value >= Max)
	{
		return;
	}
	AddSupply(Name, -1);
	Value = FMath::Min(Max, Value + 60.f);
	ManaRegenTarget = FMath::Max(ManaRegenTarget, Mana);
	PlayArms(TEXT("Drink"), ENightveilArmMask::Left);
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Drink"));
}

// --- Pistol and wind blast ------------------------------------------------------------------------

void ANightveilCharacter::FirePistol()
{
	if (ReloadLeft > 0.f)
	{
		return;
	}
	if (GetSupply(TEXT("bullets")) <= 0)
	{
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Click"));
		return;
	}
	AddSupply(TEXT("bullets"), -1);
	ReloadLeft = PistolReload;
	PlayArms(TEXT("PistolFire"), ENightveilArmMask::Left);
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Gun"));

	MuzzleLight->SetVisibility(true);
	FTimerHandle Flash;
	GetWorldTimerManager().SetTimer(Flash, FTimerDelegate::CreateWeakLambda(this, [this] { MuzzleLight->SetVisibility(false); }), 0.06f, false);

	const FVector Eyes = GetEyeLocation();
	const FVector Forward = Camera->GetForwardVector();
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Pistol), false, this);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByObjectType(Hit, Eyes, Eyes + Forward * 6000.f, FQuat::Identity, Objects, FCollisionShape::MakeSphere(4.f), Params))
	{
		if (ANightveilGuard* Guard = Cast<ANightveilGuard>(Hit.GetActor()))
		{
			Guard->ReceiveBolt(100.f, Forward, this, TEXT("bullet"));
		}
	}
	ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), 2800.f);
}

void ANightveilCharacter::CastWindBlast()
{
	if (Mana < WindBlastCost || ReloadLeft > 0.f)
	{
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Click"));
		return;
	}
	Mana -= WindBlastCost;
	ManaRegenTarget = FMath::Min(ManaRegenTarget, Mana);
	ReloadLeft = 0.6f;
	PlayArms(TEXT("WindCast"), ENightveilArmMask::Left);
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Wind"));

	const FVector Forward = Camera->GetForwardVector();
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - GetActorLocation();
		if (!It->IsActive() || To.Size() > WindBlastRange || FVector::DotProduct(Forward, To.GetSafeNormal()) < 0.55f)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Wind), false, this);
		if (GetWorld()->LineTraceTestByObjectType(GetEyeLocation(), It->GetActorLocation() + FVector(0.f, 0.f, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			continue;
		}
		It->ReceiveGust(To.GetSafeNormal2D() * 1100.f + FVector(0.f, 0.f, 380.f));
		if (HasUpgrade(2) && !It->bFriendly)
		{
			It->TakeDown(false, To.GetSafeNormal2D() * 16000.f + FVector(0.f, 0.f, 8000.f), TEXT("wind"));
		}
	}
	ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), 700.f);
}

// --- Interaction ----------------------------------------------------------------------------------

bool ANightveilCharacter::IsInputBlocked() const
{
	const UNightveilMission* Mission = UNightveilMission::Get(this);
	return bJournalOpen || bMenuOpen || MenuCooldown > 0.f || (Mission && (Mission->InDialogue() || Mission->IsReading() || Mission->IsComplete()));
}

void ANightveilCharacter::UpdateFocus()
{
	Focus.Reset();
	if (IsDead() || IsInputBlocked() || Carried.IsValid() || IsChoking())
	{
		return;
	}
	const FVector Eyes = GetEyeLocation();
	const FVector Forward = Camera->GetForwardVector();
	float BestScore = 0.f;
	auto Consider = [&](AActor* Actor)
	{
		const INightveilInteractable* Thing = Cast<INightveilInteractable>(Actor);
		const FVector To = Thing->GetFocusPoint() - Eyes;
		const float Distance = To.Size();
		const float Facing = FVector::DotProduct(Forward, To.GetSafeNormal());
		const float Score = Facing - Distance * 0.0006f;
		if (Distance > InteractReach || Facing < 0.8f || Score <= BestScore || Thing->GetPrompt(this).IsEmpty())
		{
			return;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Interact), false, this);
		Params.AddIgnoredActor(Actor);
		if (!GetWorld()->LineTraceTestByChannel(Eyes, Thing->GetFocusPoint(), ECC_Visibility, Params))
		{
			BestScore = Score;
			Focus = Actor;
		}
	};
	for (TActorIterator<ANightveilUsable> It(GetWorld()); It; ++It) { Consider(*It); }
	for (TActorIterator<ANightveilDoor> It(GetWorld()); It; ++It) { Consider(*It); }
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It) { Consider(*It); }
}

FString ANightveilCharacter::GetFocusPrompt() const
{
	const INightveilInteractable* Thing = Cast<INightveilInteractable>(Focus.Get());
	return Thing ? Thing->GetPrompt(this) : FString();
}

void ANightveilCharacter::PressInteract()
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (IsDead() || bWheelOpen || bMenuOpen || MenuCooldown > 0.f)
	{
		return;
	}
	if (Mission && Mission->InDialogue())
	{
		Mission->Advance();
		return;
	}
	if (Mission && Mission->IsReading())
	{
		Mission->CloseNote();
		return;
	}
	if (IsInputBlocked())
	{
		return;
	}
	if (Carried.IsValid())
	{
		DropCarried();
		return;
	}
	if (INightveilInteractable* Thing = Cast<INightveilInteractable>(Focus.Get()))
	{
		PlayArms(TEXT("Reach"), ENightveilArmMask::Left);
		Thing->Interact(this);
		return;
	}
	BeginChoke();
}

void ANightveilCharacter::ToggleJournal()
{
	const UNightveilMission* Mission = UNightveilMission::Get(this);
	if (bJournalOpen || (Mission && Mission->IsRunning() && !IsDead() && !IsInputBlocked() && !bWheelOpen))
	{
		bJournalOpen = !bJournalOpen;
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Page"), 0.7f);
	}
}

void ANightveilCharacter::Confirm()
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (bMenuOpen || MenuCooldown > 0.f)
	{
		return;
	}
	if (Mission && Mission->IsComplete() && !Mission->InDialogue())
	{
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
	}
	else
	{
		PressInteract();
	}
}

void ANightveilCharacter::TalkTo(ANightveilGuard* Person)
{
	if (UNightveilMission* Mission = UNightveilMission::Get(this))
	{
		bAimingBlink = false;
		SetBlocking(false);
		TalkingTo = Person;
		Mission->StartDialogue(Person->DialogueId, Person);
	}
}

// --- Carrying -------------------------------------------------------------------------------------

void ANightveilCharacter::Carry(ANightveilGuard* Body)
{
	if (!Carried.IsValid() && Body && !Body->IsActive())
	{
		SetBlocking(false);
		bAimingBlink = false;
		Carried = Body;
		Body->PickUpBody();
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Thud"), 0.4f);
	}
}

void ANightveilCharacter::DropCarried()
{
	if (ANightveilGuard* Body = Carried.Get())
	{
		Carried.Reset();
		// In front if there is room, otherwise right here.
		FVector Where = GetActorLocation() + GetActorForwardVector() * 85.f;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Drop), false, this);
		if (GetWorld()->LineTraceTestByChannel(GetActorLocation(), Where + GetActorForwardVector() * 30.f, ECC_Visibility, Params))
		{
			Where = GetActorLocation();
		}
		Where.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 96.f;
		Body->DropBody(Where, GetActorRotation().Yaw);
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Thud"), 0.6f);
	}
}

// --- Cover and checkpoints ------------------------------------------------------------------------

void ANightveilCharacter::UpdateCover(float DeltaSeconds)
{
	CoverCheckIn -= DeltaSeconds;
	if (CoverCheckIn > 0.f)
	{
		return;
	}
	CoverCheckIn = 0.2f;
	bInPublic = bInGuestArea = false;
	for (TActorIterator<ANightveilZone> It(GetWorld()); It; ++It)
	{
		if ((It->bPublic || It->bGuestsOnly) && It->Contains(GetActorLocation()))
		{
			bInPublic |= It->bPublic;
			bInGuestArea |= It->bGuestsOnly;
		}
	}
}

bool ANightveilCharacter::IsTolerated() const
{
	const UNightveilMission* Mission = UNightveilMission::Get(this);
	return Mission && !Carried.IsValid() && !IsChoking() && !Mission->HasFact(TEXT("cover_blown"))
		&& (bInPublic || (bInGuestArea && Mission->HasFact(TEXT("welcome"))));
}

void ANightveilCharacter::BlowCover()
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (Mission && (bInPublic || bInGuestArea) && !Mission->HasFact(TEXT("cover_blown")))
	{
		if (Mission->HasFact(TEXT("welcome")))
		{
			Mission->Toast(TEXT("Your cover is blown"));
		}
		Mission->SetFact(TEXT("cover_blown"));
	}
}

void ANightveilCharacter::SetCheckpoint(const FTransform& Where)
{
	Checkpoint = Where;
}

void ANightveilCharacter::Respawn()
{
	Health = MaxHealth;
	HurtFlash = 0.f;
	MoveInput = FVector2D::ZeroVector;
	if (bIsCrouched)
	{
		UnCrouch();
	}
	SetActorLocation(Checkpoint.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (GetController())
	{
		GetController()->SetControlRotation(FRotator(0.f, Checkpoint.Rotator().Yaw, 0.f));
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	ArmsMesh->SetVisibility(true, true);
	PlayArms(TEXT("Equip"), ENightveilArmMask::Right);
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		It->Calm();
	}
}
