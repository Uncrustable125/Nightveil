#include "NightveilProps.h"
#include "NightveilCharacter.h"
#include "NightveilGuard.h"
#include "NightveilMission.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	ANightveilCharacter* PlayerOf(const AActor* Actor)
	{
		return Cast<ANightveilCharacter>(UGameplayStatics::GetPlayerPawn(Actor, 0));
	}

	bool Known(const AActor* Actor, const FString& Fact)
	{
		const UNightveilMission* Mission = UNightveilMission::Get(Actor);
		return Fact.IsEmpty() || (Mission && Mission->HasFact(Fact));
	}
}

// --- Usable ---------------------------------------------------------------------------------------

ANightveilUsable::ANightveilUsable()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	// Small items must not trip people or punch holes in the navigation mesh.
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Mesh->SetCanEverAffectNavigation(false);
	RootComponent = Mesh;
}

FVector ANightveilUsable::GetFocusPoint() const
{
	return Mesh->Bounds.Origin;
}

FString ANightveilUsable::GetPrompt(const ANightveilCharacter*) const
{
	if (bUsed && NoteId.IsEmpty())
	{
		return FString();
	}
	return Known(this, RequiresFact) ? Prompt : LockedPrompt;
}

void ANightveilUsable::Interact(ANightveilCharacter*)
{
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (!Mission || (bUsed && NoteId.IsEmpty()))
	{
		return;
	}
	if (!Known(this, RequiresFact))
	{
		UNightveilMission::PlaySound(this, TEXT("SFX_Locked"), GetActorLocation(), 0.7f);
		return;
	}
	if (!NoteId.IsEmpty())
	{
		Mission->ShowNote(NoteId);
	}
	else
	{
		UNightveilMission::PlaySound(this, *Sound, GetActorLocation());
	}
	if (!bUsed)
	{
		bUsed = true;
		Mission->Apply(Effects);
	}
	if (bDisappears && NoteId.IsEmpty())
	{
		Destroy();
	}
}

// --- Door -----------------------------------------------------------------------------------------

ANightveilDoor::ANightveilDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Hinge);
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetCanEverAffectNavigation(false);
}

FVector ANightveilDoor::GetFocusPoint() const
{
	return Mesh->Bounds.Origin;
}

FString ANightveilDoor::GetPrompt(const ANightveilCharacter*) const
{
	return bOpen ? TEXT("Close") : Known(this, RequiresFact) ? TEXT("Open") : LockedPrompt;
}

void ANightveilDoor::Interact(ANightveilCharacter*)
{
	if (!bOpen && !Known(this, RequiresFact))
	{
		UNightveilMission::PlaySound(this, TEXT("SFX_Locked"), GetFocusPoint(), 0.7f);
		return;
	}
	bOpenedByPlayer = true;
	SetOpen(!bOpen);
	if (bOpen && !OpenEffects.IsEmpty())
	{
		if (UNightveilMission* Mission = UNightveilMission::Get(this))
		{
			Mission->Apply(OpenEffects);
		}
	}
}

void ANightveilDoor::SetOpen(bool bNewOpen)
{
	if (bOpen != bNewOpen)
	{
		bOpen = bNewOpen;
		UNightveilMission::PlaySound(this, TEXT("SFX_Door"), GetFocusPoint(), 0.6f);
		// A moving or open door never shoves or traps anyone.
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, bOpen ? ECR_Ignore : ECR_Block);
	}
}

void ANightveilDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Angle = FMath::FInterpTo(Angle, bOpen ? OpenAngle : 0.f, DeltaSeconds, 7.f);
	Hinge->SetRelativeRotation(FRotator(0.f, Angle, 0.f));

	ScanIn -= DeltaSeconds;
	if (ScanIn > 0.f || !bPeopleCanOpen)
	{
		return;
	}
	ScanIn = 0.15f;
	const FVector Middle = GetActorLocation() + GetActorForwardVector() * 55.f + FVector(0.f, 0.f, 90.f);
	bool bSomeone = false;
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It && !bSomeone; ++It)
	{
		bSomeone = It->IsActive() && It->GetVelocity().SizeSquared2D() > 100.f && FVector::DistSquared(It->GetActorLocation(), Middle) < FMath::Square(170.f);
	}
	if (bSomeone)
	{
		if (!bOpen) { bOpenedByPlayer = false; }
		SetOpen(true);
		CloseIn = 1.2f;
	}
	else if (bOpen && !bOpenedByPlayer)
	{
		CloseIn -= 0.15f;
		const ANightveilCharacter* Player = PlayerOf(this);
		if (CloseIn <= 0.f && (!Player || FVector::DistSquared(Player->GetActorLocation(), Middle) > FMath::Square(120.f)))
		{
			SetOpen(false);
		}
	}
}

