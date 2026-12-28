// Plays the Hask Manor mission: every route, every ending, the side goals and the gear. Runs in L_HighTide.
#include "NightveilTestKit.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "NightveilMission.h"
#include "NightveilProps.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

using namespace NightveilTest;

namespace
{
	UNightveilMission* Mission() { return World() ? World()->GetSubsystem<UNightveilMission>() : nullptr; }
	bool Fact(const TCHAR* Name) { return Mission()->HasFact(Name); }
	void Know(std::initializer_list<const TCHAR*> Facts) { for (const TCHAR* F : Facts) { Mission()->SetFact(F); } }
	void Press(FKey K) { Key(K, IE_Pressed); Key(K, IE_Released); }
	void Speed(float Scale) { UGameplayStatics::SetGlobalTimeDilation(World(), Scale); }

	template <typename T = AActor>
	T* Named(const FString& Label)
	{
		for (TActorIterator<T> It(World()); It; ++It)
		{
			if (It->GetActorLabel() == Label) { return *It; }
		}
		return nullptr;
	}

	ANightveilGuard* Person(const TCHAR* Label) { return Named<ANightveilGuard>(Label); }
	ANightveilGuard* Hask() { return Person(TEXT("Magistrate_Hask")); }

	/** Feet position. */
	void Stand(float X, float Y, float Floor, float Yaw = 0.f, float Pitch = 0.f)
	{
		Player()->GetCharacterMovement()->StopMovementImmediately();
		Player()->SetActorLocation(FVector(X, Y, Floor + 97.f), false, nullptr, ETeleportType::TeleportPhysics);
		Look(Pitch, Yaw);
	}

	void LookAt(const AActor* Actor)
	{
		const FVector Point = Cast<INightveilInteractable>(Actor)->GetFocusPoint();
		Player()->GetController()->SetControlRotation((Point - Player()->GetEyeLocation()).Rotation());
	}

	bool PathExists(const FVector& From, const FVector& To)
	{
		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World(), From + FVector(0, 0, 50), To + FVector(0, 0, 50));
		return Path && Path->IsValid() && !Path->IsPartial() && FVector::Dist(Path->PathPoints.Last(), To) < 150.f;
	}

	/** Removes guards so a story test is not interrupted. Stealth has its own test. */
	void ClearGuards()
	{
		for (TActorIterator<ANightveilGuard> It(World()); It; ++It)
		{
			if (It->IsArmed()) { It->Destroy(); }
		}
	}

	void Walk() { Player()->AddMovementInput(FRotator(0.f, Player()->GetControlRotation().Yaw, 0.f).Vector(), 1.f); }

	void Fresh(FSteps S)
	{
		S->Add({ TEXT("open a fresh level"), []
		{
			Speed(1.f);
			if (Mission()->GetMissionTime() > 2.f) { Mission()->SetFact(TEXT("stale")); UGameplayStatics::OpenLevel(World(), TEXT("L_HighTide")); }
		}, [] { return Player() && Mission() && Mission()->IsRunning() && !Fact(TEXT("stale")) && Player()->GetCharacterMovement()->IsMovingOnGround(); }, 30.f });
	}

	/** Stand somewhere, look at a thing, press F, expect a result. */
	void Use(FSteps S, const TCHAR* Name, FVector Feet, TFunction<AActor*()> Thing, TFunction<bool()> Result, float Seconds = 1.5f)
	{
		S->Add({ TEXT("walk up"), [=] { Stand(Feet.X, Feet.Y, Feet.Z); }, nullptr, 0.35f });
		S->Add({ FString(TEXT("prompt: ")) + Name, [=] { if (Thing()) { LookAt(Thing()); } }, [=] { if (Thing()) { LookAt(Thing()); } return !Player()->GetFocusPrompt().IsEmpty(); }, 1.f });
		S->Add({ Name, [] { Press(EKeys::F); }, Result, Seconds });
	}

	/** Answers with number keys in order, then presses F until the talk is over. */
	void Say(FSteps S, std::initializer_list<int32> Choices)
	{
		static const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		for (int32 Choice : Choices)
		{
			S->Add({ TEXT("advance to a choice"), nullptr, [] { if (Mission()->GetOptions().IsEmpty()) { Press(EKeys::F); } return !Mission()->GetOptions().IsEmpty(); }, 1.f });
			S->Add({ TEXT("answer"), [Choice] { Press(Keys[Choice - 1]); }, nullptr, 0.05f });
		}
	}

	void Finish(FSteps S)
	{
		S->Add({ TEXT("talk ends"), nullptr, [] { if (Mission()->InDialogue() && Mission()->GetOptions().IsEmpty()) { Press(EKeys::F); } return !Mission()->InDialogue(); }, 2.f });
	}

	void Report(FSteps S, const TCHAR* Outcome)
	{
		S->Add({ FString(TEXT("outcome: ")) + Outcome, nullptr, [Outcome] { return Fact(TEXT("hask_dealt")) && Mission()->GetOutcome() == Outcome; }, 2.f });
		Use(S, TEXT("return to Mara"), FVector(-3290, 20, 0), [] { return Person(TEXT("Mara")); }, [] { return Mission()->InDialogue(); });
		Say(S, { 1 });
		Finish(S);
		S->Add({ TEXT("mission complete"), nullptr, [] { return Mission()->IsComplete() && Mission()->GetObjectiveState(TEXT("leave")) == EObjectiveState::Done; }, 1.f });
	}
}

#define NIGHTVEIL_MISSION_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "NightveilMission." Name, EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

