// Sword, takedowns, crossbow and supernatural powers for ANightveilCharacter.
#include "NightveilCharacter.h"
#include "Nightveil.h"
#include "NightveilBolt.h"
#include "NightveilGameMode.h"
#include "NightveilGuard.h"
#include "NightveilMission.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

namespace
{
	constexpr float SlashHitDelay = 0.16f;
	constexpr float SlashRecovery = 0.42f;
	constexpr float ReloadTime = 1.1f;
}

// --- Sword --------------------------------------------------------------------------------------

void ANightveilCharacter::Attack()
{
	if (IsInputBlocked())
	{
		// A click moves conversations along and closes notes.
		PressInteract();
		return;
	}
	if (IsDead() || IsChoking() || IsMantling() || BusyLeft > 0.f || bWheelOpen || Carried.IsValid())
	{
		return;
	}
	SetBlocking(false);
	if (ANightveilGuard* Target = FindTakedownTarget())
	{
		Takedown(Target);
		return;
	}
	if (SlashLockLeft > 0.f)
	{
		bSlashQueued = true;
		return;
	}
	StartSlash();
}

void ANightveilCharacter::StartSlash()
{
	static const FName Slashes[] = { TEXT("Slash1"), TEXT("Slash2"), TEXT("Slash3") };
	ComboIndex = ComboResetLeft > 0.f ? (ComboIndex + 1) % 3 : 0;
	ComboResetLeft = 1.1f;
	SlashLockLeft = SlashRecovery;
	PlayArms(Slashes[ComboIndex], ENightveilArmMask::Right);
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Swing"), 0.6f);
	GetWorldTimerManager().SetTimer(SlashTimer, this, &ANightveilCharacter::ResolveSlash, SlashHitDelay, false);
}

void ANightveilCharacter::ResolveSlash()
{
	const FVector Eyes = GetEyeLocation();
	const FVector Forward = Camera->GetForwardVector();

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Slash), false, this);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Eyes + Forward * SwordReach * 0.55f, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(SwordReach * 0.55f), Params);

	TSet<ANightveilGuard*> Struck;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ANightveilGuard* Guard = Cast<ANightveilGuard>(Overlap.GetActor());
		if (!Guard || !Guard->IsActive() || Struck.Contains(Guard))
		{
			continue;
		}
		const FVector To = (Guard->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(GetActorForwardVector(), To) < 0.35f)
		{
			continue;
		}
		FCollisionQueryParams Wall(SCENE_QUERY_STAT(SlashWall), false, this);
		if (GetWorld()->LineTraceTestByObjectType(Eyes, Guard->GetActorLocation() + FVector(0.f, 0.f, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic), Wall))
		{
			continue;
		}
		Struck.Add(Guard);
		Guard->ReceiveSword(SwordDamage, To, this);
	}
}

void ANightveilCharacter::SetBlocking(bool bNewBlocking)
{
	bBlockHeld = bNewBlocking;
	if (bNewBlocking && (IsDead() || IsChoking() || bScripted || BusyLeft > 0.f || Carried.IsValid() || IsInputBlocked()))
	{
		return;
	}
	if (bNewBlocking && !bBlocking)
	{
		BlockTime = 0.f;
		bSlashQueued = false;
		bAimingBlink = false;
	}
	bBlocking = bNewBlocking;
}

