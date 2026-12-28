#include "NightveilHUD.h"
#include "NightveilCharacter.h"
#include "NightveilGuard.h"
#include "NightveilMission.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"

namespace
{
	const FLinearColor Paper(0.92f, 0.87f, 0.74f);
	const FLinearColor Dim(0.6f, 0.57f, 0.5f);
	const FLinearColor Gold(0.95f, 0.68f, 0.25f);
	const FLinearColor Red(0.75f, 0.1f, 0.07f);
	/** One knob for all text. */
	constexpr float TextSize = 1.25f;
}

// --- Drawing helpers ------------------------------------------------------------------------------

void ANightveilHUD::Bar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Color)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
	DrawRect(Color, X, Y, W * FMath::Clamp(Fraction, 0.f, 1.f), H);
}

void ANightveilHUD::Label(const FString& Text, const FLinearColor& Color, float X, float Y, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.8f * Color.A), X + 1.5f, Y + 1.5f, Font, Scale * TextSize);
	DrawText(Text, Color, X, Y, Font, Scale * TextSize);
}

void ANightveilHUD::Centered(const FString& Text, const FLinearColor& Color, float Y, float Scale)
{
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, GEngine->GetMediumFont(), Scale * TextSize);
	Label(Text, Color, (Canvas->ClipX - W) * 0.5f, Y, Scale);
}

float ANightveilHUD::Wrapped(const FString& Text, const FLinearColor& Color, float X, float Y, float Width, float Scale, bool bCenter)
{
	UFont* Font = GEngine->GetMediumFont();
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	float W = 0.f, H = 0.f;
	auto Flush = [&]
	{
		GetTextSize(Line, W, H, Font, Scale * TextSize);
		Label(Line, Color, bCenter ? X + (Width - W) * 0.5f : X, Y, Scale);
		Y += H * 1.2f;
		Line.Reset();
	};
	for (const FString& Word : Words)
	{
		const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		GetTextSize(Longer, W, H, Font, Scale * TextSize);
		if (W > Width && !Line.IsEmpty())
		{
			Flush();
			Line = Word;
		}
		else
		{
			Line = Longer;
		}
	}
	if (!Line.IsEmpty())
	{
		Flush();
	}
	return Y;
}

void ANightveilHUD::Panel(float X, float Y, float W, float H)
{
	DrawRect(FLinearColor(0.012f, 0.014f, 0.018f, 0.88f), X, Y, W, H);
	DrawRect(FLinearColor(0.5f, 0.36f, 0.14f, 0.9f), X, Y, W, 2.f * S);
	DrawRect(FLinearColor(0.5f, 0.36f, 0.14f, 0.9f), X, Y + H - 2.f * S, W, 2.f * S);
}

// --- Frame ----------------------------------------------------------------------------------------

void ANightveilHUD::DrawHUD()
{
	Super::DrawHUD();
	ANightveilCharacter* Player = Cast<ANightveilCharacter>(GetOwningPawn());
	if (!Player || !Canvas)
	{
		return;
	}
	S = Canvas->ClipY / 1080.f;
	const UNightveilMission* Mission = UNightveilMission::Get(this);

	if (Player->IsMenuOpen())
	{
		DrawMenu(*Player);
		return;
	}
	if (Player->GetHurtFlash() > 0.f)
	{
		DrawRect(FLinearColor(0.5f, 0.f, 0.f, Player->GetHurtFlash() * 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	}
	if (Player->IsDead())
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		Centered(TEXT("YOU DIED"), Red, Canvas->ClipY * 0.5f - 40.f * S, 3.f * S);
		Centered(TEXT("Returning to the last safe place"), Dim, Canvas->ClipY * 0.5f + 30.f * S, 1.3f * S);
		return;
	}
	if (Mission && Mission->IsComplete() && !Mission->InDialogue())
	{
		DrawResults(*Mission);
		return;
	}

	DrawVitals(*Player);
	DrawAwareness();
	if (Mission && Mission->InDialogue())
	{
		DrawDialogue(*Mission);
		return;
	}
	if (Mission && Mission->IsReading())
	{
		DrawNote(*Mission);
		return;
	}
	if (Mission && Player->IsJournalOpen())
	{
		DrawJournal(*Player, *Mission);
		return;
	}
	if (Mission)
	{
		DrawSpeech(*Mission);
		if (Mission->IsRunning())
		{
			DrawTracker(*Mission);
		}
	}
	if (Player->IsWheelOpen())
	{
		DrawWheel(*Player);
		return;
	}
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.75f), Canvas->ClipX * 0.5f - 1.5f * S, Canvas->ClipY * 0.5f - 1.5f * S, 3.f * S, 3.f * S);
	DrawPrompts(*Player);
	if (Player->ShowHelp())
	{
		DrawHelp();
	}
}

