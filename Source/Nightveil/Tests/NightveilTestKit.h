// Shared by the in-game tests: step runner, key presses, a floating test yard and screenshots.
#pragma once

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "NightveilCharacter.h"
#include "NightveilGuard.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace NightveilTest
{
	/** Test yard floats above the level so nothing there interferes. */
	inline const FVector Yard(0.f, 0.f, 6000.f);

	inline UWorld* World()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	}

	inline ANightveilCharacter* Player()
	{
		return World() ? Cast<ANightveilCharacter>(UGameplayStatics::GetPlayerPawn(World(), 0)) : nullptr;
	}

	inline void Look(float Pitch, float Yaw)
	{
		Player()->GetController()->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
	}

	inline void Box(const FVector& Low, const FVector& High)
	{
		AStaticMeshActor* Actor = World()->SpawnActor<AStaticMeshActor>(Yard + (Low + High) * 0.5f, FRotator::ZeroRotator);
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Actor->SetActorScale3D((High - Low) / 100.f);
		Actor->Tags.Add(TEXT("TestYard"));
	}

	/** Clears the yard, lays a floor and stands the player at its origin facing +X. */
	inline void Reset()
	{
		for (TActorIterator<AActor> It(World()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("TestYard")))
			{
				It->Destroy();
			}
		}
		Box(FVector(-1500.f, -1500.f, -50.f), FVector(4000.f, 1500.f, 0.f));
		ANightveilCharacter* P = Player();
		P->SetSprinting(false);
		P->SetBlocking(false);
		P->SetLean(0.f);
		P->EndChoke();
		P->SelectOffhand(EOffhand::Blink);
		if (P->bIsCrouched) { P->UnCrouch(); }
		P->GetCharacterMovement()->StopMovementImmediately();
		P->SetActorLocation(Yard + FVector(0.f, 0.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		Look(0.f, 0.f);
	}

	inline ANightveilGuard* Guard(const FVector& At, float Yaw)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANightveilGuard* G = World()->SpawnActor<ANightveilGuard>(Yard + At + FVector(0.f, 0.f, 94.f), FRotator(0.f, Yaw, 0.f), Params);
		G->Tags.Add(TEXT("TestYard"));
		return G;
	}

	inline void Key(FKey Key, EInputEvent Event)
	{
		UGameViewportClient* Viewport = GEngine->GameViewport;
		Viewport->InputKey(FInputKeyEventArgs(Viewport->Viewport, FInputDeviceId::CreateFromInternalId(0), Key, Event, 0));
	}

	inline void Shot(const FString& Name, const TCHAR* Folder = TEXT("TestShots"))
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Folder / (Name + TEXT(".png")), true, false);
	}

	struct FStep
	{
		FString Name;
		/** Runs once when the step begins. */
		TFunction<void()> Begin;
		/** Polled every frame. The step passes when it returns true. */
		TFunction<bool()> Until;
		/** Fails if Until is not true by then. With no Until, simply waits this long. */
		float Seconds = 3.f;
	};

	using FSteps = TSharedPtr<TArray<FStep>>;

	class FRunSteps : public IAutomationLatentCommand
	{
	public:
		FRunSteps(FAutomationTestBase* InTest, FSteps InSteps) : Test(InTest), Steps(InSteps) {}

		virtual bool Update() override
		{
			if (!Player())
			{
				if (FPlatformTime::Seconds() - Created > 60.0)
				{
					Test->AddError(TEXT("No player in the world"));
					return true;
				}
				return false;
			}
			if (!Steps->IsValidIndex(Index))
			{
				return true;
			}
			FStep& Step = (*Steps)[Index];
			// Game time, or real time while the game is paused.
			Clock += World()->IsPaused() ? FApp::GetDeltaTime() : World()->GetDeltaSeconds();
			const double Now = Clock;
			if (!bBegun)
			{
				bBegun = true;
				Started = Now;
				if (Step.Begin) { Step.Begin(); }
				return false;
			}
			const bool bTimeUp = Now - Started > Step.Seconds;
			if (Step.Until ? Step.Until() : bTimeUp)
			{
				if (Step.Until) { Test->AddInfo(FString::Printf(TEXT("PASS %s (%.2fs)"), *Step.Name, Now - Started)); }
			}
			else if (bTimeUp)
			{
				Test->AddError(FString::Printf(TEXT("FAIL %s: not reached within %.1fs"), *Step.Name, Step.Seconds));
			}
			else
			{
				return false;
			}
			++Index;
			bBegun = false;
			return false;
		}

	private:
		FAutomationTestBase* Test;
		FSteps Steps;
		int32 Index = 0;
		double Clock = 0.0;
		double Started = 0.0;
		double Created = FPlatformTime::Seconds();
		bool bBegun = false;
	};
}

#endif
