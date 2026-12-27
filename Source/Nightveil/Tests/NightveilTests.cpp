// Tests of the basic actions, in L_Rooftops. Run Tools/run_tests.ps1, or the Session Frontend's Automation tab.
// Each step acts on the live player and must reach its goal within a time limit.
#include "NightveilTestKit.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace NightveilTest;

#define NIGHTVEIL_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "Nightveil." Name, EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

NIGHTVEIL_TEST(FNightveilMovementTest, "Movement")
bool FNightveilMovementTest::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	auto Forward = [] { Player()->AddMovementInput(Player()->GetActorForwardVector(), 1.f); };

	S->Add({ TEXT("settle"), [] { Reset(); }, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); } });
	S->Add({ TEXT("arms are posed by the idle animation"), nullptr, []
	{
		// Hands must be in front of the eye, not in the mesh's reference pose at the hips.
		const FVector Hand = Player()->GetArmsMesh()->GetSocketLocation(TEXT("hand_r")) - Player()->GetEyeLocation();
		return Hand.X > 25.f && Hand.Y > 5.f && Hand.Z > -35.f;
	} });

	// Real key presses through the viewport, so the bindings themselves are covered.
	S->Add({ TEXT("W key walks"), [] { Key(EKeys::W, IE_Pressed); }, [] { return Player()->GetVelocity().X > 350.f; } });
	S->Add({ TEXT("Shift key sprints"), [] { Key(EKeys::LeftShift, IE_Pressed); }, [] { return Player()->GetVelocity().X > 650.f; } });
	S->Add({ TEXT("C key slides from a sprint"), [] { Key(EKeys::C, IE_Pressed); }, [] { return Player()->IsSliding() && Player()->GetVelocity().X > 800.f; }, 0.5f });
	S->Add({ TEXT("release keys"), [] { for (FKey K : { EKeys::W, EKeys::LeftShift, EKeys::C }) { Key(K, IE_Released); } }, [] { return Player()->GetVelocity().Size() < 5.f; } });
	S->Add({ TEXT("E key leans right"), [] { Reset(); Key(EKeys::E, IE_Pressed); }, [] { return Player()->GetEyeLocation().Y > Yard.Y + 35.f; } });
	S->Add({ TEXT("lean returns"), [] { Key(EKeys::E, IE_Released); }, [] { return FMath::Abs(Player()->GetEyeLocation().Y - Yard.Y) < 4.f; } });
	S->Add({ TEXT("Space key jumps"), [] { Key(EKeys::SpaceBar, IE_Pressed); }, [] { return Player()->GetActorLocation().Z > Yard.Z + 140.f; } });
	S->Add({ TEXT("lands"), [] { Key(EKeys::SpaceBar, IE_Released); }, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); } });

	S->Add({ TEXT("sneak lowers the view"), [] { Player()->ToggleSneak(); }, [] { return Player()->bIsCrouched && Player()->GetEyeLocation().Z < Yard.Z + 95.f; } });
	S->Add({ TEXT("stand up"), [] { Player()->ToggleSneak(); }, [] { return !Player()->bIsCrouched && Player()->GetEyeLocation().Z > Yard.Z + 160.f; } });

	S->Add({ TEXT("slide passes under a 120 cm gap"), []
	{
		Reset();
		Box(FVector(900.f, -600.f, 120.f), FVector(960.f, 600.f, 500.f));
		Player()->SetSprinting(true);
	}, [Forward]
	{
		Forward();
		if (Player()->GetActorLocation().X > 480.f && !Player()->bIsCrouched && !Player()->IsSliding() && Player()->GetActorLocation().X < 850.f) { Player()->ToggleSneak(); }
		return Player()->GetActorLocation().X > 1000.f;
	}, 4.f });

	for (float Height : { 100.f, 190.f })
	{
		S->Add({ FString::Printf(TEXT("climbs a %.0f cm ledge"), Height), [Height]
		{
			Reset();
			Box(FVector(70.f, -200.f, 0.f), FVector(600.f, 200.f, Height));
			Player()->JumpOrMantle();
		}, [Height]
		{
			return Player()->GetActorLocation().X > 60.f && FMath::Abs(Player()->GetActorLocation().Z - Yard.Z - Height - 94.f) < 6.f && Player()->GetCharacterMovement()->IsMovingOnGround();
		}, 2.f });
	}
	S->Add({ TEXT("cannot climb a 400 cm wall"), []
	{
		Reset();
		Box(FVector(70.f, -200.f, 0.f), FVector(600.f, 200.f, 400.f));
	}, [] { return !Player()->TryMantle(); }, 0.5f });
	S->Add({ TEXT("done"), [] { Reset(); }, nullptr, 0.1f });

	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_TEST(FNightveilPowersTest, "Powers")
