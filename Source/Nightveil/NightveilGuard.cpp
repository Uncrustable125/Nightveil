#include "NightveilGuard.h"
#include "Nightveil.h"
#include "NightveilCharacter.h"
#include "NightveilGrip.h"
#include "NightveilMission.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace
{
	constexpr float WalkSpeed = 170.f;
	constexpr float SearchSpeed = 260.f;
	constexpr float ChaseSpeed = 470.f;
	const FName SlotName(TEXT("DefaultSlot"));

	template <typename T>
	T* LoadNamed(const TCHAR* Folder, const FString& Name)
	{
		return Name.IsEmpty() ? nullptr : LoadObject<T>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), Folder, *Name, *Name));
	}
}

ANightveilGuard::ANightveilGuard()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = ANightveilGuardController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;

	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 420.f, 0.f);
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxAcceleration = 1200.f;
	// Lets the stock animation blueprint see acceleration and pick walk/run.
	Move->GetNavMovementProperties()->bUseAccelerationForPaths = true;

	Sword = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sword"));
	Sword->SetupAttachment(GetMesh(), TEXT("hand_r"));
	Sword->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	HatMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	HatMesh->SetupAttachment(GetMesh(), TEXT("head"));
	HatMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

ANightveilCivilian::ANightveilCivilian()
{
	bArmed = false;
	bKnowsPlayer = false;
	Outfit = TEXT("M_Cloth");
	Hat = FString();
}

void ANightveilGuard::BeginPlay()
{
	Super::BeginPlay();

	Health = MaxHealth;
	Post = GetActorTransform();
	MeshRest = GetMesh()->GetRelativeTransform();
	ArrestTarget = Post.TransformPosition(ArrestExit);
	for (const FVector& Point : PatrolPoints)
	{
		WorldPatrol.Add(Post.TransformPosition(Point));
	}

	if (!GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetSkeletalMesh(LoadNamed<USkeletalMesh>(TEXT("/Game/Characters/Mannequins/Meshes"), bBroadBuild ? TEXT("SKM_Manny_Simple") : TEXT("SKM_Quinn_Simple")));
	}
	if (UMaterialInterface* Cloth = LoadNamed<UMaterialInterface>(TEXT("/Game/Nightveil/Materials"), Outfit))
	{
		for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i) { GetMesh()->SetMaterial(i, Cloth); }
	}
	if (!GetMesh()->GetAnimInstance())
	{
		GetMesh()->SetAnimInstanceClass(LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")));
	}

	const USkeletalMesh* Body = GetMesh()->GetSkeletalMeshAsset();
	if (bArmed && !Sword->GetStaticMesh())
	{
		Sword->SetStaticMesh(LoadNamed<UStaticMesh>(TEXT("/Game/Nightveil/Meshes"), TEXT("SM_GuardSword")));
	}
	Sword->SetRelativeTransform(NightveilGrip::Get(Body, true));
	if (UStaticMesh* HatAsset = LoadNamed<UStaticMesh>(TEXT("/Game/Nightveil/Meshes"), Hat))
	{
		// Hats are modelled upright around the top of the head; undo the head bone's own rotation.
		const FTransform Head = Body ? NightveilGrip::ComponentSpace(Body->GetRefSkeleton(), TEXT("head")) : FTransform::Identity;
		const FTransform Upright(FQuat::Identity, Head.GetLocation() + FVector(0.f, 1.5f, 12.f));
		HatMesh->SetStaticMesh(HatAsset);
		HatMesh->SetRelativeTransform(Upright.GetRelativeTransform(Head));
		HatMesh->SetRelativeScale3D(FVector(0.9f));
	}

	for (int32 i = 1; i <= 3; ++i)
	{
		if (UAnimSequence* Anim = LoadNamed<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack"), FString::Printf(TEXT("MM_Attack_0%d"), i)))
		{
			AttackAnims.Add(Anim);
		}
	}
	HitAnim = LoadNamed<UAnimSequence>(TEXT("/Game/Nightveil/Animations/Guard"), TEXT("A_Guard_Stagger"));
	RevealMaterial = LoadNamed<UMaterialInterface>(TEXT("/Game/Nightveil/Materials"), TEXT("M_DarkVision"));
}

void ANightveilGuard::SetState(EGuardState NewState)
{
	if (State == NewState || State == EGuardState::Down)
	{
		return;
	}
	State = NewState;
	StateTime = 0.f;
	RepathIn = 0.f;
	bTravelling = false;
	GetWorldTimerManager().ClearTimer(AttackTimer);
	GetCharacterMovement()->bOrientRotationToMovement = NewState != EGuardState::Combat || !bArmed;
	if (NewState != EGuardState::Patrol)
	{
		StopGesture();
		GetWorldTimerManager().ClearTimer(ActionTimer);
	}
}

void ANightveilGuard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (State == EGuardState::Down)
	{
		return;
	}
	if (!Player.IsValid())
	{
		Player = Cast<ANightveilCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	}
	if (StoryRole == TEXT("hask"))
	{
		UpdateArrest();
	}

	StateTime += DeltaSeconds;
	CooldownLeft = FMath::Max(0.f, CooldownLeft - DeltaSeconds);

	switch (State)
	{
	case EGuardState::Patrol:
		UpdateSenses(DeltaSeconds);
		if (State == EGuardState::Patrol) { TickPatrol(DeltaSeconds); }
		break;
	case EGuardState::Investigate:
		UpdateSenses(DeltaSeconds);
		if (State == EGuardState::Investigate) { TickInvestigate(DeltaSeconds); }
		break;
	case EGuardState::Combat:
		if (bArmed) { TickCombat(DeltaSeconds); } else { TickFlee(DeltaSeconds); }
		break;
	case EGuardState::Staggered:
		StaggerLeft -= DeltaSeconds;
		if (StaggerLeft <= 0.f)
		{
			SetState(EGuardState::Combat);
		}
		break;
	default:
		break;
	}
}