void ANightveilHUD::DrawVitals(const ANightveilCharacter& Player)
{
	Bar(40.f * S, 40.f * S, 300.f * S, 14.f * S, Player.GetHealth() / Player.MaxHealth, FLinearColor(0.65f, 0.06f, 0.05f));
	Bar(40.f * S, 64.f * S, 240.f * S, 10.f * S, Player.GetMana() / Player.MaxMana, FLinearColor(0.1f, 0.35f, 0.8f));

	const FGearInfo* Gear = ANightveilCharacter::GetGear().FindByPredicate([&](const FGearInfo& G) { return G.Gear == Player.GetOffhand(); });
	Label(Gear->Ammo.IsNone() ? Gear->Name : FString::Printf(TEXT("%s  %d"), *Gear->Name, Player.GetSupply(Gear->Ammo)), Paper, 40.f * S, 84.f * S, 1.4f * S);
	Label(FString::Printf(TEXT("[R] Health %d   [T] Mana %d   Coins %d"), Player.GetSupply(TEXT("health_elixirs")), Player.GetSupply(TEXT("mana_elixirs")), Player.GetSupply(TEXT("coins"))),
		Dim, 40.f * S, 114.f * S, 1.f * S);

	const UNightveilMission* Mission = UNightveilMission::Get(this);
	if (Mission && Mission->IsRunning() && Player.IsTolerated())
	{
		Label(TEXT("Blending in"), FLinearColor(0.45f, 0.7f, 0.5f), 40.f * S, 140.f * S, 1.1f * S);
	}
}

void ANightveilHUD::DrawAwareness()
{
	// A meter over each person that fills as they notice you.
	for (TActorIterator<ANightveilGuard> It(GetWorld()); It; ++It)
	{
		if (!It->IsActive() || It->GetSuspicion() < 0.03f)
		{
			continue;
		}
		const FVector Screen = Project(It->GetActorLocation() + FVector(0.f, 0.f, 135.f), true);
		if (Screen.Z <= 0.f)
		{
			continue;
		}
		const bool bFighting = It->GetState() == EGuardState::Combat || It->GetState() == EGuardState::Staggered;
		const FLinearColor Color = bFighting ? FLinearColor(0.9f, 0.1f, 0.05f) : It->GetState() == EGuardState::Investigate ? FLinearColor(0.95f, 0.6f, 0.1f) : FLinearColor(0.9f, 0.9f, 0.9f);
		for (int32 i = 0; i < 3; ++i)
		{
			const bool bLit = It->GetSuspicion() > i / 3.f;
			const float W = (10.f + i * 8.f) * S;
			DrawRect(bLit ? Color : FLinearColor(0.f, 0.f, 0.f, 0.4f), Screen.X - W * 0.5f, Screen.Y - i * 8.f * S, W, 5.f * S);
		}
	}
}

void ANightveilHUD::DrawPrompts(const ANightveilCharacter& Player)
{
	const float Y = Canvas->ClipY * 0.5f + 90.f * S;
	const FString Prompt = Player.GetFocusPrompt();
	if (Player.IsChoking())
	{
		Centered(TEXT("Hold F"), FLinearColor::White, Y, 1.3f * S);
		Bar(Canvas->ClipX * 0.5f - 90.f * S, Y + 35.f * S, 180.f * S, 8.f * S, Player.GetChokeProgress(), Paper);
	}
	else if (Player.GetCarried())
	{
		Centered(TEXT("[F] Put down"), Paper, Y, 1.3f * S);
	}
	else if (!Prompt.IsEmpty())
	{
		Centered(TEXT("[F] ") + Prompt, Paper, Y, 1.3f * S);
	}
	else if (Player.FindTakedownTarget())
	{
		Centered(TEXT("[LMB] Assassinate     [F] Choke out"), Paper, Y, 1.3f * S);
	}
}

