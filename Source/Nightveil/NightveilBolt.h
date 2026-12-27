#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightveilBolt.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

/** Crossbow bolt. Damages the first pawn it hits and sticks into whatever it lands on. */
UCLASS()
class NIGHTVEIL_API ANightveilBolt : public AActor
{
	GENERATED_BODY()

public:
	ANightveilBolt();

	UPROPERTY(EditAnywhere, Category = "Bolt")
	float Damage = 70.f;

	/** Knocks out instead of killing. */
	UPROPERTY(EditAnywhere, Category = "Bolt")
	bool bSleepDart = false;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Bolt")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Bolt")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Bolt")
	TObjectPtr<UProjectileMovementComponent> Movement;
};