void ANightveilGuard::Bark(const TCHAR* Kind)
{
	if (UNightveilMission* Mission = UNightveilMission::Get(this))
	{
		Mission->Bark(this, Kind);
	}
}

// --- Senses ---------------------------------------------------------------------------------------

bool ANightveilGuard::CanSee(const FVector& Target, const AActor* Subject, float Range) const
{
	const FVector Eyes = GetActorLocation() + FVector(0.f, 0.f, 70.f);
	const FVector To = Target - Eyes;
	if (To.Size() > Range)
	{
		return false;
	}
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(State == EGuardState::Combat ? 100.f : SightHalfAngle));
	if (FVector::DotProduct(GetActorForwardVector(), To.GetSafeNormal2D()) < CosLimit)
	{
		return false;
	}
	// People rarely look up: galleries and roofs close above them are good places to hide until a fight starts.
	if (State != EGuardState::Combat && To.Z > 200.f && To.Z > To.Size2D() * 0.45f)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GuardSight), false, this);
	Params.AddIgnoredActor(Subject);
	return !GetWorld()->LineTraceTestByChannel(Eyes, Target, ECC_Visibility, Params);
}

bool ANightveilGuard::CanSeePlayer() const
{
	// Seen if either the head or the body is visible, so leaning exposes less than stepping out.
	return Player.IsValid() && !Player->IsDead()
		&& (CanSee(Player->GetEyeLocation(), Player.Get(), SightRange) || CanSee(Player->GetActorLocation(), Player.Get(), SightRange));
}