bool FNightveilPowersTest::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	static TWeakObjectPtr<ANightveilGuard> G;

	S->Add({ TEXT("settle"), [] { Reset(); }, [] { return Player()->GetCharacterMovement()->IsMovingOnGround() && Player()->GetMana() >= 99.f; }, 8.f });
	S->Add({ TEXT("blink to a spot on the ground"), [] { Look(-12.f, 0.f); Key(EKeys::RightMouseButton, IE_Pressed); }, nullptr, 0.3f });
	S->Add({ TEXT("blink travels and costs mana"), [] { Key(EKeys::RightMouseButton, IE_Released); }, []
	{
		return Player()->GetActorLocation().X > 600.f && !Player()->IsBlinking() && Player()->GetMana() < 85.f;
	}, 0.5f });
	S->Add({ TEXT("a single blink refunds its mana"), nullptr, [] { return Player()->GetMana() >= 99.f; }, 4.f });

	S->Add({ TEXT("aim at a wall below its top"), []
	{
		Reset();
		Box(FVector(700.f, -400.f, 0.f), FVector(1400.f, 400.f, 400.f));
		Look(16.f, 0.f);
		Player()->BeginOffhand();
	}, nullptr, 0.2f });
	S->Add({ TEXT("blink lands on the ledge"), [] { Player()->EndOffhand(); }, []
	{
		return FMath::Abs(Player()->GetActorLocation().Z - Yard.Z - 494.f) < 8.f && Player()->GetActorLocation().X > 700.f && !Player()->IsBlinking();
	}, 1.5f });
	S->Add({ TEXT("blink never passes through a wall"), []
	{
		Reset();
		Box(FVector(500.f, -1500.f, 0.f), FVector(540.f, 1500.f, 2000.f));
		Player()->BeginOffhand();
	}, nullptr, 0.2f });
	S->Add({ TEXT("stops in front of the wall"), [] { Player()->EndOffhand(); }, []
	{
		const float X = Player()->GetActorLocation().X;
		return X > 300.f && X < 480.f && !Player()->IsBlinking();
	}, 1.f });

	S->Add({ TEXT("dark vision reveals guards"), [] { Reset(); G = Guard(FVector(900.f, 0.f, 0.f), 0.f); }, nullptr, 0.2f });
	S->Add({ TEXT("V key toggles it on"), [] { Key(EKeys::V, IE_Pressed); Key(EKeys::V, IE_Released); }, [] { return Player()->IsDarkVisionOn() && G->GetMesh()->GetOverlayMaterial() != nullptr; } });
	S->Add({ TEXT("and off"), [] { Player()->ToggleDarkVision(); }, [] { return !Player()->IsDarkVisionOn() && G->GetMesh()->GetOverlayMaterial() == nullptr; } });

	S->Add({ TEXT("select crossbow"), [] { Key(EKeys::Two, IE_Pressed); Key(EKeys::Two, IE_Released); Look(-2.f, 0.f); }, [] { return Player()->GetOffhand() == EOffhand::Crossbow; } });
	S->Add({ TEXT("bolt kills an unaware guard"), [] { Player()->BeginOffhand(); Player()->EndOffhand(); }, [] { return G.IsValid() && G->WasKilled() && Player()->GetBolts() == Player()->MaxBolts - 1; }, 1.5f });
	S->Add({ TEXT("done"), [] { Reset(); }, nullptr, 0.1f });

	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_TEST(FNightveilCombatTest, "Combat")