NIGHTVEIL_MISSION_TEST(FMissionRoutes, "Routes")
bool FMissionRoutes::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	Fresh(S);

	const FVector Docks(-2900, 0, 0), Hall(4050, 0, 2), Study(5150, 700, 420), Cellar(4750, -650, -380);
	struct FRoute { const TCHAR* Name; FVector From, To; };
	const FRoute Routes[] = {
		{ TEXT("docks to the tavern"), Docks, FVector(-1440, 900, 2) }, { TEXT("docks to the apothecary"), Docks, FVector(-1500, -800, 2) },
		{ TEXT("docks to the warehouse"), Docks, FVector(600, -1230, 2) }, { TEXT("docks to the watchhouse cells"), Docks, FVector(580, 1280, 2) },
		{ TEXT("tavern back door to the alley"), FVector(-1440, 900, 2), FVector(-1040, 1700, 0) },
		{ TEXT("street through the gate to the great hall"), Docks, Hall }, { TEXT("hall to the drawing room"), Hall, FVector(3800, 780, 2) },
		{ TEXT("hall to the library"), Hall, FVector(5160, 720, 2) }, { TEXT("hall up the stairs to the study"), Hall, Study },
		{ TEXT("study to the bedroom"), Study, FVector(5150, -640, 420) }, { TEXT("study to the winch on the gallery"), Study, FVector(3480, 180, 420) },
		{ TEXT("cellar up to the kitchen and hall"), Cellar, Hall }, { TEXT("docks down into the storm tunnel"), Docks, FVector(0, -1500, -380) },
		{ TEXT("tunnel beyond the gap to the cellar"), FVector(1200, -1500, -380), Cellar },
		{ TEXT("alley to the garden door"), Docks, FVector(4560, -1800, 0) }, { TEXT("garden to the service door and hall"), FVector(4560, -1450, 0), Hall },
		{ TEXT("gardens all the way round"), FVector(3000, -1300, 0), FVector(5800, 1300, 0) } };
	S->Add({ TEXT("navigation is ready"), nullptr, [=] { return PathExists(Docks, Hall); }, 90.f });
	for (const FRoute& R : Routes)
	{
		S->Add({ FString(TEXT("path: ")) + R.Name, nullptr, [R] { return PathExists(R.From, R.To); }, 10.f });
	}

	S->Add({ TEXT("clear"), [] { ClearGuards(); }, nullptr, 0.1f });
	// Storm tunnel, on foot: down the steps, crawl through the gap, into the cellar, up to the kitchen.
	S->Add({ TEXT("walk down into the tunnel"), [] { Stand(-2900, -1500, 0, 0); Player()->SetSprinting(true); }, [] { Walk(); return Player()->GetActorLocation().X > -2100 && Player()->GetActorLocation().Z < -270; }, 5.f });
	S->Add({ TEXT("standing up, the gap blocks you"), [] { Stand(700, -1500, -380, 0); Player()->SetSprinting(false); }, [] { Walk(); return Player()->GetActorLocation().X > 900; }, 0.01f });
	(*S)[S->Num() - 1].Until = nullptr;
	S->Add({ TEXT("crawl through the gap"), [] { Stand(700, -1500, -380, 0); Player()->ToggleSneak(); }, [] { Walk(); return Player()->GetActorLocation().X > 950; }, 4.f });
	S->Add({ TEXT("stand up on the far side"), [] { Player()->ToggleSneak(); }, [] { return !Player()->bIsCrouched; }, 1.f });
	S->Add({ TEXT("up from the cellar to the kitchen"), [] { Stand(4560, -785, -380, 180); }, [] { Walk(); return Player()->GetActorLocation().X < 3900 && Player()->GetActorLocation().Z > 85; }, 5.f });
	S->Add({ TEXT("that counts as being inside"), [] { Stand(4750, -650, -380); }, [] { return Fact(TEXT("in_manor")); }, 1.f });

	// Rooftops: climb the crates, cross to the balcony with Blink, open the broken door.
	S->Add({ TEXT("climb the crates to the apothecary roof"), [] { Stand(-905, -740, 0, -90); Player()->SetSprinting(true); }, []
	{
		Player()->GetCharacterMovement()->IsMovingOnGround() ? Player()->JumpOrMantle() : (void)0;
		Walk();
		if (Player()->GetActorLocation().Z > 380 && Player()->GetActorLocation().Y < -1060) { Look(0, 180); }
		return Player()->GetActorLocation().Z > 500;
	}, 12.f });
	S->Add({ TEXT("finish the climb"), nullptr, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); }, 2.f });
	S->Add({ TEXT("settle"), nullptr, nullptr, 0.5f });
	S->Add({ TEXT("aim from the townhouse roof at the balcony"), [] { Player()->SetSprinting(false); Player()->SelectOffhand(EOffhand::Blink); Stand(2280, -430, 620); }, nullptr, 0.4f });
	S->Add({ TEXT("hold Blink"), []
	{
		Player()->GetController()->SetControlRotation((FVector(3300, -150, 422) - Player()->GetEyeLocation()).Rotation());
		Player()->BeginOffhand();
	}, nullptr, 0.3f });
	S->Add({ TEXT("Blink from the townhouse roof to the manor balcony"), [] { Player()->EndOffhand(); }, []
	{
		const FVector At = Player()->GetActorLocation();
		return At.X > 3190 && At.X < 3400 && FMath::Abs(At.Z - 515) < 12 && Player()->GetCharacterMovement()->IsMovingOnGround();
	}, 2.f });
	Use(S, TEXT("the balcony door opens"), FVector(3310, 0, 420), [] { return Named(TEXT("Balcony_Door")); }, [] { return Named<ANightveilDoor>(TEXT("Balcony_Door"))->IsOpen(); });
	S->Add({ TEXT("walk onto the gallery"), [] { Stand(3310, 0, 420, 0); }, [] { Walk(); return Player()->GetActorLocation().X > 3500; }, 3.f });
	S->Add({ TEXT("drop through the manor skylight"), [] { Stand(4800, -350, 860); }, [] { return Player()->GetActorLocation().Z < 530 && Player()->GetCharacterMovement()->IsMovingOnGround() && !Player()->IsDead(); }, 4.f });
	S->Add({ TEXT("drop through the warehouse skylight"), [] { Stand(75, -950, 540); }, [] { return Player()->GetActorLocation().Z < 420 && Player()->GetCharacterMovement()->IsMovingOnGround(); }, 4.f });
	S->Add({ TEXT("climb in through the watchhouse window"), [] { Stand(220, 1620, 0, -90); }, []
	{
		Walk();
		if (Player()->GetCharacterMovement()->IsMovingOnGround() && Player()->GetActorLocation().Y > 1500) { Player()->JumpOrMantle(); }
		return Player()->GetActorLocation().Y < 1440 && Player()->GetActorLocation().Z < 110;
	}, 6.f });

	// Garden door with Holt's key.
	Use(S, TEXT("the garden door is locked"), FVector(4560, -1810, 0), [] { return Named(TEXT("Garden_Door")); }, [] { return !Named<ANightveilDoor>(TEXT("Garden_Door"))->IsOpen(); });
	S->Add({ TEXT("key"), [] { Know({ TEXT("key_side") }); }, nullptr, 0.1f });
	Use(S, TEXT("the key opens it"), FVector(4560, -1810, 0), [] { return Named(TEXT("Garden_Door")); }, [] { return Named<ANightveilDoor>(TEXT("Garden_Door"))->IsOpen(); });
	S->Add({ TEXT("walk through the garden door"), [] { Stand(4560, -1810, 0, 90); }, [] { Walk(); return Player()->GetActorLocation().Y > -1600; }, 3.f });

	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_MISSION_TEST(FMissionStory, "Story")