void ANightveilGuard::UpdateSenses(float DeltaSeconds)
{
	if (bFriendly)
	{
		return;
	}
	LookForBodies(DeltaSeconds);
	if (State != EGuardState::Patrol && State != EGuardState::Investigate)
	{
		return;
	}

	bSeesPlayer = bKnowsPlayer && Player.IsValid() && !Player->IsTolerated() && CanSeePlayer();
	if (bSeesPlayer)
	{
		const float Distance = FVector::Dist(GetActorLocation(), Player->GetActorLocation());
		const float Range = FMath::GetMappedRangeValueClamped(FVector2D(250.f, SightRange), FVector2D(1.f, 0.12f), Distance);
		const float Posture = Player->bIsCrouched ? 0.5f : 1.f;
		Suspicion += DeltaSeconds * Range * Posture / FMath::Max(NoticeTime, 0.01f);
		LastKnownLocation = Player->GetActorLocation();
		if (Suspicion >= 1.f)
		{
			EnterCombat();
		}
		else if (Suspicion > 0.45f && State == EGuardState::Patrol && bArmed)
		{
			SetState(EGuardState::Investigate);
			Bark(TEXT("notice"));
		}
	}
	else
	{
		Suspicion = FMath::Max(0.f, Suspicion - DeltaSeconds * (State == EGuardState::Investigate ? 0.06f : 0.2f));
	}
}

void ANightveilGuard::LookForBodies(float DeltaSeconds)
{
	BodyScanIn -= DeltaSeconds;
	if (BodyScanIn > 0.f)
	{
		return;
	}
	BodyScanIn = FMath::FRandRange(0.35f, 0.5f);
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		if (It->IsActive() || It->bBodyFound || It->bCarried || !CanSee(It->GetBodyLocation() + FVector(0.f, 0.f, 25.f), *It, 1300.f))
		{
			continue;
		}
		It->bBodyFound = true;
		if (UNightveilMission* Mission = UNightveilMission::Get(this))
		{
			Mission->NoteBodyFound();
		}
		if (!bArmed)
		{
			EnterCombat();
			return;
		}
		Bark(TEXT("body"));
		const FVector Where = It->GetBodyLocation();
		for (TActorIterator<ANightveilGuard> Other(GetWorld()); Other; ++Other)
		{
			if (Other->bArmed && FVector::Dist(Other->GetActorLocation(), Where) < 1400.f)
			{
				Other->HearNoise(Where);
			}
		}
		return;
	}
}

void ANightveilGuard::HearNoise(const FVector& Location)
{
	if (bFriendly || !bArmed)
	{
		return;
	}
	if (State == EGuardState::Patrol || State == EGuardState::Investigate)
	{
		if (State == EGuardState::Patrol)
		{
			Bark(TEXT("noise"));
		}
		LastKnownLocation = Location;
		Suspicion = FMath::Max(Suspicion, 0.5f);
		WaitTime = 4.f;
		SetState(EGuardState::Investigate);
	}
}

void ANightveilGuard::ReportNoise(UWorld* World, const FVector& Location, float Radius)
{
	for (TActorIterator<ANightveilGuard> It(World); It; ++It)
	{
		const FVector Ears = It->GetActorLocation();
		if (FVector::Dist(Ears, Location) > Radius)
		{
			continue;
		}
		// Walls halve how far sound carries.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GuardHearing), false, *It);
		const bool bMuffled = World->LineTraceTestByObjectType(Location + FVector(0.f, 0.f, 30.f), Ears, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		if (bMuffled && FVector::Dist(Ears, Location) >= Radius * 0.5f)
		{
			continue;
		}
		// Gunshots and crashes send bystanders running; footsteps do not.
		if (!It->bArmed && Radius >= 1500.f)
		{
			It->EnterCombat(false);
		}
		It->HearNoise(Location);
	}
}

// --- Movement -------------------------------------------------------------------------------------

void ANightveilGuard::GoTo(const FVector& Location, float Speed, float Acceptance)
{
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->MoveToLocation(Location, Acceptance);
	}
}