// --- Zone -----------------------------------------------------------------------------------------

ANightveilZone::ANightveilZone()
{
	PrimaryActorTick.bCanEverTick = true;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50.f));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetCanEverAffectNavigation(false);
	RootComponent = Box;
}

bool ANightveilZone::Contains(const FVector& Location) const
{
	return Box->Bounds.GetBox().IsInside(Location);
}

void ANightveilZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ANightveilCharacter* Player = PlayerOf(this);
	UNightveilMission* Mission = UNightveilMission::Get(this);
	if (!Player || !Mission || Player->IsDead())
	{
		return;
	}
	const bool bNow = Contains(Player->GetActorLocation());
	if (bNow && !bInside)
	{
		Mission->Apply(EnterEffects);
		if (bCheckpoint)
		{
			Player->SetCheckpoint(FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), Box->Bounds.Origin));
		}
	}
	bInside = bNow;
	if (bNow && !DeliverRole.IsNone() && Player->GetCarried() && Player->GetCarried()->StoryRole == DeliverRole)
	{
		Mission->SetFact(DeliverFact);
	}
}

// --- Chandelier -----------------------------------------------------------------------------------

ANightveilChandelier::ANightveilChandelier()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetCanEverAffectNavigation(false);
	RootComponent = Mesh;
}

void ANightveilChandelier::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UNightveilMission* Mission = UNightveilMission::Get(this);
	if (bLanded || !Mission || !Mission->HasFact(TEXT("chandelier_dropped")))
	{
		return;
	}
	Speed += 980.f * 1.4f * DeltaSeconds;
	FVector Location = GetActorLocation();
	Location.Z -= Speed * DeltaSeconds;
	if (Location.Z <= FloorHeight)
	{
		Location.Z = FloorHeight;
		bLanded = true;
	}
	SetActorLocation(Location);
	if (bLanded)
	{
		Crash();
	}
}

void ANightveilChandelier::Crash()
{
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	const FVector Floor = GetActorLocation();
	UNightveilMission::PlaySound(this, TEXT("SFX_Crash"), Floor, 1.5f);
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - Floor;
		if (It->IsActive() && To.Size2D() < CrushRadius && FMath::Abs(To.Z) < 250.f)
		{
			It->TakeDown(true, To.GetSafeNormal2D() * 6000.f, TEXT("chandelier"));
		}
	}
	ANightveilGuard::ReportNoise(GetWorld(), Floor, 2500.f);
}

// --- Overheard ------------------------------------------------------------------------------------

ANightveilOverheard::ANightveilOverheard()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ANightveilOverheard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ANightveilCharacter* Player = PlayerOf(this);
	UNightveilMission* Mission = UNightveilMission::Get(this);
	// A conversation that was broken off starts again once everyone has calmed down.
	if (!Player || !Mission || Mission->IsSceneFinished(Scene) || Mission->IsScenePlaying(Scene) || Mission->InDialogue() || FVector::Dist(Player->GetActorLocation(), GetActorLocation()) > Radius)
	{
		return;
	}
	TArray<TWeakObjectPtr<ANightveilGuard>> Speakers;
	for (ANightveilGuard* Member : Cast)
	{
		if (!Member || !Member->IsCalm())
		{
			return;
		}
		Speakers.Add(Member);
	}
	Mission->PlayScene(Scene, Speakers);
}

// --- Director -------------------------------------------------------------------------------------

void ANightveilMissionDirector::BeginPlay()
{
	Super::BeginPlay();
	if (UNightveilMission* Mission = UNightveilMission::Get(this))
	{
		Mission->BeginMission();
	}
}