bool FNightveilCombatTest::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	static TWeakObjectPtr<ANightveilGuard> G;
	static float Before;

	S->Add({ TEXT("settle"), [] { Reset(); }, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); } });

	S->Add({ TEXT("assassinate an unaware guard from behind"), [] { Reset(); G = Guard(FVector(140.f, 0.f, 0.f), 0.f); }, nullptr, 0.15f });
	S->Add({ TEXT("left mouse kills him instantly"), [] { Key(EKeys::LeftMouseButton, IE_Pressed); Key(EKeys::LeftMouseButton, IE_Released); }, [] { return G->WasKilled(); }, 1.f });

	S->Add({ TEXT("choke"), [] { Reset(); G = Guard(FVector(140.f, 0.f, 0.f), 0.f); }, nullptr, 0.9f });
	S->Add({ TEXT("holding F knocks out without killing"), [] { Key(EKeys::F, IE_Pressed); }, [] { return !G->IsActive() && !G->WasKilled(); }, 2.5f });
	S->Add({ TEXT("release F"), [] { Key(EKeys::F, IE_Released); Reset(); G = Guard(FVector(140.f, 0.f, 0.f), 0.f); }, nullptr, 0.2f });
	S->Add({ TEXT("grab"), [] { Player()->BeginChoke(); }, nullptr, 0.5f });
	S->Add({ TEXT("letting go early alerts him"), [] { Player()->EndChoke(); }, [] { return G->IsActive() && G->GetState() == EGuardState::Combat; }, 0.5f });

	S->Add({ TEXT("drop"), []
	{
		Reset();
		G = Guard(FVector(60.f, 0.f, 0.f), 0.f);
		Player()->SetActorLocation(Yard + FVector(0.f, 0.f, 480.f));
	}, nullptr, 0.15f });
	S->Add({ TEXT("drop assassination"), [] { Player()->Attack(); }, [] { return G->WasKilled() && Player()->GetActorLocation().Z < Yard.Z + 110.f; }, 1.5f });

	// Open fight. The guard stands within reach and faces the player.
	S->Add({ TEXT("a guard who sees you attacks, and it hurts"), [] { Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 180.f); Before = Player()->GetHealth(); }, [] { return Player()->GetHealth() < Before; }, 4.f });
	S->Add({ TEXT("three slashes kill"), [] { Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 180.f); }, nullptr, 0.1f });
	S->Add({ TEXT("first slash"), [] { G->EnterCombat(); Player()->Attack(); }, nullptr, 0.25f });
	S->Add({ TEXT("one slash wounds but is not an opening"), nullptr, [] { return G->GetHealth() == 65.f && !Player()->FindTakedownTarget(); }, 0.05f });
	S->Add({ TEXT("slash combo finishes him"), nullptr, [] { Player()->Attack(); return G->WasKilled(); }, 4.f });

	S->Add({ TEXT("parry"), [] { Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 180.f); }, nullptr, 0.1f });
	S->Add({ TEXT("blocking just in time staggers him"), []
	{
		Before = Player()->GetHealth();
		G->EnterCombat();
		Player()->SetBlocking(true);
		Player()->ReceiveMelee(G.Get(), 20.f);
	}, [] { return G->GetState() == EGuardState::Staggered && Player()->GetHealth() == Before; }, 0.3f });
	S->Add({ TEXT("counter kills in one hit"), [] { Player()->Attack(); }, [] { return G->WasKilled(); }, 1.f });

	S->Add({ TEXT("late block"), [] { Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 180.f); G->EnterCombat(); Player()->SetBlocking(true); }, nullptr, 0.75f });
	S->Add({ TEXT("stops damage but does not stagger"), [] { Before = Player()->GetHealth(); Player()->ReceiveMelee(G.Get(), 20.f); },
		[] { return Player()->GetHealth() == Before && G->GetState() == EGuardState::Combat; }, 0.2f });

	S->Add({ TEXT("cover"), []
	{
		Reset();
		Box(FVector(300.f, -400.f, 0.f), FVector(340.f, 400.f, 300.f));
		G = Guard(FVector(700.f, 0.f, 0.f), 180.f);
	}, nullptr, 1.5f });
	S->Add({ TEXT("guards do not see through walls"), nullptr, [] { return G->GetSuspicion() <= 0.f && G->GetState() == EGuardState::Patrol; }, 0.1f });
	S->Add({ TEXT("but they hear noise"), [] { ANightveilGuard::ReportNoise(World(), Yard + FVector(500.f, 0.f, 0.f), 600.f); }, [] { return G->GetState() == EGuardState::Investigate; }, 0.5f });

	S->Add({ TEXT("guards patrol the level"), [] { Reset(); }, []
	{
		for (TActorIterator<ANightveilGuard> It(World()); It; ++It)
		{
			if (!It->PatrolPoints.IsEmpty() && It->GetVelocity().Size2D() > 100.f) { return true; }
		}
		return false;
	}, 10.f });
	S->Add({ TEXT("done"), [] { Reset(); }, nullptr, 0.1f });

	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