bool ANightveilGuard::HasArrived() const
{
	const AAIController* AI = Cast<AAIController>(GetController());
	return !AI || AI->GetMoveStatus() == EPathFollowingStatus::Idle;
}

void ANightveilGuard::StopMoving()
{
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
}

void ANightveilGuard::TickPatrol(float DeltaSeconds)
{
	// Hold still and face the player while talking.
	const UNightveilMission* Mission = UNightveilMission::Get(this);
	if (Mission && Mission->InDialogue() && Player.IsValid() && Player->GetTalkingTo() == this)
	{
		StopMoving();
		bTravelling = false;
		FacePlayer(DeltaSeconds, 240.f);
		return;
	}
	if (!HasArrived())
	{
		return;
	}
	if (bTravelling)
	{
		bTravelling = false;
		// Stopped short: something was in the way, or the level had only just loaded. Try again before giving up on this stop.
		if (FVector::Dist2D(GetActorLocation(), WorldPatrol[PatrolIndex]) > 200.f && ++PatrolMisses < 8)
		{
			WaitTime = 0.7f;
			return;
		}
		PatrolMisses = 0;
		OnReachedStop(PatrolIndex);
		PatrolIndex = (PatrolIndex + 1) % FMath::Max(WorldPatrol.Num(), 1);
		return;
	}
	WaitTime -= DeltaSeconds;
	if (WorldPatrol.IsEmpty())
	{
		if (FVector::DistSquared2D(GetActorLocation(), Post.GetLocation()) > FMath::Square(90.f) && WaitTime <= 0.f)
		{
			WaitTime = 2.f;
			GoTo(Post.GetLocation(), WalkSpeed, 20.f);
			return;
		}
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Post.Rotator(), DeltaSeconds, 180.f));
		return;
	}
	if (WaitTime <= 0.f)
	{
		GoTo(WorldPatrol[PatrolIndex], WalkSpeed);
		WaitTime = PatrolWait;
		bTravelling = true;
	}
}

void ANightveilGuard::OnReachedStop(int32 Index)
{
	WaitTime = PatrolWait;
	const FName Action = PatrolActions.IsValidIndex(Index) ? PatrolActions[Index] : NAME_None;
	UNightveilMission* Mission = UNightveilMission::Get(this);
	// Only act if really there; a blocked path also counts as "arrived".
	if (Action.IsNone() || !Mission || !WorldPatrol.IsValidIndex(Index) || FVector::Dist(GetActorLocation(), WorldPatrol[Index]) > 200.f)
	{
		return;
	}
	if (Action == TEXT("wine"))
	{
		PlayGesture(TEXT("Drink"), 3.f);
		const bool bPoisoned = Mission->HasFact(TEXT("wine_poisoned"));
		Mission->PlayScene(bPoisoned ? TEXT("hask_poisoned") : TEXT("hask_wine"), { this });
		if (bPoisoned)
		{
			GetWorldTimerManager().SetTimer(ActionTimer, FTimerDelegate::CreateWeakLambda(this, [this] { TakeDown(true, FVector::ZeroVector, TEXT("poison")); }), 3.2f, false);
		}
	}
	else if (Action == TEXT("toast"))
	{
		Mission->PlayScene(TEXT("hask_toast"), { this });
	}
	else if (Action == TEXT("study"))
	{
		Mission->PlayScene(TEXT("hask_study"), { this });
	}
}

void ANightveilGuard::UpdateArrest()
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (bArrested)
	{
		if (StateTime > 10.f && (FVector::Dist2D(GetActorLocation(), ArrestTarget) < 200.f || StateTime > 120.f))
		{
			Destroy();
		}
		return;
	}
	if (!Mission || !Mission->HasFact(TEXT("hask_exposed")) || State == EGuardState::Grabbed)
	{
		return;
	}
	SetState(EGuardState::Patrol);
	StateTime = 0.f;
	bArrested = true;
	bFriendly = true;
	Suspicion = 0.f;
	StopGesture();
	StopMoving();
	TArray<TWeakObjectPtr<ANightveilGuard>> Cast;
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		if (It->StoryRole == TEXT("wren")) { Cast.Add(*It); }
	}
	Cast.Add(this);
	Mission->PlayScene(TEXT("hask_arrested"), Cast);
	WorldPatrol = { ArrestTarget };
	PatrolActions.Reset();
	PatrolIndex = 0;
	bTravelling = false;
	WaitTime = 8.f;
}