bool FMissionStory::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); }, nullptr, 0.2f });
	Use(S, TEXT("talk to Mara"), FVector(-3290, 20, 0), [] { return Person(TEXT("Mara")); }, [] { return Mission()->InDialogue() && Player()->IsInputBlocked(); });
	Say(S, { 1, 1, 2, 3 });
	Finish(S);
	S->Add({ TEXT("briefing done, goals set"), nullptr, []
	{
		return Mission()->GetObjectiveState(TEXT("briefing")) == EObjectiveState::Done && Mission()->GetObjectiveState(TEXT("hask")) == EObjectiveState::Active
			&& Mission()->GetObjectiveState(TEXT("enter")) == EObjectiveState::Active && Mission()->GetObjectiveState(TEXT("tobias")) == EObjectiveState::Active;
	}, 1.f });

	Use(S, TEXT("buy from Odd"), FVector(-1640, 950, 2), [] { Player()->AddSupply(TEXT("coins"), 100); return Person(TEXT("Odd")); }, [] { return Mission()->InDialogue(); });
	static int32 Bolts;
	S->Add({ TEXT("count bolts"), [] { Bolts = Player()->GetBolts(); }, nullptr, 0.05f });
	Say(S, { 1 });
	S->Add({ TEXT("six more bolts"), nullptr, [] { return Player()->GetBolts() == Bolts + 6; }, 1.f });
	Say(S, { 4 });
	Finish(S);
	Use(S, TEXT("talk to Lord Pell"), FVector(-1130, 1090, 2), [] { return Person(TEXT("Lord_Pell")); }, [] { return Mission()->InDialogue(); });
	Say(S, { 1, 1 });
	Finish(S);
	S->Add({ TEXT("he gives up his invitation"), nullptr, [] { return Fact(TEXT("item_invitation")); }, 1.f });
	Use(S, TEXT("talk to the steward"), FVector(2190, 130, 0), [] { return Person(TEXT("Steward")); }, [] { return Mission()->InDialogue(); });
	Say(S, { 1 });
	Finish(S);
	S->Add({ TEXT("welcome at the party"), nullptr, [] { return Fact(TEXT("welcome")); }, 1.f });

	Use(S, TEXT("talk to Mother Quill"), FVector(-1500, -960, 2), [] { return Person(TEXT("Mother_Quill")); }, [] { return Mission()->InDialogue(); });
	Say(S, { 2, 1 });
	Finish(S);
	S->Add({ TEXT("she wants her lens"), nullptr, [] { return Mission()->GetObjectiveState(TEXT("lens")) == EObjectiveState::Active; }, 1.f });
	Use(S, TEXT("take the lens"), FVector(540, -1260, 2), [] { return Named(TEXT("Take Mother Quill's lens")); }, [] { return Fact(TEXT("item_lens")); });
	Use(S, TEXT("return it"), FVector(-1500, -960, 2), [] { return Person(TEXT("Mother_Quill")); }, [] { return Mission()->InDialogue(); });
	Finish(S);
	S->Add({ TEXT("poison and sleep darts in return"), nullptr, [] { return Fact(TEXT("item_poison")) && Player()->GetSupply(TEXT("darts")) == 8 && Mission()->GetObjectiveState(TEXT("lens_return")) == EObjectiveState::Done; }, 1.f });

	Use(S, TEXT("Tobias asks for help"), FVector(630, 1150, 2), [] { return Person(TEXT("Tobias")); }, [] { return Mission()->InDialogue(); });
	Finish(S);
	Use(S, TEXT("his cell is locked"), FVector(590, 1270, 2), [] { return Named(TEXT("Tobias_Cell")); }, [] { return !Fact(TEXT("tobias_freed")); });
	S->Add({ TEXT("key"), [] { Know({ TEXT("key_cell") }); }, nullptr, 0.1f });
	Use(S, TEXT("the key frees him"), FVector(590, 1270, 2), [] { return Named(TEXT("Tobias_Cell")); }, [] { return Mission()->GetObjectiveState(TEXT("tobias")) == EObjectiveState::Done; });
	S->Add({ TEXT("door swings"), nullptr, nullptr, 1.f });
	Use(S, TEXT("he knows the safe code"), FVector(640, 1150, 2), [] { return Person(TEXT("Tobias")); }, [] { return Mission()->InDialogue() && Fact(TEXT("safe_code")); });
	Finish(S);

	struct FStone { FVector Feet, At; };
	for (const FStone& Stone : { FStone{ { 620, -1260, 2 }, { 620, -1370, 80 } }, FStone{ { -270, 1150, 2 }, { -380, 1150, 80 } }, FStone{ { 5420, -600, 420 }, { 5515, -620, 498 } } })
	{
		static int32 Had;
		S->Add({ TEXT("count stones"), [] { Had = Player()->GetSupply(TEXT("tidestones")); }, nullptr, 0.05f });
		Use(S, TEXT("take a tidestone"), Stone.Feet, [Stone]() -> AActor*
		{
			for (TActorIterator<ANightveilUsable> It(World()); It; ++It) { if (FVector::Dist(It->GetActorLocation(), Stone.At) < 20) { return *It; } }
			return nullptr;
		}, [] { return Player()->GetSupply(TEXT("tidestones")) == Had + 1; });
	}
	S->Add({ TEXT("all three found"), nullptr, [] { return Mission()->GetObjectiveState(TEXT("tidestones")) == EObjectiveState::Done; }, 1.f });
	S->Add({ TEXT("J opens the journal"), [] { Press(EKeys::J); }, [] { return Player()->IsJournalOpen(); }, 1.f });
	S->Add({ TEXT("a tidestone awakens a power"), [] { Press(EKeys::One); Press(EKeys::Four); }, [] { return Player()->HasUpgrade(0) && Player()->HasUpgrade(3) && Player()->GetSupply(TEXT("tidestones")) == 1 && Player()->MaxHealth == 150.f; }, 1.f });
	S->Add({ TEXT("J closes it"), [] { Press(EKeys::J); }, [] { return !Player()->IsJournalOpen(); }, 1.f });

	// Pause menu. Each key is held for a moment, as a person would.
	static double PausedAt;
	auto Hold = [S](const TCHAR* Name, FKey K, TFunction<bool()> Result)
	{
		S->Add({ Name, [K] { Key(K, IE_Pressed); }, Result, 1.f });
		S->Add({ TEXT("let go"), [K] { Key(K, IE_Released); }, nullptr, 0.3f });
	};
	Hold(TEXT("Esc pauses"), EKeys::Escape, [] { PausedAt = World()->GetTimeSeconds(); return Player()->IsMenuOpen() && World()->IsPaused(); });
	S->Add({ TEXT("wait"), nullptr, nullptr, 0.5f });
	S->Add({ TEXT("the world stands still"), nullptr, [] { return World()->GetTimeSeconds() == PausedAt; }, 0.2f });
	Hold(TEXT("Esc resumes"), EKeys::Escape, [] { return !Player()->IsMenuOpen() && !World()->IsPaused(); });
	Hold(TEXT("P pauses"), EKeys::P, [] { return Player()->IsMenuOpen(); });
	Hold(TEXT("down to Restart"), EKeys::S, [] { return Player()->GetMenuIndex() == 1; });
	Hold(TEXT("down to Quit"), EKeys::Down, [] { return Player()->GetMenuIndex() == 2; });
	Hold(TEXT("Quit asks first"), EKeys::Enter, [] { return Player()->IsMenuAsking() && Player()->IsMenuOpen(); });
	Hold(TEXT("moving away cancels"), EKeys::W, [] { return Player()->GetMenuIndex() == 1 && !Player()->IsMenuAsking(); });
	Hold(TEXT("up to Resume"), EKeys::Up, [] { return Player()->GetMenuIndex() == 0; });
	S->Add({ TEXT("Space resumes"), [] { Key(EKeys::SpaceBar, IE_Pressed); }, [] { return !World()->IsPaused(); }, 1.f });
	S->Add({ TEXT("wait"), nullptr, nullptr, 0.1f });
	S->Add({ TEXT("without also jumping"), nullptr, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); }, 0.1f });
	S->Add({ TEXT("let go"), [] { Key(EKeys::SpaceBar, IE_Released); }, nullptr, 0.3f });
	S->Add({ TEXT("Space jumps again"), [] { Press(EKeys::SpaceBar); }, [] { return Player()->GetCharacterMovement()->IsFalling(); }, 1.f });
	S->Add({ TEXT("land"), nullptr, [] { return Player()->GetCharacterMovement()->IsMovingOnGround(); }, 3.f });

	Use(S, TEXT("read the diary"), FVector(5400, -600, 420), [] { return Named(TEXT("Read Hask's diary")); }, [] { return Mission()->IsReading(); });
	S->Add({ TEXT("F closes a note"), [] { Press(EKeys::F); }, [] { return !Mission()->IsReading(); }, 1.f });

	// Letting go of a key while paused must not leave it stuck down afterwards.
	S->Add({ TEXT("hold block"), [] { Key(EKeys::LeftControl, IE_Pressed); }, [] { return Player()->IsBlocking(); }, 1.f });
	S->Add({ TEXT("pause while blocking"), [] { Press(EKeys::Escape); }, [] { return Player()->IsMenuOpen(); }, 1.f });
	S->Add({ TEXT("let go of block"), [] { Key(EKeys::LeftControl, IE_Released); }, nullptr, 0.3f });
	S->Add({ TEXT("resume with block up"), [] { Press(EKeys::Escape); }, [] { return !World()->IsPaused(); }, 1.f });
	S->Add({ TEXT("block is not stuck"), nullptr, [] { return !Player()->IsBlocking(); }, 0.5f });

	// Mouse: a click on nothing does nothing, a click on Resume resumes without swinging the sword.
	static auto PointAt = [](double X, double Y)
	{
		int32 W = 0, H = 0;
		APlayerController* PC = Cast<APlayerController>(Player()->GetController());
		PC->GetViewportSize(W, H);
		const double Scale = H / 1080.0;
		// Matches NightveilHUD::DrawMenu.
		PC->SetMouseLocation(FMath::RoundToInt32(W * 0.5 + X * Scale), FMath::RoundToInt32((H - 382.0 * Scale) * 0.4 + Y * Scale));
	};
	S->Add({ TEXT("open for the mouse"), [] { Player()->ToggleMenu(); }, nullptr, 0.3f });
	S->Add({ TEXT("point at Quit"), [] { PointAt(0, 120 + 64 * 2.4); }, [] { return Player()->GetMenuIndex() == 2; }, 1.f });
	S->Add({ TEXT("point at nothing and click"), [] { PointAt(-500, 200); }, nullptr, 0.3f });
	S->Add({ TEXT("click"), [] { Press(EKeys::LeftMouseButton); }, nullptr, 0.3f });
	S->Add({ TEXT("a stray click does nothing"), nullptr, [] { return Player()->IsMenuOpen() && !Player()->IsMenuAsking(); }, 0.1f });
	S->Add({ TEXT("point at Resume"), [] { PointAt(0, 120 + 64 * 0.4); }, [] { return Player()->GetMenuIndex() == 0; }, 1.f });
	S->Add({ TEXT("breath"), nullptr, nullptr, 0.2f });
	S->Add({ TEXT("click resumes"), [] { Press(EKeys::LeftMouseButton); }, [] { return !World()->IsPaused(); }, 1.f });
	S->Add({ TEXT("breath"), nullptr, nullptr, 0.4f });

	// Restart from the pause menu, with the mouse left alone.
	S->Add({ TEXT("open the menu"), [] { Know({ TEXT("stale") }); Player()->ToggleMenu(); Player()->SelectMenuItem(1); Press(EKeys::Enter); }, [] { return Player()->IsMenuAsking(); }, 1.f });
	S->Add({ TEXT("breath"), nullptr, nullptr, 0.2f });
	S->Add({ TEXT("Restart starts the mission over"), [] { Press(EKeys::Enter); }, []
	{
		return Player() && Mission() && Mission()->IsRunning() && !Fact(TEXT("stale")) && !Fact(TEXT("briefed")) && !World()->IsPaused() && !Player()->IsMenuOpen();
	}, 30.f });
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_MISSION_TEST(FMissionEndingsQuiet, "EndingsQuiet")
bool FMissionEndingsQuiet::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	// Expose him: ledger to Captain Wren, and he is marched out of the gate.
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); Know({ TEXT("briefed") }); }, nullptr, 0.2f });
	Use(S, TEXT("the safe is locked"), FVector(5440, 800, 420), [] { return Named(TEXT("Open the safe and take the ledger")); }, [] { return !Fact(TEXT("has_ledger")); });
	S->Add({ TEXT("code"), [] { Mission()->ShowNote(TEXT("safe")); Mission()->CloseNote(); }, nullptr, 0.1f });
	Use(S, TEXT("the diary's code opens it"), FVector(5440, 800, 420), [] { return Named(TEXT("Open the safe and take the ledger")); }, [] { return Fact(TEXT("has_ledger")); });
	Use(S, TEXT("give the ledger to Captain Wren"), FVector(5110, 700, 2), [] { return Person(TEXT("Captain_Wren")); }, [] { return Mission()->InDialogue(); });
	Say(S, { 1 });
	Finish(S);
	S->Add({ TEXT("he is led out of the manor"), [] { Stand(-3000, 0, 0); Speed(6.f); }, [] { return !Hask(); }, 130.f });
	S->Add({ TEXT("normal speed"), [] { Speed(1.f); }, nullptr, 0.2f });
	Report(S, TEXT("Arrested by Captain Wren"));
	S->Add({ TEXT("nobody died"), nullptr, [] { return Mission()->GetKills() == 0 && !Mission()->IsHighChaos(); }, 0.5f });

	// Kidnap him: sleep dart, carry, boat.
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); Know({ TEXT("briefed") }); Player()->SelectOffhand(EOffhand::SleepDart); Stand(4900, 700, 420, 0); }, nullptr, 0.2f });
	S->Add({ TEXT("sleep dart drops Hask"), [] { Player()->GetController()->SetControlRotation((Hask()->GetActorLocation() - Player()->GetEyeLocation()).Rotation()); Player()->BeginOffhand(); Player()->EndOffhand(); },
		[] { return !Hask()->IsActive() && !Hask()->WasKilled(); }, 1.f });
	S->Add({ TEXT("settle"), nullptr, nullptr, 1.2f });
	S->Add({ TEXT("stand over him"), [] { const FVector At = Hask()->GetBodyLocation(); Stand(At.X - 70, At.Y, 420); }, nullptr, 0.3f });
	S->Add({ TEXT("look"), [] { LookAt(Hask()); }, nullptr, 0.1f });
	S->Add({ TEXT("F picks him up"), [] { Press(EKeys::F); }, [] { return Player()->GetCarried() == Hask(); }, 1.f });
	S->Add({ TEXT("carry him to the boat"), [] { Stand(-3500, 0, 0); }, [] { return Fact(TEXT("hask_delivered")); }, 1.f });
	S->Add({ TEXT("F puts him down"), [] { Press(EKeys::F); }, [] { return !Player()->GetCarried(); }, 1.f });
	Report(S, TEXT("Carried off to a very remote island"));
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_MISSION_TEST(FMissionEndingsDeadly, "EndingsDeadly")
bool FMissionEndingsDeadly::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	// Poison: he walks his own round from the study, gives the toast, drinks and dies. Nothing is teleported.
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); Know({ TEXT("briefed") }); }, nullptr, 0.2f });
	Use(S, TEXT("without poison the decanter is no use"), FVector(3800, 790, 2), [] { return Named(TEXT("Poison the wine")); }, [] { return !Fact(TEXT("wine_poisoned")); });
	S->Add({ TEXT("poison"), [] { Know({ TEXT("item_poison") }); }, nullptr, 0.1f });
	Use(S, TEXT("poison the wine"), FVector(3800, 790, 2), [] { return Named(TEXT("Poison the wine")); }, [] { return Mission()->GetObjectiveState(TEXT("poison")) == EObjectiveState::Done; });
	S->Add({ TEXT("he toasts his guests"), [] { Stand(-3000, 0, 0); Speed(5.f); }, [] { return Mission()->IsScenePlaying(TEXT("hask_toast")); }, 90.f });
	S->Add({ TEXT("he drinks and dies"), nullptr, [] { return Hask()->WasKilled(); }, 60.f });
	S->Add({ TEXT("normal speed"), [] { Speed(1.f); }, nullptr, 0.2f });
	Report(S, TEXT("Poisoned by his own private wine"));

	// Chandelier: wait on the gallery for the toast, pull the lever.
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); Know({ TEXT("briefed") }); Stand(-3000, 0, 0); Speed(5.f); }, nullptr, 0.2f });
	S->Add({ TEXT("the toast begins"), nullptr, [] { return Mission()->IsScenePlaying(TEXT("hask_toast")); }, 90.f });
	S->Add({ TEXT("to the winch"), [] { Speed(1.f); Stand(3470, 250, 420); Player()->ToggleSneak(); }, nullptr, 0.3f });
	S->Add({ TEXT("look at the winch"), [] { LookAt(Named(TEXT("Release the chandelier winch"))); }, [] { return Player()->GetFocusPrompt().Contains(TEXT("winch")); }, 1.f });
	S->Add({ TEXT("the chandelier crushes him"), [] { Press(EKeys::F); }, [] { return Hask()->WasKilled(); }, 3.f });
	S->Add({ TEXT("guests survive"), nullptr, [] { return Mission()->GetKills() == 1; }, 0.2f });
	Report(S, TEXT("Crushed beneath his own chandelier"));

	// The direct way, with a loud pistol.
	Fresh(S);
	S->Add({ TEXT("clear"), [] { ClearGuards(); Know({ TEXT("briefed") }); Player()->SelectOffhand(EOffhand::Pistol); Stand(4900, 700, 420, 0); }, nullptr, 0.2f });
	S->Add({ TEXT("pistol kills Hask"), [] { Player()->GetController()->SetControlRotation((Hask()->GetActorLocation() - Player()->GetEyeLocation()).Rotation()); Player()->BeginOffhand(); Player()->EndOffhand(); },
		[] { return Hask()->WasKilled() && Player()->GetSupply(TEXT("bullets")) == 5; }, 1.f });
	Report(S, TEXT("Shot, loudly"));
	S->Add({ TEXT("Enter plays again"), [] { Press(EKeys::Enter); }, [] { return Mission() && !Mission()->IsComplete() && Player(); }, 30.f });
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