void ANightveilCharacter::ReceiveMelee(ANightveilGuard* Guard, float Damage)
{
	if (IsDead() || bBlinking)
	{
		return;
	}
	const FVector To = (Guard->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (bBlocking && FVector::DotProduct(GetActorForwardVector(), To) > 0.3f)
	{
		PlayArms(TEXT("Parry"), ENightveilArmMask::Both);
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Clash"));
		if (BlockTime <= ParryWindow)
		{
			Guard->Stagger(Guard->StaggerTime, true);
		}
		else
		{
			LaunchCharacter(-To * 260.f, true, false);
		}
		return;
	}
	Hurt(Damage);
}

void ANightveilCharacter::Hurt(float Damage)
{
	Health = FMath::Max(0.f, Health - Damage);
	HurtFlash = 1.f;
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Hit"));
	EndChoke();
	if (Health <= 0.f)
	{
		Die();
		return;
	}
	PlayArms(TEXT("HitReact"), ENightveilArmMask::Both);
}

void ANightveilCharacter::Die()
{
	bAimingBlink = false;
	bBlocking = false;
	bSlashQueued = false;
	bJournalOpen = false;
	CloseWheel();
	DropCarried();
	SetDarkVision(false);
	GetWorldTimerManager().ClearTimer(SlashTimer);
	GetWorldTimerManager().ClearTimer(TakedownTimer);
	GetCharacterMovement()->DisableMovement();
	ArmsMesh->SetVisibility(false, true);
	if (ANightveilGameMode* Mode = GetWorld()->GetAuthGameMode<ANightveilGameMode>())
	{
		Mode->RespawnAfterDeath(3.f);
	}
}

// --- Takedowns ----------------------------------------------------------------------------------

ANightveilGuard* ANightveilCharacter::FindTakedownTarget() const
{
	if (IsDead() || IsChoking())
	{
		return nullptr;
	}
	const bool bAirborne = GetCharacterMovement()->IsFalling();
	ANightveilGuard* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		if (!It->IsActive() || !It->IsVulnerableTo(this))
		{
			continue;
		}
		const FVector To = It->GetActorLocation() - GetActorLocation();
		const bool bDrop = bAirborne && To.Z < -80.f && To.Z > -550.f && To.Size2D() < 220.f;
		const bool bFront = FMath::Abs(To.Z) < 110.f && To.Size2D() < TakedownReach
			&& FVector::DotProduct(GetActorForwardVector(), To.GetSafeNormal2D()) > 0.6f;
		if ((!bDrop && !bFront) || To.Size() >= BestDistance)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Takedown), false, this);
		if (!GetWorld()->LineTraceTestByObjectType(GetEyeLocation(), It->GetActorLocation() + FVector(0.f, 0.f, 50.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Best = *It;
			BestDistance = To.Size();
		}
	}
	return Best;
}

void ANightveilCharacter::Takedown(ANightveilGuard* Guard)
{
	const FVector To = Guard->GetActorLocation() - GetActorLocation();
	const bool bDrop = To.Z < -80.f;
	TakedownVictim = Guard;
	Guard->SetGrabbed(true, this);
	BusyLeft = 0.75f;
	bSlashQueued = false;
	PlayArms(TEXT("Assassinate"), ENightveilArmMask::Both);

	// Close the gap so the blade reaches.
	const FVector Flat = To.GetSafeNormal2D();
	const FVector Stand = Guard->GetActorLocation() - Flat * 85.f
		+ FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Guard->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f);
	if (CapsuleFits(Stand, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()))
	{
		StartScriptedMove(FMath::Lerp(GetActorLocation(), Stand, 0.5f), Stand, bDrop ? 0.22f : 0.18f);
	}

	GetWorldTimerManager().SetTimer(TakedownTimer, FTimerDelegate::CreateWeakLambda(this, [this]
	{
		if (TakedownVictim.IsValid())
		{
			UNightveilMission::PlaySound2D(this, TEXT("SFX_Hit"));
			TakedownVictim->TakeDown(true, GetActorForwardVector() * 9000.f);
		}
	}), 0.3f, false);
}