void ANightveilGuard::TickInvestigate(float DeltaSeconds)
{
	// A moment of "what was that?", then walk over, look around, give up.
	if (StateTime < 0.8f)
	{
		StopMoving();
		const FRotator Want(0.f, (LastKnownLocation - GetActorLocation()).Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Want, DeltaSeconds, 240.f));
		WaitTime = 4.f;
		return;
	}
	RepathIn -= DeltaSeconds;
	if (RepathIn <= 0.f && FVector::Dist2D(GetActorLocation(), LastKnownLocation) > 120.f && WaitTime >= 4.f)
	{
		GoTo(LastKnownLocation, SearchSpeed);
		RepathIn = 1.f;
	}
	else if (HasArrived())
	{
		WaitTime -= DeltaSeconds;
		AddActorWorldRotation(FRotator(0.f, FMath::Sin(StateTime * 1.4f) * 70.f * DeltaSeconds, 0.f));
	}
	if (WaitTime <= 0.f || StateTime > 25.f)
	{
		WaitTime = 0.f;
		SetState(EGuardState::Patrol);
		Bark(TEXT("calm"));
	}
}

void ANightveilGuard::FacePlayer(float DeltaSeconds, float Speed)
{
	const FRotator Want(0.f, (Player->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Want, DeltaSeconds, Speed));
}

// --- Fighting and fleeing -------------------------------------------------------------------------

void ANightveilGuard::TickCombat(float DeltaSeconds)
{
	if (!Player.IsValid() || Player->IsDead())
	{
		StopMoving();
		return;
	}

	bSeesPlayer = CanSeePlayer();
	UnseenTime = bSeesPlayer ? 0.f : UnseenTime + DeltaSeconds;
	if (UnseenTime < 0.6f)
	{
		LastKnownLocation = Player->GetActorLocation();
	}
	if (UnseenTime > 4.f)
	{
		Suspicion = 0.6f;
		UnseenTime = 0.f;
		SetState(EGuardState::Investigate);
		Bark(TEXT("lost"));
		return;
	}

	// Committed to a swing: turn slowly so a sidestep can dodge it.
	if (GetWorldTimerManager().IsTimerActive(AttackTimer))
	{
		FacePlayer(DeltaSeconds, 90.f);
		return;
	}

	const float Distance = FVector::Dist(GetActorLocation(), Player->GetActorLocation());
	if (bSeesPlayer)
	{
		FacePlayer(DeltaSeconds, 360.f);
	}
	else if (GetVelocity().SizeSquared2D() > 100.f)
	{
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, GetVelocity().Rotation().Yaw, 0.f), DeltaSeconds, 360.f));
	}

	if (Distance < AttackRange && bSeesPlayer)
	{
		StopMoving();
		if (CooldownLeft <= 0.f)
		{
			BeginAttack();
		}
		return;
	}
	RepathIn -= DeltaSeconds;
	if (RepathIn <= 0.f)
	{
		GoTo(LastKnownLocation, ChaseSpeed, 90.f);
		RepathIn = 0.3f;
	}
}

