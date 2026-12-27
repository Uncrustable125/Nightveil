#include "NightveilBolt.h"
#include "NightveilGuard.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"

ANightveilBolt::ANightveilBolt()
{
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(4.f);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->OnComponentHit.AddDynamic(this, &ANightveilBolt::OnHit);
	RootComponent = Collision;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 5000.f;
	Movement->MaxSpeed = 5000.f;
	Movement->ProjectileGravityScale = 0.35f;
	Movement->bRotationFollowsVelocity = true;

	InitialLifeSpan = 20.f;
}

void ANightveilBolt::BeginPlay()
{
	Super::BeginPlay();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Nightveil/Meshes/SM_Bolt.SM_Bolt")));
	if (GetInstigator())
	{
		Collision->IgnoreActorWhenMoving(GetInstigator(), true);
	}
}

void ANightveilBolt::OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (ANightveilGuard* Guard = Cast<ANightveilGuard>(Other))
	{
		if (bSleepDart)
		{
			Guard->ReceiveDart();
		}
		else
		{
			Guard->ReceiveBolt(Damage, GetActorForwardVector(), GetInstigator());
		}
		Destroy();
		return;
	}
	ANightveilGuard::ReportNoise(GetWorld(), Hit.ImpactPoint, 700.f);
}