void ANightveilCharacter::BeginChoke()
{
	if (IsChoking() || BusyLeft > 0.f || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	ANightveilGuard* Guard = FindTakedownTarget();
	if (!Guard)
	{
		return;
	}
	SetBlocking(false);
	bAimingBlink = false;
	ChokeVictim = Guard;
	ChokeElapsed = 0.f;
	Guard->SetGrabbed(true, this);
}

void ANightveilCharacter::EndChoke()
{
	if (ChokeVictim.IsValid())
	{
		// Let go too early and the guard fights back.
		ChokeVictim->SetGrabbed(false, this);
	}
	ChokeVictim.Reset();
	ChokeElapsed = 0.f;
}

void ANightveilCharacter::UpdateChoke(float DeltaSeconds)
{
	if (!ChokeVictim.IsValid())
	{
		return;
	}
	ChokeElapsed += DeltaSeconds;
	ANightveilGuard* Guard = ChokeVictim.Get();

	// Pull the victim against the player, facing away.
	const FVector Hold = GetActorLocation() + GetActorForwardVector() * 72.f;
	const FVector Target(Hold.X, Hold.Y, Guard->GetActorLocation().Z);
	Guard->SetActorLocation(FMath::VInterpTo(Guard->GetActorLocation(), Target, DeltaSeconds, 10.f), true);
	Guard->SetActorRotation(FMath::RInterpTo(Guard->GetActorRotation(), FRotator(0.f, GetActorRotation().Yaw, 0.f), DeltaSeconds, 10.f));

	if (ChokeElapsed >= ChokeTime)
	{
		ChokeVictim.Reset();
		ChokeElapsed = 0.f;
		Guard->TakeDown(false, FVector::ZeroVector);
	}
}

// --- Off hand -----------------------------------------------------------------------------------

void ANightveilCharacter::SelectOffhand(EOffhand NewOffhand)
{
	bAimingBlink = false;
	Offhand = NewOffhand;
}

void ANightveilCharacter::BeginOffhand()
{
	if (IsDead() || IsChoking() || bScripted || bBlocking || BusyLeft > 0.f || bWheelOpen || Carried.IsValid() || IsInputBlocked())
	{
		return;
	}
	switch (Offhand)
	{
	case EOffhand::Crossbow: FireCrossbow(false); break;
	case EOffhand::SleepDart: FireCrossbow(true); break;
	case EOffhand::Pistol: FirePistol(); break;
	case EOffhand::WindBlast: CastWindBlast(); break;
	case EOffhand::DarkVision: ToggleDarkVision(); break;
	case EOffhand::Blink:
		if (Mana >= BlinkCost)
		{
			bAimingBlink = true;
			UpdateBlinkAim();
		}
		break;
	}
}

void ANightveilCharacter::EndOffhand()
{
	if (bAimingBlink)
	{
		bAimingBlink = false;
		if (bBlinkValid && !bScripted)
		{
			Blink();
		}
	}
}

void ANightveilCharacter::FireCrossbow(bool bDart)
{
	const FName Ammo = bDart ? TEXT("darts") : TEXT("bolts");
	if (GetSupply(Ammo) <= 0 || ReloadLeft > 0.f)
	{
		return;
	}
	AddSupply(Ammo, -1);
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Crossbow"));
	ReloadLeft = ReloadTime;
	PlayArms(TEXT("CrossbowFire"), ENightveilArmMask::Left);

	// Aim from the eye so the bolt lands on the crosshair.
	const FVector Forward = Camera->GetForwardVector();
	FActorSpawnParameters Params;
	Params.Instigator = this;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ANightveilBolt* Bolt = GetWorld()->SpawnActor<ANightveilBolt>(GetEyeLocation() + Forward * 45.f, Forward.Rotation(), Params))
	{
		Bolt->bSleepDart = bDart;
	}
	ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), 350.f);
}

// --- Blink --------------------------------------------------------------------------------------

bool ANightveilCharacter::FindBlinkTarget(FVector& OutLocation) const
{
	const FVector Eyes = GetEyeLocation();
	const FVector Forward = Camera->GetForwardVector();
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Lift(0.f, 0.f, HalfHeight + 3.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Blink), false, this);
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}

	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eyes, Eyes + Forward * BlinkRange, ECC_Visibility, Params);
	const FVector Aim = bHit ? Hit.ImpactPoint : Eyes + Forward * BlinkRange;

	if (bHit && Hit.ImpactNormal.Z > 0.7f && CapsuleFits(Aim + Lift, HalfHeight))
	{
		OutLocation = Aim + Lift;
		return true;
	}

	// Aiming at a wall just below its top: climb onto the ledge.
	if (bHit && FMath::Abs(Hit.ImpactNormal.Z) < 0.5f)
	{
		const FVector Over = Aim - Hit.ImpactNormal.GetSafeNormal2D() * 45.f;
		FHitResult Ledge;
		if (GetWorld()->LineTraceSingleByChannel(Ledge, Over + FVector(0.f, 0.f, 200.f), Over, ECC_Visibility, Params)
			&& !Ledge.bStartPenetrating && Ledge.ImpactNormal.Z > 0.7f && CapsuleFits(Ledge.ImpactPoint + Lift, HalfHeight))
		{
			OutLocation = Ledge.ImpactPoint + Lift;
			return true;
		}
	}

	// Otherwise the furthest point back along the aim where the body fits, snapped to nearby ground.
	const float Reach = FVector::Dist(Eyes, Aim);
	for (float Distance = Reach - 40.f; Distance > 120.f; Distance -= 30.f)
	{
		FVector Candidate = Eyes + Forward * Distance;
		FHitResult Floor;
		if (GetWorld()->LineTraceSingleByChannel(Floor, Candidate, Candidate - FVector(0.f, 0.f, HalfHeight * 2.f), ECC_Visibility, Params))
		{
			Candidate = Floor.ImpactPoint + Lift;
		}
		if (CapsuleFits(Candidate, HalfHeight))
		{
			OutLocation = Candidate;
			return true;
		}
	}
	return false;
}