void ANightveilGuard::TickFlee(float DeltaSeconds)
{
	RepathIn -= DeltaSeconds;
	if (StateTime < 7.f && RepathIn <= 0.f && Player.IsValid())
	{
		RepathIn = 1.5f;
		const FVector Away = (GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
		FNavLocation Target;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		if (Nav && Nav->GetRandomReachablePointInRadius(GetActorLocation() + Away * 500.f, 500.f, Target))
		{
			GoTo(Target.Location, ChaseSpeed * 0.9f);
		}
	}
	else if (StateTime >= 7.f && HasArrived())
	{
		PlayGesture(TEXT("Cower"), 12.f);
	}
	if (StateTime > 20.f)
	{
		StopGesture();
		Suspicion = 0.f;
		WaitTime = 0.f;
		SetState(EGuardState::Patrol);
	}
}

void ANightveilGuard::BeginAttack()
{
	CooldownLeft = AttackCooldown;
	if (!AttackAnims.IsEmpty() && GetMesh()->GetAnimInstance())
	{
		GetMesh()->GetAnimInstance()->PlaySlotAnimationAsDynamicMontage(AttackAnims[AttackIndex++ % AttackAnims.Num()], SlotName, 0.12f, 0.2f);
	}
	UNightveilMission::PlaySound(this, TEXT("SFX_Swing"), GetActorLocation(), 0.7f);
	GetWorldTimerManager().SetTimer(AttackTimer, this, &ANightveilGuard::ResolveAttack, AttackWindup, false);
}

void ANightveilGuard::ResolveAttack()
{
	if (State != EGuardState::Combat || !Player.IsValid())
	{
		return;
	}
	const FVector To = Player->GetActorLocation() - GetActorLocation();
	if (To.Size() < AttackRange + 40.f && FVector::DotProduct(GetActorForwardVector(), To.GetSafeNormal2D()) > 0.5f)
	{
		Player->ReceiveMelee(this, AttackDamage);
	}
}

void ANightveilGuard::EnterCombat(bool bAlertOthers)
{
	if (bFriendly || State == EGuardState::Down || State == EGuardState::Grabbed || State == EGuardState::Combat || State == EGuardState::Staggered)
	{
		return;
	}
	Suspicion = 1.f;
	UnseenTime = 0.f;
	if (Player.IsValid())
	{
		LastKnownLocation = Player->GetActorLocation();
		if (bArmed)
		{
			Player->BlowCover();
		}
	}
	SetState(EGuardState::Combat);
	CooldownLeft = 0.5f;
	Bark(bArmed ? TEXT("alert") : TEXT("scream"));
	if (UNightveilMission* Mission = UNightveilMission::Get(this); Mission && bArmed)
	{
		Mission->NoteSpotted();
		UE_LOG(LogNightveil, Log, TEXT("%s spotted the player from %s"), *GetName(), *GetActorLocation().ToCompactString());
	}
	if (bAlertOthers)
	{
		for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
		{
			if (*It != this && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 1200.f)
			{
				It->HearNoise(LastKnownLocation);
				// Bystanders run as soon as swords are out.
				if (!It->bArmed && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 900.f)
				{
					It->EnterCombat(false);
				}
			}
		}
	}
}

// --- Taking hits ----------------------------------------------------------------------------------

bool ANightveilGuard::IsVulnerableTo(const AActor* Attacker) const
{
	if (bFriendly)
	{
		return false;
	}
	if (State == EGuardState::Staggered)
	{
		return bOpenToCounter;
	}
	if (State != EGuardState::Patrol && State != EGuardState::Investigate)
	{
		// Someone running away can always be caught from behind.
		if (bArmed || State != EGuardState::Combat)
		{
			return false;
		}
	}
	const FVector To = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const bool bBehind = FVector::DotProduct(GetActorForwardVector(), To) < 0.1f;
	const bool bAbove = Attacker->GetActorLocation().Z - GetActorLocation().Z > 120.f;
	return bBehind || bAbove;
}

void ANightveilGuard::AlertWitnesses(bool bBlamePlayer)
{
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->IsActive() && !It->bFriendly && It->State != EGuardState::Grabbed && It->CanSee(GetBodyLocation() + FVector(0.f, 0.f, 40.f), this, 1500.f))
		{
			const bool bCaught = bBlamePlayer && It->CanSeePlayer();
			if (bCaught)
			{
				It->Player->BlowCover();
			}
			if (!It->bArmed || bCaught)
			{
				It->EnterCombat();
			}
			else
			{
				It->HearNoise(GetBodyLocation());
			}
		}
	}
}