/** Not a check: photographs each move for a person to look at. Output: Saved/TestShots. */
NIGHTVEIL_TEST(FNightveilGalleryTest, "ZGallery")
bool FNightveilGalleryTest::RunTest(const FString&)
{
	IFileManager::Get().DeleteDirectory(*(FPaths::ProjectSavedDir() / TEXT("TestShots")), false, true);
	FSteps S = MakeShared<TArray<FStep>>();
	static TWeakObjectPtr<ANightveilGuard> G;
	const FVector Street(-450.f, 0.f, 95.f);

	// Begin, wait, photograph.
	auto Pose = [S](const TCHAR* Name, TFunction<void()> Begin, float Delay)
	{
		S->Add({ Name, Begin, nullptr, Delay });
		S->Add({ Name, [Name = FString(Name)] { Shot(Name); }, nullptr, 0.05f });
	};
	auto Wait = [S](float Seconds) { S->Add({ TEXT("wait"), nullptr, nullptr, Seconds }); };
	auto Stand = [](const FVector& At, float Pitch, float Yaw)
	{
		Player()->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
		Look(Pitch, Yaw);
	};

	Pose(TEXT("01_idle"), [=] { Stand(Street, 2.f, 0.f); }, 3.f);
	Pose(TEXT("02_slash1"), [] { Player()->Attack(); }, 0.14f);
	Wait(0.35f);
	Pose(TEXT("03_slash2"), [] { Player()->Attack(); }, 0.14f);
	Wait(0.35f);
	Pose(TEXT("04_slash3"), [] { Player()->Attack(); }, 0.14f);
	Wait(1.f);
	Pose(TEXT("05_block"), [] { Player()->SetBlocking(true); }, 0.5f);
	S->Add({ TEXT("unblock"), [] { Player()->SetBlocking(false); Look(8.f, 25.f); }, nullptr, 0.5f });
	Pose(TEXT("06_blink_aim"), [] { Player()->BeginOffhand(); }, 0.5f);
	Pose(TEXT("07_blink_travel"), [] { Player()->EndOffhand(); }, 0.05f);
	Wait(1.f);
	Pose(TEXT("08_crossbow"), [=] { Stand(Street, 0.f, 0.f); Player()->SelectOffhand(EOffhand::Crossbow); }, 0.8f);
	Pose(TEXT("09_crossbow_fire"), [] { Player()->BeginOffhand(); }, 0.06f);
	S->Add({ TEXT("blink"), [] { Player()->SelectOffhand(EOffhand::Blink); }, nullptr, 1.2f });
	Pose(TEXT("10_climb"), [=] { Stand(FVector(200.f, 380.f, 95.f), 0.f, 0.f); Player()->JumpOrMantle(); }, 0.14f);
	Wait(1.f);
	Pose(TEXT("11_rooftops"), [=] { Stand(FVector(1250.f, 700.f, 530.f), -12.f, -25.f); }, 1.2f);
	Pose(TEXT("12_dark_vision"), [] { Player()->ToggleDarkVision(); }, 1.2f);
	S->Add({ TEXT("off"), [] { Player()->ToggleDarkVision(); Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 0.f); }, nullptr, 0.8f });
	Pose(TEXT("13_takedown_prompt"), nullptr, 0.05f);
	Pose(TEXT("14_assassinate"), [] { Player()->Attack(); }, 0.3f);
	Pose(TEXT("15_body"), [] { Look(-30.f, 0.f); }, 1.2f);
	S->Add({ TEXT("guard"), [] { Reset(); G = Guard(FVector(150.f, 0.f, 0.f), 0.f); }, nullptr, 0.5f });
	Pose(TEXT("16_choke"), [] { Player()->BeginChoke(); }, 0.8f);
	S->Add({ TEXT("guard"), [] { Reset(); G = Guard(FVector(170.f, 0.f, 0.f), 180.f); }, nullptr, 0.1f });
	S->Add({ TEXT("fight"), [] { G->EnterCombat(); }, [] { return Player()->GetHurtFlash() > 0.f || G->GetState() == EGuardState::Combat; }, 2.f });
	Pose(TEXT("17_guard_attacks"), nullptr, 0.75f);
	Pose(TEXT("18_parry_stagger"), [] { G->EnterCombat(); Player()->SetBlocking(true); Player()->ReceiveMelee(G.Get(), 20.f); }, 0.35f);
	S->Add({ TEXT("done"), [] { Reset(); }, nullptr, 0.3f });

	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_TEST(FNightveilRestartTest, "ZZRespawn")
bool FNightveilRestartTest::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	S->Add({ TEXT("player can die"), [] { Reset(); Player()->ReceiveMelee(Guard(FVector(150.f, 0.f, 0.f), 180.f), 1000.f); }, [] { return Player()->IsDead(); }, 0.5f });
	S->Add({ TEXT("player returns with full health"), nullptr, [] { return !Player()->IsDead() && Player()->GetHealth() == Player()->MaxHealth; }, 10.f });
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

#endif