// --- Gear wheel -----------------------------------------------------------------------------------

void ANightveilHUD::DrawWheel(const ANightveilCharacter& Player)
{
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);

	const TArray<FGearInfo>& Gear = ANightveilCharacter::GetGear();
	const int32 Slot = Player.GetWheelSlot();
	for (int32 i = 0; i < Gear.Num(); ++i)
	{
		const float Angle = i * UE_TWO_PI / Gear.Num();
		const FVector2D At = Center + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * 290.f * S;
		const bool bPicked = Slot == i || (Slot == INDEX_NONE && Player.GetOffhand() == Gear[i].Gear);
		const float W = 220.f * S, H = 84.f * S;
		DrawRect(bPicked ? FLinearColor(0.35f, 0.22f, 0.06f, 0.95f) : FLinearColor(0.02f, 0.022f, 0.028f, 0.9f), At.X - W * 0.5f, At.Y - H * 0.5f, W, H);
		DrawRect(bPicked ? Gold : FLinearColor(0.3f, 0.25f, 0.17f), At.X - W * 0.5f, At.Y - H * 0.5f, W, 3.f * S);
		Label(FString::Printf(TEXT("%d  %s"), i + 1, *Gear[i].Name), bPicked ? FLinearColor::White : Paper, At.X - W * 0.5f + 14.f * S, At.Y - 28.f * S, 1.35f * S);
		const FString Detail = Gear[i].Ammo.IsNone() ? FString(TEXT("Uses mana")) : FString::Printf(TEXT("%d left"), Player.GetSupply(Gear[i].Ammo));
		Label(Detail, Dim, At.X - W * 0.5f + 14.f * S, At.Y + 8.f * S, 1.f * S);
		if (bPicked)
		{
			DrawLine(Center.X, Center.Y, Center.X + (At.X - Center.X) * 0.45f, Center.Y + (At.Y - Center.Y) * 0.45f, Gold, 3.f * S);
			Centered(Gear[i].Hint, Paper, Center.Y + 420.f * S, 1.4f * S);
		}
	}
	const FVector2D Cursor = Center + FVector2D(Player.GetWheelCursor().X, -Player.GetWheelCursor().Y) * 120.f * S;
	DrawRect(FLinearColor::White, Cursor.X - 4.f * S, Cursor.Y - 4.f * S, 8.f * S, 8.f * S);
}

// --- Story ----------------------------------------------------------------------------------------

void ANightveilHUD::DrawTracker(const UNightveilMission& Mission)
{
	// Title card for the first moments, then the current main objective in the corner.
	const float Time = Mission.GetMissionTime();
	if (Time < 9.f)
	{
		const float Alpha = FMath::Clamp(FMath::Min(Time, 9.f - Time), 0.f, 1.f);
		const float Y = Canvas->ClipY * 0.2f;
		Centered(Mission.GetTitle(), FLinearColor(Paper.R, Paper.G, Paper.B, Alpha), Y, 2.8f * S);
		Wrapped(Mission.GetIntro(), FLinearColor(Dim.R, Dim.G, Dim.B, Alpha), Canvas->ClipX * 0.25f, Y + 70.f * S, Canvas->ClipX * 0.5f, 1.4f * S, true);
		return;
	}
	const float W = 420.f * S;
	float Y = 40.f * S;
	for (const FMissionObjective& Objective : Mission.GetObjectives())
	{
		if (!Objective.bOptional && Objective.State == EObjectiveState::Active)
		{
			Y = Wrapped(Objective.Text, Paper, Canvas->ClipX - W - 40.f * S, Y, W, 1.2f * S) + 4.f * S;
		}
	}
	Label(TEXT("[J] Journal"), Dim, Canvas->ClipX - W - 40.f * S, Y, 1.f * S);

	Y = 190.f * S;
	for (const FToast& Toast : Mission.GetToasts())
	{
		const float Alpha = FMath::Clamp(float(Toast.Expires - GetWorld()->GetRealTimeSeconds()), 0.f, 1.f);
		Y = Wrapped(Toast.Text, FLinearColor(Gold.R, Gold.G, Gold.B, Alpha), 40.f * S, Y, 520.f * S, 1.25f * S) + 4.f * S;
	}
}