void ANightveilGuard::Hurt(float Damage, const FVector& Direction, AActor* Attacker, FName Cause)
{
	if (State == EGuardState::Down || bFriendly)
	{
		return;
	}
	Health -= Damage;
	UNightveilMission::PlaySound(this, TEXT("SFX_Hit"), GetActorLocation());
	if (Health <= 0.f)
	{
		TakeDown(true, Direction * 22000.f + FVector(0.f, 0.f, 6000.f), Cause);
		return;
	}
	Bark(TEXT("hurt"));
	EnterCombat();
	Stagger(0.35f);
	AlertWitnesses(true);
	LaunchCharacter(Direction.GetSafeNormal2D() * 220.f, true, false);
}

void ANightveilGuard::ReceiveSword(float Damage, const FVector& Direction, AActor* Attacker)
{
	// A parried guard is wide open: the follow-up always kills.
	Hurt(State == EGuardState::Staggered && bOpenToCounter ? Health : Damage, Direction, Attacker, TEXT("blade"));
}

void ANightveilGuard::ReceiveBolt(float Damage, const FVector& Direction, AActor* Attacker, FName Cause)
{
	const bool bUnaware = State == EGuardState::Patrol || State == EGuardState::Investigate;
	Hurt(bUnaware ? Health : Damage, Direction, Attacker, Cause);
}

void ANightveilGuard::ReceiveDart()
{
	if (!bFriendly)
	{
		TakeDown(false, FVector::ZeroVector, TEXT("dart"));
	}
}

void ANightveilGuard::ReceiveGust(const FVector& Push)
{
	if (State == EGuardState::Down || bFriendly)
	{
		return;
	}
	EnterCombat();
	Stagger(2.f, true);
	LaunchCharacter(Push, true, true);
}

void ANightveilGuard::Stagger(float Duration, bool bOpen)
{
	if (State == EGuardState::Down || State == EGuardState::Grabbed)
	{
		return;
	}
	StopMoving();
	SetState(EGuardState::Staggered);
	StaggerLeft = Duration;
	bOpenToCounter = bOpen;
	CooldownLeft = FMath::Max(CooldownLeft, 0.6f);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		if (HitAnim)
		{
			Anim->PlaySlotAnimationAsDynamicMontage(HitAnim, SlotName, 0.06f, 0.2f, HitAnim->GetPlayLength() / FMath::Max(Duration, 0.3f));
		}
		else
		{
			Anim->StopAllMontages(0.1f);
		}
	}
}

void ANightveilGuard::SetGrabbed(bool bGrabbed, AActor* By)
{
	if (State == EGuardState::Down)
	{
		return;
	}
	if (bGrabbed)
	{
		StopMoving();
		GetCharacterMovement()->StopMovementImmediately();
		SetState(EGuardState::Grabbed);
	}
	else if (State == EGuardState::Grabbed)
	{
		State = EGuardState::Patrol;
		EnterCombat();
	}
}

FVector ANightveilGuard::GetBodyLocation() const
{
	return State == EGuardState::Down && !bCarried ? GetMesh()->GetSocketLocation(TEXT("pelvis")) : GetActorLocation();
}