NIGHTVEIL_MISSION_TEST(FMissionStealth, "Stealth")
bool FMissionStealth::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	static TWeakObjectPtr<ANightveilGuard> G;
	Fresh(S);
	// A minute each at two spots on the docks, first where the game starts and then beside Mara: nobody may notice.
	static float DocksUntil;
	for (const float X : { -3450.f, -3290.f })
	{
		S->Add({ TEXT("the docks are safe"), [X] { Stand(X, 20, 0); Speed(5.f); DocksUntil = World()->GetTimeSeconds() + 60.f; }, []
		{
			return World()->GetTimeSeconds() > DocksUntil && !Player()->IsDead() && Mission()->GetTimesSpotted() == 0;
		}, 70.f });
	}
	S->Add({ TEXT("normal speed"), [] { Speed(1.f); }, nullptr, 0.1f });
	S->Add({ TEXT("overhear the street guards"), [] { Stand(-150, -640, 520, 90); Player()->ToggleSneak(); }, [] { return Fact(TEXT("knows_side_door")); }, 45.f });
	S->Add({ TEXT("guards leave an invited guest alone"), [] { Know({ TEXT("welcome") }); Stand(4250, -340, 2, 0); }, nullptr, 3.f });
	S->Add({ TEXT("still calm after three seconds"), nullptr, [] { return Player()->IsTolerated() && Person(TEXT("Guard_Hall_A"))->IsCalm() && Person(TEXT("Guard_Hall_B"))->IsCalm(); }, 0.2f });
	S->Add({ TEXT("upstairs is off limits, invitation or not"), [] { Stand(3700, 420, 420, 180); }, [] { return !Player()->IsTolerated(); }, 1.f });
	S->Add({ TEXT("attacking a guard in the hall blows your cover"), [] { Stand(4250, -420, 2, 0); Player()->SelectOffhand(EOffhand::Crossbow); }, nullptr, 0.3f });
	S->Add({ TEXT("bolt"), [] { G = Person(TEXT("Guard_Hall_A")); Player()->GetController()->SetControlRotation((G->GetActorLocation() - Player()->GetEyeLocation()).Rotation()); Player()->BeginOffhand(); },
		[] { return G->WasKilled() && Fact(TEXT("cover_blown")) && Person(TEXT("Guard_Hall_B"))->GetState() == EGuardState::Combat; }, 2.f });
	S->Add({ TEXT("guests panic"), nullptr, [] { return !Person(TEXT("Lady_Ashgrove"))->IsCalm(); }, 2.f });

	Fresh(S);
	S->Add({ TEXT("uninvited guests are attacked"), [] { Stand(4250, -150, 2, 0); }, [] { return Person(TEXT("Guard_Hall_A"))->GetState() == EGuardState::Combat; }, 4.f });
	S->Add({ TEXT("dying returns you to the last safe place"), [] { Stand(5160, -800, 2); }, nullptr, 0.3f });
	S->Add({ TEXT("die"), [] { Player()->ReceiveMelee(Person(TEXT("Guard_Hall_B")), 5000.f); }, [] { return Player()->IsDead(); }, 1.f });
	S->Add({ TEXT("alive at the checkpoint, guards calm"), nullptr, []
	{
		return !Player()->IsDead() && FVector::Dist2D(Player()->GetActorLocation(), FVector(5160, -800, 0)) < 60.f && Person(TEXT("Guard_Hall_B"))->IsCalm();
	}, 8.f });

	S->Add({ TEXT("a patrolling guard finds a body"), []
	{
		Stand(-3400, 1300, 0);
		G = Person(TEXT("Guard_Street_East"));
		ANightveilGuard* Victim = Person(TEXT("Guard_Gossip_B"));
		Victim->SetActorLocation(FVector(1250, 80, 97));
		G->SetActorLocation(FVector(850, 80, 97));
		G->SetActorRotation(FRotator::ZeroRotator);
		Victim->TakeDown(false, FVector::ZeroVector);
	}, [] { return Mission()->GetBodiesFound() >= 1 && G->GetState() == EGuardState::Investigate; }, 8.f });

	// Holt carries both keys.
	S->Add({ TEXT("behind Sergeant Holt"), []
	{
		G = Person(TEXT("Sergeant_Holt"));
		const FVector Back = G->GetActorLocation() - G->GetActorForwardVector() * 110.f;
		Player()->SetActorLocation(Back);
		Look(0.f, G->GetActorRotation().Yaw);
	}, nullptr, 0.1f });
	S->Add({ TEXT("choke him for his keys"), [] { Player()->BeginChoke(); }, [] { return !G->IsActive() && Fact(TEXT("key_cell")) && Fact(TEXT("key_side")); }, 3.f });
	S->Add({ TEXT("let go"), [] { Player()->EndChoke(); }, nullptr, 0.3f });
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