void ANightveilHUD::DrawSpeech(const UNightveilMission& Mission)
{
	const APawn* Player = GetOwningPawn();
	float Y = Canvas->ClipY - 250.f * S;
	// The latest few lines that can be heard.
	TArray<const FSubtitle*> Heard;
	for (const FSubtitle& Subtitle : Mission.GetSubtitles())
	{
		if (!Subtitle.Source.IsValid() || FVector::Dist(Subtitle.Source->GetActorLocation(), Player->GetActorLocation()) < 1500.f)
		{
			Heard.Add(&Subtitle);
		}
	}
	for (int32 i = FMath::Max(0, Heard.Num() - 3); i < Heard.Num(); ++i)
	{
		{
			const FSubtitle& Subtitle = *Heard[i];
			Y = Wrapped(Subtitle.Speaker + TEXT(": ") + Subtitle.Text, FLinearColor(0.92f, 0.92f, 0.92f), Canvas->ClipX * 0.25f, Y, Canvas->ClipX * 0.5f, 1.35f * S, true) + 4.f * S;
		}
	}
}

void ANightveilHUD::DrawDialogue(const UNightveilMission& Mission)
{
	const TArray<FDialogueOption>& Options = Mission.GetOptions();
	const float W = Canvas->ClipX * 0.56f;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float H = (170.f + Options.Num() * 36.f) * S;
	const float Y = Canvas->ClipY - H - 60.f * S;
	Panel(X, Y, W, H);
	Label(Mission.GetDialogueSpeaker(), Gold, X + 28.f * S, Y + 18.f * S, 1.5f * S);
	float Row = Wrapped(Mission.GetDialogueText(), FLinearColor(0.95f, 0.95f, 0.93f), X + 28.f * S, Y + 54.f * S, W - 56.f * S, 1.35f * S);
	Row = FMath::Max(Row + 8.f * S, Y + 128.f * S);
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		Label(FString::Printf(TEXT("%d   %s"), i + 1, *Options[i].Text), Paper, X + 28.f * S, Row + i * 36.f * S, 1.3f * S);
	}
	if (Options.IsEmpty())
	{
		Label(TEXT("[F] Continue"), Dim, X + 28.f * S, Row, 1.1f * S);
	}
}

void ANightveilHUD::DrawNote(const UNightveilMission& Mission)
{
	const float W = 720.f * S, H = 460.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = (Canvas->ClipY - H) * 0.5f;
	Panel(X, Y, W, H);
	Label(Mission.GetNoteTitle(), Gold, X + 40.f * S, Y + 34.f * S, 1.8f * S);
	Wrapped(Mission.GetNoteText(), Paper, X + 40.f * S, Y + 96.f * S, W - 80.f * S, 1.45f * S);
	Label(TEXT("[F] Close"), Dim, X + 40.f * S, Y + H - 46.f * S, 1.1f * S);
}