void ANightveilGuard::TakeDown(bool bLethal, const FVector& Impulse, FName Cause)
{
	if (State == EGuardState::Down)
	{
		return;
	}
	StopMoving();
	StopGesture();
	SetState(EGuardState::Down);
	bKilled = bLethal;
	Suspicion = 0.f;
	Health = bLethal ? 0.f : Health;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetAllBodiesSimulatePhysics(true);
	GetMesh()->AddImpulse(Impulse, TEXT("spine_03"));
	UNightveilMission::PlaySound(this, TEXT("SFX_Thud"), GetActorLocation());
	UE_LOG(LogNightveil, Log, TEXT("%s is down (%s, %s)"), *GetName(), bLethal ? TEXT("killed") : TEXT("unconscious"), *Cause.ToString());

	if (UNightveilMission* Mission = UNightveilMission::Get(this))
	{
		Mission->NotePersonDown(this, bLethal, Cause);
	}
	if (Player.IsValid() && FVector::Dist(Player->GetActorLocation(), GetActorLocation()) < 350.f)
	{
		GiveCarriedItems();
	}
	AlertWitnesses(Cause != TEXT("poison") && Cause != TEXT("chandelier"));
}

void ANightveilGuard::GiveCarriedItems()
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (!bSearched && !CarriedItems.IsEmpty() && Mission)
	{
		Mission->Apply(CarriedItems);
		if (!CarriedLabel.IsEmpty())
		{
			Mission->Toast(TEXT("Found: ") + CarriedLabel);
		}
	}
	bSearched = true;
}

void ANightveilGuard::PickUpBody()
{
	GiveCarriedItems();
	bCarried = true;
	GetMesh()->SetAllBodiesSimulatePhysics(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	GetMesh()->SetRelativeTransform(MeshRest);
	SetActorHiddenInGame(true);
}

void ANightveilGuard::DropBody(const FVector& Location, float Yaw)
{
	bCarried = false;
	SetActorLocationAndRotation(Location, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetAllBodiesSimulatePhysics(true);
}

void ANightveilGuard::Calm()
{
	if (State == EGuardState::Down || bArrested)
	{
		return;
	}
	StopMoving();
	SetState(EGuardState::Patrol);
	Suspicion = 0.f;
	WaitTime = 1.f;
	SetActorLocationAndRotation(Post.GetLocation(), Post.Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
}

void ANightveilGuard::SetRevealed(bool bRevealed)
{
	GetMesh()->SetOverlayMaterial(bRevealed ? RevealMaterial : nullptr);
}

// --- Gestures and interaction ---------------------------------------------------------------------

void ANightveilGuard::PlayGesture(const FString& Name, float Seconds)
{
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	UAnimSequence* Gesture = LoadNamed<UAnimSequence>(TEXT("/Game/Nightveil/Animations/Guard"), TEXT("A_Guard_") + Name);
	if (Anim && Gesture && State != EGuardState::Down && !Anim->IsAnyMontagePlaying())
	{
		const int32 Loops = Seconds > 0.f ? FMath::Max(1, FMath::RoundToInt32(Seconds / Gesture->GetPlayLength())) : 1000;
		Anim->PlaySlotAnimationAsDynamicMontage(Gesture, SlotName, 0.25f, 0.3f, 1.f, Loops);
	}
}

void ANightveilGuard::StopGesture()
{
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		Anim->StopAllMontages(0.25f);
	}
}

FVector ANightveilGuard::GetFocusPoint() const
{
	return IsActive() ? GetActorLocation() + FVector(0.f, 0.f, 55.f) : GetBodyLocation();
}

FString ANightveilGuard::GetPrompt(const ANightveilCharacter* InPlayer) const
{
	if (State == EGuardState::Down)
	{
		return bCarried ? FString() : TEXT("Carry body");
	}
	return IsCalm() && !DialogueId.IsEmpty() ? TEXT("Talk to ") + DisplayName : FString();
}

void ANightveilGuard::Interact(ANightveilCharacter* InPlayer)
{
	if (State == EGuardState::Down)
	{
		InPlayer->Carry(this);
	}
	else if (IsCalm() && !DialogueId.IsEmpty())
	{
		InPlayer->TalkTo(this);
	}
}