/** Not a check: photographs the mission for a person to look at. Output: Saved/MissionShots. */
NIGHTVEIL_MISSION_TEST(FMissionGallery, "ZGallery")
bool FMissionGallery::RunTest(const FString&)
{
	FSteps S = MakeShared<TArray<FStep>>();
	auto Pose = [S](const TCHAR* Name, TFunction<void()> Begin, float Delay = 1.2f)
	{
		S->Add({ Name, Begin, nullptr, Delay });
		S->Add({ Name, [Name = FString(Name)] { Shot(Name, TEXT("MissionShots")); }, nullptr, 0.1f });
	};
	Fresh(S);
	Pose(TEXT("01_start"), nullptr, 3.f);
	S->Add({ TEXT("hide from guards"), [] { for (TActorIterator<ANightveilGuard> It(World()); It; ++It) { It->bKnowsPlayer = false; } Press(EKeys::H); }, nullptr, 8.f });
	Pose(TEXT("02_mara"), [] { Stand(-3290, 20, 0); LookAt(Person(TEXT("Mara"))); Player()->TalkTo(Person(TEXT("Mara"))); Mission()->Advance(); });
	S->Add({ TEXT("end"), [] { Mission()->EndDialogue(); }, nullptr, 0.1f });
	auto Measure = [S, this](const TCHAR* Where)
	{
		static uint64 Frames;
		static double Start;
		S->Add({ TEXT("settle"), nullptr, nullptr, 1.f });
		S->Add({ Where, [] { Frames = GFrameCounter; Start = FPlatformTime::Seconds(); }, [this, Where]
		{
			const double Seconds = FPlatformTime::Seconds() - Start;
			if (Seconds < 2.0) { return false; }
			AddInfo(FString::Printf(TEXT("PASS speed %s: %.0f frames a second"), Where, (GFrameCounter - Frames) / Seconds));
			return true;
		}, 5.f });
	};
	Pose(TEXT("03_street"), [] { Stand(-2050, 60, 0, 0, 2); }, 2.f);
	Measure(TEXT("street"));
	Pose(TEXT("04_tavern"), [] { Stand(-1440, 520, 2, 100); }, 2.f);
	Pose(TEXT("05_odd"), [] { Stand(-1640, 950, 2, 180); });
	Pose(TEXT("06_pell"), [] { Stand(-1130, 1060, 2); LookAt(Person(TEXT("Lord_Pell"))); });
	Pose(TEXT("07_apothecary"), [] { Stand(-1500, -600, 2, -90, -3); });
	Pose(TEXT("08_warehouse"), [] { Stand(-100, -600, 2, -50); }, 2.f);
	Pose(TEXT("09_lens"), [] { Stand(590, -1250, 2, -90, -35); });
	Pose(TEXT("10_watchhouse"), [] { Stand(-200, 480, 2, 60); }, 2.f);
	Pose(TEXT("11_cells"), [] { Stand(530, 1270, 2, 0); });
	Pose(TEXT("12_rooftops"), [] { Stand(1300, -560, 620, 10, -6); }, 2.f);
	Pose(TEXT("13_gate"), [] { Stand(1850, 40, 0, 2, 4); }, 2.f);
	Pose(TEXT("14_garden"), [] { Stand(2600, -300, 0, 22, 6); }, 2.f);
	Pose(TEXT("15_hall"), [] { Stand(3480, 60, 2, -2, 12); }, 2.f);
	Measure(TEXT("hall"));
	Pose(TEXT("16_hall_gallery"), [] { Stand(3510, -300, 420, 28, -14); }, 2.f);
	Pose(TEXT("17_drawing_room"), [] { Stand(4050, 600, 2, 130, -8); }, 2.f);
	Pose(TEXT("18_decanter"), [] { Stand(3800, 800, 2, 90, -38); });
	Pose(TEXT("19_library"), [] { Stand(4600, 420, 2, 30); }, 2.f);
	Pose(TEXT("20_study"), [] { Stand(4900, 600, 420, 25); }, 2.f);
	Pose(TEXT("21_bedroom"), [] { Stand(5000, -580, 420, -15, -8); }, 2.f);
	Pose(TEXT("22_kitchen"), [] { Stand(3480, -560, 2, -45, -6); }, 2.f);
	Pose(TEXT("23_tunnel_entrance"), [] { Stand(-3000, -1420, 0, -8, -12); }, 2.f);
	Pose(TEXT("24_tunnel_gap"), [] { Stand(350, -1500, -380, 0); }, 2.f);
	Pose(TEXT("25_cellar"), [] { Stand(4880, -800, -380, 140); }, 2.f);
	Pose(TEXT("26_wheel"), [] { Stand(-880, -250, 0, 30); Player()->OpenWheel(); Player()->MoveWheelCursor(FVector2D(0.8, -0.5)); }, 0.15f);
	S->Add({ TEXT("close"), [] { Player()->CloseWheel(); }, nullptr, 0.6f });
	Pose(TEXT("27_pistol"), [] { Player()->SelectOffhand(EOffhand::Pistol); }, 0.8f);
	Pose(TEXT("28_pistol_fire"), [] { Player()->BeginOffhand(); }, 0.04f);
	S->Add({ TEXT("wait"), [] { Player()->SelectOffhand(EOffhand::WindBlast); }, nullptr, 1.5f });
	Pose(TEXT("29_wind"), [] { Player()->BeginOffhand(); }, 0.2f);
	Pose(TEXT("30_journal"), [] { Know({ TEXT("briefed"), TEXT("knows_tobias"), TEXT("knows_lens"), TEXT("item_poison"), TEXT("knows_winch"), TEXT("safe_code") }); Player()->AddSupply(TEXT("tidestones"), 1); Player()->ToggleJournal(); });
	S->Add({ TEXT("close"), [] { Player()->ToggleJournal(); }, nullptr, 0.2f });
	Pose(TEXT("31_note"), [] { Mission()->ShowNote(TEXT("safe")); });
	S->Add({ TEXT("close"), [] { Mission()->CloseNote(); Player()->SelectOffhand(EOffhand::Blink); }, nullptr, 0.2f });
	Pose(TEXT("32_hask"), [] { const ANightveilGuard* H = Hask(); const FVector At = H->GetActorLocation() + H->GetActorForwardVector() * 190.f; Player()->SetActorLocation(At); LookAt(H); }, 0.4f);
	Pose(TEXT("33_guard_face"), [] { const ANightveilGuard* H = Person(TEXT("Guard_Hall_A")); const FVector At = H->GetActorLocation() + FVector(-160, 60, 0); Player()->SetActorLocation(At); LookAt(H); }, 0.6f);
	Pose(TEXT("34_carry"), [] { Person(TEXT("Guard_Hall_A"))->TakeDown(false, FVector::ZeroVector); Player()->Carry(Person(TEXT("Guard_Hall_A"))); }, 0.8f);
	S->Add({ TEXT("drop"), [] { Player()->DropCarried(); }, nullptr, 0.2f });
	Pose(TEXT("36_pause"), [] { Stand(-2050, 60, 0, 0, 2); Player()->ToggleMenu(); Player()->SelectMenuItem(2); }, 0.5f);
	S->Add({ TEXT("resume"), [] { Player()->CloseMenu(); }, nullptr, 0.3f });
	Pose(TEXT("35_results"), [] { Know({ TEXT("hask_exposed"), TEXT("mission_complete") }); }, 1.f);
	ADD_LATENT_AUTOMATION_COMMAND(FRunSteps(this, S));
	return true;
}

#endif