void ANightveilHUD::DrawJournal(const ANightveilCharacter& Player, const UNightveilMission& Mission)
{
	const float W = 1240.f * S, H = 800.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = (Canvas->ClipY - H) * 0.5f;
	Panel(X, Y, W, H);
	Label(Mission.GetTitle(), Gold, X + 40.f * S, Y + 30.f * S, 2.f * S);

	const float Column = 640.f * S;
	float Row = Y + 100.f * S;
	for (const bool bOptional : { false, true })
	{
		Label(bOptional ? TEXT("Opportunities and favours") : TEXT("Mission"), Gold, X + 40.f * S, Row, 1.3f * S);
		Row += 34.f * S;
		for (const FMissionObjective& Objective : Mission.GetObjectives())
		{
			if (Objective.bOptional != bOptional || Objective.State == EObjectiveState::Hidden)
			{
				continue;
			}
			const bool bActive = Objective.State == EObjectiveState::Active;
			const TCHAR* Mark = bActive ? TEXT("-  ") : Objective.State == EObjectiveState::Done ? TEXT("Done:  ") : TEXT("No longer needed:  ");
			Row = Wrapped(Mark + Objective.Text, bActive ? Paper : Dim, X + 56.f * S, Row, Column - 40.f * S, 1.2f * S) + 8.f * S;
		}
		Row += 20.f * S;
	}

	const float RightX = X + Column + 80.f * S;
	Row = Y + 100.f * S;
	Label(FString::Printf(TEXT("Powers   (tidestones: %d)"), Player.GetSupply(TEXT("tidestones"))), Gold, RightX, Row, 1.3f * S);
	Row += 34.f * S;
	for (int32 i = 0; i < ANightveilCharacter::GetUpgradeNames().Num(); ++i)
	{
		const bool bOwned = Player.HasUpgrade(i);
		const bool bCanBuy = !bOwned && Player.GetSupply(TEXT("tidestones")) > 0;
		Row = Wrapped(FString::Printf(TEXT("[%d] %s%s"), i + 1, *ANightveilCharacter::GetUpgradeNames()[i], bOwned ? TEXT("  (awake)") : TEXT("")),
			bOwned ? FLinearColor(0.45f, 0.7f, 0.5f) : bCanBuy ? Paper : Dim, RightX, Row, W - Column - 120.f * S, 1.2f * S) + 8.f * S;
	}
	Row += 20.f * S;
	Label(TEXT("Carrying"), Gold, RightX, Row, 1.3f * S);
	Row += 34.f * S;
	static const TPair<const TCHAR*, const TCHAR*> Things[] = {
		{ TEXT("item_invitation"), TEXT("Lord Pell's invitation") }, { TEXT("item_poison"), TEXT("Vial of nightbell") }, { TEXT("has_ledger"), TEXT("Hask's ledger") },
		{ TEXT("key_cell"), TEXT("Watchhouse cell key") }, { TEXT("key_side"), TEXT("Garden door key") }, { TEXT("item_lens"), TEXT("Mother Quill's lens") },
		{ TEXT("safe_code"), TEXT("Safe code: 4 9 6 1") } };
	for (const auto& Thing : Things)
	{
		const bool bGone = (FCString::Strcmp(Thing.Key, TEXT("item_lens")) == 0 && Mission.HasFact(TEXT("lens_returned")))
			|| (FCString::Strcmp(Thing.Key, TEXT("item_poison")) == 0 && Mission.HasFact(TEXT("wine_poisoned")))
			|| (FCString::Strcmp(Thing.Key, TEXT("has_ledger")) == 0 && Mission.HasFact(TEXT("hask_exposed")));
		if (Mission.HasFact(Thing.Key) && !bGone)
		{
			Label(Thing.Value, Paper, RightX, Row, 1.2f * S);
			Row += 28.f * S;
		}
	}
	Label(TEXT("[J] Close"), Dim, X + 40.f * S, Y + H - 46.f * S, 1.1f * S);
}