void ANightveilCharacter::UpdateBlinkAim()
{
	if (bAimingBlink)
	{
		bBlinkValid = FindBlinkTarget(BlinkTarget);
		BlinkMarker->SetWorldLocation(BlinkTarget - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		BlinkMarker->SetWorldRotation(FRotator(0.f, TimeAlive * 90.f, 0.f));
	}
	const bool bShow = bAimingBlink && bBlinkValid;
	BlinkMarker->SetHiddenInGame(!bShow);
	BlinkLight->SetVisibility(bShow);
}

void ANightveilCharacter::Blink()
{
	if (Mana < BlinkCost)
	{
		return;
	}
	// Like the classic: a single blink refunds itself if you wait, chained blinks do not.
	ManaRegenTarget = ManaRegenDelay > 0.f ? Mana : FMath::Max(Mana, ManaRegenTarget);
	Mana -= BlinkCost;
	ManaRegenDelay = 1.2f;

	StopSlide();
	bBlinking = true;
	UNightveilMission::PlaySound2D(this, TEXT("SFX_Blink"));
	StartScriptedMove(BlinkTarget, BlinkTarget, BlinkTime);
	PlayArms(TEXT("BlinkCast"), ENightveilArmMask::Left);
}

// --- Mana and dark vision -------------------------------------------------------------------------

void ANightveilCharacter::UpdatePowers(float DeltaSeconds)
{
	ManaRegenDelay = FMath::Max(0.f, ManaRegenDelay - DeltaSeconds);
	if (ManaRegenDelay <= 0.f && Mana < ManaRegenTarget)
	{
		Mana = FMath::Min(ManaRegenTarget, Mana + 30.f * DeltaSeconds);
	}
	if (DarkVisionLeft > 0.f)
	{
		DarkVisionLeft -= DeltaSeconds;
		if (DarkVisionLeft <= 0.f)
		{
			SetDarkVision(false);
		}
	}
}

void ANightveilCharacter::ToggleDarkVision()
{
	if (IsDead())
	{
		return;
	}
	if (IsDarkVisionOn())
	{
		SetDarkVision(false);
	}
	else if (Mana >= DarkVisionCost)
	{
		Mana -= DarkVisionCost;
		ManaRegenTarget = FMath::Min(ManaRegenTarget, Mana);
		PlayArms(TEXT("DarkVision"), ENightveilArmMask::Left);
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Sight"));
		SetDarkVision(true);
	}
}

void ANightveilCharacter::SetDarkVision(bool bOn)
{
	DarkVisionLeft = bOn ? DarkVisionTime : 0.f;
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		It->SetRevealed(bOn && It->IsActive());
	}
	FPostProcessSettings& Look = Camera->PostProcessSettings;
	Look.bOverride_ColorSaturation = bOn;
	Look.ColorSaturation = FVector4(0.6f, 0.6f, 0.6f, 1.f);
	Look.bOverride_SceneColorTint = bOn;
	Look.SceneColorTint = FLinearColor(1.f, 0.82f, 0.5f);
	Look.bOverride_VignetteIntensity = bOn;
	Look.VignetteIntensity = 1.1f;
}