void ANightveilHUD::DrawResults(const UNightveilMission& Mission)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.82f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	float Y = Canvas->ClipY * 0.14f;
	Centered(TEXT("MISSION COMPLETE"), Gold, Y, 3.f * S);
	Y = Wrapped(Mission.GetEnding(), Paper, Canvas->ClipX * 0.25f, Y + 90.f * S, Canvas->ClipX * 0.5f, 1.5f * S, true) + 40.f * S;

	int32 Favours = 0;
	for (const FMissionObjective& Objective : Mission.GetObjectives())
	{
		Favours += Objective.bOptional && Objective.State == EObjectiveState::Done;
	}
	const int32 Seconds = FMath::FloorToInt32(Mission.GetMissionTime());
	const TPair<FString, FString> Rows[] = {
		{ TEXT("Magistrate Hask"), Mission.GetOutcome() },
		{ TEXT("Mood in the city"), Mission.IsHighChaos() ? TEXT("Afraid") : TEXT("Hopeful") },
		{ TEXT("People killed"), FString::FromInt(Mission.GetKills()) },
		{ TEXT("People knocked out"), FString::FromInt(Mission.GetKnockouts()) },
		{ TEXT("Times spotted"), FString::FromInt(Mission.GetTimesSpotted()) },
		{ TEXT("Bodies found"), FString::FromInt(Mission.GetBodiesFound()) },
		{ TEXT("Opportunities and favours"), FString::FromInt(Favours) },
		{ TEXT("Time"), FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60) }
	};
	for (const auto& Row : Rows)
	{
		Label(Row.Key, Dim, Canvas->ClipX * 0.5f - 380.f * S, Y, 1.4f * S);
		Label(Row.Value, Paper, Canvas->ClipX * 0.5f + 20.f * S, Y, 1.4f * S);
		Y += 40.f * S;
	}
	if (Mission.GetKills() == 0)
	{
		Centered(TEXT("Clean Hands: nobody died tonight"), Gold, Y + 16.f * S, 1.5f * S);
	}
	if (Mission.GetTimesSpotted() == 0)
	{
		Centered(TEXT("Ghost: never spotted"), Gold, Y + 50.f * S, 1.5f * S);
	}
	Centered(TEXT("[Enter] Play again   [Esc] Menu"), Paper, Canvas->ClipY * 0.9f, 1.4f * S);
}

void ANightveilHUD::DrawMenu(ANightveilCharacter& Player)
{
	const TArray<FString>& Items = ANightveilCharacter::GetMenuItems();
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const float RowHeight = 64.f * S;
	const float W = 620.f * S, H = 130.f * S + Items.Num() * RowHeight + 60.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = (Canvas->ClipY - H) * 0.4f;
	Panel(X, Y, W, H);
	Centered(TEXT("PAUSED"), Gold, Y + 34.f * S, 2.2f * S);

	const float Top = Y + 120.f * S;
	FVector2D Mouse;
	const APlayerController* PC = GetOwningPlayerController();
	const bool bMouse = PC && PC->GetMousePosition(Mouse.X, Mouse.Y);
	const int32 Under = bMouse && Mouse.X > X && Mouse.X < X + W && Mouse.Y >= Top ? FMath::FloorToInt32((Mouse.Y - Top) / RowHeight) : INDEX_NONE;
	Player.SetMenuHovered(Items.IsValidIndex(Under) && Under == Player.GetMenuIndex());
	if (bMouse && !Mouse.Equals(LastMouse, 1.0))
	{
		LastMouse = Mouse;
		if (Items.IsValidIndex(Under))
		{
			Player.SelectMenuItem(Under);
			Player.SetMenuHovered(true);
		}
	}

	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const bool bSelected = i == Player.GetMenuIndex();
		const float Row = Top + i * RowHeight;
		if (bSelected)
		{
			DrawRect(FLinearColor(0.55f, 0.38f, 0.12f, 0.75f), X + 30.f * S, Row, W - 60.f * S, RowHeight - 10.f * S);
		}
		Centered(bSelected && Player.IsMenuAsking() ? Items[i] + TEXT("? Progress will be lost. Press again") : Items[i], bSelected ? Paper : Dim, Row + 12.f * S, 1.3f * S);
	}
	Centered(TEXT("Up and down to choose, Enter or click to pick"), Dim, Y + H - 44.f * S, 1.f * S);
	DrawHelp();
}

void ANightveilHUD::DrawHelp()
{
	static const TCHAR* Lines[] = {
		TEXT("WASD move   Shift sprint   C sneak (sprinting: slide)   Space jump / climb   Q E lean"),
		TEXT("LMB sword   Ctrl block (time it to parry)   F talk, use, take   F from behind: choke"),
		TEXT("RMB use left hand   hold Tab: gear wheel   1 to 6: quick pick   V dark vision"),
		TEXT("J journal and powers   R health elixir   T mana elixir   H hide help   Esc menu")
	};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Lines); ++i)
	{
		Label(Lines[i], FLinearColor(0.8f, 0.8f, 0.8f, 0.85f), 40.f * S, Canvas->ClipY - (140.f - i * 28.f) * S, 1.f * S);
	}
}
