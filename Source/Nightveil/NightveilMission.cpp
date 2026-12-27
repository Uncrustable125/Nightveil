#include "NightveilMission.h"
#include "Nightveil.h"
#include "NightveilCharacter.h"
#include "NightveilGuard.h"
#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	TArray<FString> Strings(const FJsonObject& Object, const TCHAR* Field)
	{
		TArray<FString> Out;
		Object.TryGetStringArrayField(Field, Out);
		return Out;
	}

	FStoryConditions Conditions(const FJsonObject& Object)
	{
		FStoryConditions C;
		C.Needs = Strings(Object, TEXT("needs"));
		C.Not = Strings(Object, TEXT("not"));
		C.Set = Strings(Object, TEXT("set"));
		Object.TryGetNumberField(TEXT("cost"), C.Cost);
		return C;
	}

	FString Text(const FJsonObject& Object, const TCHAR* Field)
	{
		FString Out;
		Object.TryGetStringField(Field, Out);
		return Out;
	}

	/** Walks nested objects; null if any step is missing. */
	TSharedPtr<FJsonObject> Find(const TSharedPtr<FJsonObject>& Root, std::initializer_list<FString> Path)
	{
		TSharedPtr<FJsonObject> Current = Root;
		for (const FString& Step : Path)
		{
			const TSharedPtr<FJsonObject>* Next = nullptr;
			if (!Current || !Current->TryGetObjectField(Step, Next))
			{
				return nullptr;
			}
			Current = *Next;
		}
		return Current;
	}

	template <typename FnType>
	void ForEachObject(const FJsonObject& Object, const TCHAR* Field, FnType Fn)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object.TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				Fn(*Value->AsObject());
			}
		}
	}

	USoundBase* LoadSound(const FString& Folder, const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Nightveil/Audio/%s/%s"), *Folder, *Name);
		return FPackageName::DoesPackageExist(Path) ? LoadObject<USoundBase>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
	}
}

UNightveilMission* UNightveilMission::Get(const UObject* Context)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UNightveilMission>() : nullptr;
}

bool UNightveilMission::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UNightveilMission::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Attenuation = NewObject<USoundAttenuation>(this);
	Attenuation->Attenuation.bAttenuate = true;
	Attenuation->Attenuation.bSpatialize = true;
	Attenuation->Attenuation.AttenuationShapeExtents = FVector(250.f);
	Attenuation->Attenuation.FalloffDistance = 2400.f;
	LoadStory();
}

bool UNightveilMission::LoadStory()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Nightveil/Story/story.json");
	FString Raw;
	if (!FFileHelper::LoadFileToString(Raw, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Story) || !Story)
	{
		UE_LOG(LogNightveil, Error, TEXT("Could not read %s. Check it for a missing comma or quote."), *Path);
		return false;
	}
	if (const TSharedPtr<FJsonObject> Info = Find(Story, { TEXT("mission") }))
	{
		Title = Text(*Info, TEXT("title"));
		Intro = Text(*Info, TEXT("intro"));
	}
	ForEachObject(*Story, TEXT("objectives"), [this](const FJsonObject& Object)
	{
		FMissionObjective& Objective = Objectives.AddDefaulted_GetRef();
		Objective.Text = Text(Object, TEXT("text"));
		Objective.When = Conditions(Object);
		Objective.Done = Strings(Object, TEXT("done"));
		Objective.Closed = Strings(Object, TEXT("closed"));
		Object.TryGetBoolField(TEXT("optional"), Objective.bOptional);
		ObjectiveIds.Add(Text(Object, TEXT("id")));
	});
	return true;
}

ANightveilCharacter* UNightveilMission::Player() const
{
	return Cast<ANightveilCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void UNightveilMission::BeginMission()
{
	bRunning = true;
	UpdateObjectives(false);
	PlaySound2D(this, TEXT("SFX_Ambience"), 0.5f);
}

// --- Facts ----------------------------------------------------------------------------------------

void UNightveilMission::SetFact(const FString& Fact)
{
	if (Facts.Contains(Fact))
	{
		return;
	}
	Facts.Add(Fact);
	UE_LOG(LogNightveil, Log, TEXT("Fact: %s"), *Fact);
	UpdateObjectives(true);
	OnFact.Broadcast(Fact);
}

void UNightveilMission::Apply(const TArray<FString>& Effects)
{
	for (const FString& Effect : Effects)
	{
		FString Name, Amount;
		if (Effect.StartsWith(TEXT("+")) && Effect.RightChop(1).Split(TEXT(":"), &Name, &Amount))
		{
			if (ANightveilCharacter* P = Player())
			{
				P->AddSupply(FName(*Name), FCString::Atoi(*Amount));
			}
		}
		else if (!Effect.IsEmpty())
		{
			SetFact(Effect);
		}
	}
}

bool UNightveilMission::Allows(const FStoryConditions& When) const
{
	for (const FString& Fact : When.Needs)
	{
		if (!HasFact(Fact)) { return false; }
	}
	for (const FString& Fact : When.Not)
	{
		if (HasFact(Fact)) { return false; }
	}
	return When.Cost <= 0 || (Player() && Player()->GetSupply(TEXT("coins")) >= When.Cost);
}

// --- Objectives -----------------------------------------------------------------------------------

EObjectiveState UNightveilMission::GetObjectiveState(const FString& Id) const
{
	const int32 Index = ObjectiveIds.IndexOfByKey(Id);
	return Index == INDEX_NONE ? EObjectiveState::Hidden : Objectives[Index].State;
}

void UNightveilMission::UpdateObjectives(bool bAnnounce)
{
	const auto Any = [this](const TArray<FString>& List) { return List.ContainsByPredicate([this](const FString& F) { return HasFact(F); }); };
	for (FMissionObjective& Objective : Objectives)
	{
		const EObjectiveState Old = Objective.State;
		if (Old == EObjectiveState::Done || Old == EObjectiveState::Closed)
		{
			continue;
		}
		// Something done before it was ever asked for still counts once it becomes known.
		const bool bKnown = Old == EObjectiveState::Active || Allows(Objective.When);
		if (Any(Objective.Done) && (bKnown || Objective.bOptional))
		{
			Objective.State = EObjectiveState::Done;
		}
		else if (Any(Objective.Closed) && bKnown)
		{
			Objective.State = EObjectiveState::Closed;
		}
		else if (bKnown)
		{
			Objective.State = EObjectiveState::Active;
		}
		if (bAnnounce && bRunning && Objective.State != Old && Objective.State != EObjectiveState::Closed)
		{
			const bool bDone = Objective.State == EObjectiveState::Done;
			Toast((bDone ? TEXT("Completed: ") : Objective.bOptional ? TEXT("New option: ") : TEXT("New objective: ")) + Objective.Text);
			PlaySound2D(this, bDone ? TEXT("SFX_Done") : TEXT("SFX_Objective"), 0.6f);
		}
	}
}

void UNightveilMission::Toast(const FString& InText)
{
	Toasts.Add({ InText, GetWorld()->GetRealTimeSeconds() + 5.0 });
	if (Toasts.Num() > 5)
	{
		Toasts.RemoveAt(0);
	}
}

// --- Dialogue -------------------------------------------------------------------------------------

FString UNightveilMission::SpeakerName(const FString& Who) const
{
	const TSharedPtr<FJsonObject> Speaker = Find(Story, { TEXT("speakers"), Who });
	return Speaker ? Text(*Speaker, TEXT("name")) : Who;
}

float UNightveilMission::Speak(const FString& LineId, const FString& InText, AActor* Source)
{
	const float Reading = 1.2f + InText.Len() * 0.055f;
	USoundBase* Voice = LoadSound(TEXT("Voice"), TEXT("VO_") + LineId);
	if (!Voice)
	{
		return Reading;
	}
	if (Source)
	{
		UGameplayStatics::SpawnSoundAtLocation(this, Voice, Source->GetActorLocation(), FRotator::ZeroRotator, 1.3f, 1.f, 0.f, Attenuation);
	}
	return FMath::Max(Voice->GetDuration() + 0.35f, 1.2f);
}

void UNightveilMission::StartDialogue(const FString& Id, ANightveilGuard* Speaker)
{
	const TSharedPtr<FJsonObject> Dialogue = Find(Story, { TEXT("dialogues"), Id });
	if (!Dialogue || InDialogue())
	{
		return;
	}
	FString Start;
	ForEachObject(*Dialogue, TEXT("start"), [&](const FJsonObject& Entry)
	{
		if (Start.IsEmpty() && Allows(Conditions(Entry)))
		{
			Start = Text(Entry, TEXT("goto"));
		}
	});
	if (Start.IsEmpty())
	{
		return;
	}
	DialogueId = Id;
	DialogueSpeaker = Speaker;
	Subtitles.Reset();
	GotoNode(Start);
}

void UNightveilMission::GotoNode(const FString& NodeName)
{
	const TSharedPtr<FJsonObject> Node = Find(Story, { TEXT("dialogues"), DialogueId, TEXT("nodes"), NodeName });
	if (!Node)
	{
		EndDialogue();
		return;
	}
	const FString Line = DialogueId + TEXT("_") + NodeName;
	LineSpeaker = SpeakerName(Text(*Node, TEXT("who")));
	LineText = Text(*Node, TEXT("text"));
	NodeNext = Text(*Node, TEXT("next"));
	Options.Reset();

	Apply(Strings(*Node, TEXT("set")));
	ForEachObject(*Node, TEXT("options"), [this](const FJsonObject& Entry)
	{
		FDialogueOption Option{ Text(Entry, TEXT("text")), Text(Entry, TEXT("goto")), Conditions(Entry) };
		if (Allows(Option.When))
		{
			Options.Add(Option);
		}
	});

	if (DialogueVoice)
	{
		DialogueVoice->Stop();
		DialogueVoice = nullptr;
	}
	if (USoundBase* Voice = LoadSound(TEXT("Voice"), TEXT("VO_") + Line))
	{
		DialogueVoice = UGameplayStatics::SpawnSound2D(this, Voice, 1.2f);
	}
	if (DialogueSpeaker.IsValid())
	{
		DialogueSpeaker->PlayGesture(TEXT("Talk"));
	}
}

void UNightveilMission::Choose(int32 Index)
{
	if (InDialogue() && Options.IsValidIndex(Index))
	{
		const FDialogueOption Option = Options[Index];
		Apply(Option.When.Set);
		PlaySound2D(this, TEXT("SFX_Click"), 0.5f);
		GotoNode(Option.Goto);
	}
}

void UNightveilMission::Advance()
{
	if (!InDialogue() || !Options.IsEmpty())
	{
		return;
	}
	if (NodeNext.IsEmpty())
	{
		EndDialogue();
	}
	else
	{
		GotoNode(NodeNext);
	}
}

void UNightveilMission::EndDialogue()
{
	if (DialogueVoice)
	{
		DialogueVoice->FadeOut(0.2f, 0.f);
		DialogueVoice = nullptr;
	}
	if (DialogueSpeaker.IsValid())
	{
		DialogueSpeaker->StopGesture();
	}
	DialogueId.Reset();
	DialogueSpeaker.Reset();
	Options.Reset();
	LineText.Reset();
}

void UNightveilMission::ShowNote(const FString& Id)
{
	if (const TSharedPtr<FJsonObject> Note = Find(Story, { TEXT("notes"), Id }))
	{
		NoteTitle = Text(*Note, TEXT("title"));
		NoteText = Text(*Note, TEXT("text"));
		Apply(Strings(*Note, TEXT("set")));
		PlaySound2D(this, TEXT("SFX_Page"), 0.7f);
	}
}

// --- Speech ---------------------------------------------------------------------------------------

void UNightveilMission::Bark(ANightveilGuard* Speaker, const FString& Kind)
{
	if (!Story || !Speaker)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	double& Last = LastBark.FindOrAdd(Speaker, -100.0);
	const bool bUrgent = Kind == TEXT("alert") || Kind == TEXT("body") || Kind == TEXT("scream");
	if (Now - Last < (bUrgent ? 1.5 : 4.0))
	{
		return;
	}
	const TSharedPtr<FJsonObject> Barks = Find(Story, { TEXT("barks") });
	const TArray<FString> Lines = Barks ? Strings(*Barks, *Kind) : TArray<FString>();
	const TArray<FString> Voices = Strings(*Story, Speaker->IsArmed() ? TEXT("barkVoices") : TEXT("screamVoices"));
	if (Lines.IsEmpty() || Voices.IsEmpty())
	{
		return;
	}
	Last = Now;
	const int32 Line = FMath::RandHelper(Lines.Num());
	const FString Voice = Speaker->VoiceId.IsEmpty() ? Voices[Speaker->GetUniqueID() % Voices.Num()] : Speaker->VoiceId;
	const float Duration = Speak(FString::Printf(TEXT("bark_%s_%d_%s"), *Kind, Line, *Voice), Lines[Line], Speaker);
	Subtitles.Add({ Speaker->IsArmed() && !Speaker->DisplayName.IsEmpty() ? Speaker->DisplayName : SpeakerName(Voice), Lines[Line], GetWorld()->GetRealTimeSeconds() + Duration, Speaker });
}

void UNightveilMission::PlayScene(const FString& Id, const TArray<TWeakObjectPtr<ANightveilGuard>>& Cast)
{
	if (!IsScenePlaying(Id) && Find(Story, { TEXT("scenes"), Id }))
	{
		FScene& Scene = Scenes.AddDefaulted_GetRef();
		Scene.Id = Id;
		Scene.Cast = Cast;
	}
}

bool UNightveilMission::IsScenePlaying(const FString& Id) const
{
	return Scenes.ContainsByPredicate([&](const FScene& S) { return S.Id == Id; });
}

bool UNightveilMission::SceneNextLine(FScene& Scene)
{
	const TSharedPtr<FJsonObject> Data = Find(Story, { TEXT("scenes"), Scene.Id });
	const TArray<TSharedPtr<FJsonValue>>& Lines = Data->GetArrayField(TEXT("lines"));
	if (!Lines.IsValidIndex(Scene.Line))
	{
		Apply(Strings(*Data, TEXT("set")));
		FinishedScenes.Add(Scene.Id);
		return false;
	}
	// Cast members are matched to speakers by order of first appearance.
	TArray<FString> Order;
	for (const TSharedPtr<FJsonValue>& Line : Lines)
	{
		Order.AddUnique(Text(*Line->AsObject(), TEXT("who")));
	}
	const FJsonObject& Line = *Lines[Scene.Line]->AsObject();
	const FString Who = Text(Line, TEXT("who"));
	const int32 Role = Order.IndexOfByKey(Who);
	ANightveilGuard* Speaker = Scene.Cast.IsValidIndex(Role) ? Scene.Cast[Role].Get() : nullptr;

	// Anyone knocked out, dead or fighting ends the conversation.
	for (const TWeakObjectPtr<ANightveilGuard>& Member : Scene.Cast)
	{
		if (!Member.IsValid() || !Member->IsCalm())
		{
			return false;
		}
	}
	const FString LineText_ = Text(Line, TEXT("text"));
	Scene.Wait = Speak(FString::Printf(TEXT("scene_%s_%d"), *Scene.Id, Scene.Line), LineText_, Speaker);
	Subtitles.Add({ Speaker && Speaker->IsArmed() && !Speaker->DisplayName.IsEmpty() ? Speaker->DisplayName : SpeakerName(Who), LineText_, GetWorld()->GetRealTimeSeconds() + Scene.Wait, Speaker });
	if (Speaker)
	{
		Speaker->PlayGesture(TEXT("Talk"), Scene.Wait);
	}
	++Scene.Line;
	return true;
}

// --- Sound ----------------------------------------------------------------------------------------

void UNightveilMission::PlaySound(const UObject* Context, const TCHAR* Name, const FVector& Location, float Volume)
{
	UNightveilMission* Mission = Get(Context);
	USoundBase* Sound = Mission ? LoadSound(TEXT("SFX"), Name) : nullptr;
	if (Sound)
	{
		UGameplayStatics::SpawnSoundAtLocation(Context, Sound, Location, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.94f, 1.06f), 0.f, Mission->Attenuation);
	}
}

void UNightveilMission::PlaySound2D(const UObject* Context, const TCHAR* Name, float Volume)
{
	if (USoundBase* Sound = LoadSound(TEXT("SFX"), Name))
	{
		UGameplayStatics::SpawnSound2D(Context, Sound, Volume);
	}
}

// --- Results --------------------------------------------------------------------------------------

void UNightveilMission::NotePersonDown(ANightveilGuard* Person, bool bKilled, FName Cause)
{
	(bKilled ? Kills : Knockouts) += 1;
	if (Person->StoryRole != TEXT("hask"))
	{
		return;
	}
	if (bKilled)
	{
		static const TMap<FName, FString> Outcomes = {
			{ TEXT("poison"), TEXT("Poisoned by his own private wine") },
			{ TEXT("chandelier"), TEXT("Crushed beneath his own chandelier") },
			{ TEXT("bullet"), TEXT("Shot, loudly") },
			{ TEXT("bolt"), TEXT("Killed by a crossbow bolt") },
			{ TEXT("blade"), TEXT("Killed by the blade") } };
		Outcome = Outcomes.FindRef(Outcomes.Contains(Cause) ? Cause : FName(TEXT("blade")));
		SetFact(TEXT("hask_dead"));
		SetFact(TEXT("hask_dealt"));
	}
	else
	{
		Toast(TEXT("Hask is unconscious. Carry him to Mara's boat."));
	}
}

FString UNightveilMission::GetEnding() const
{
	const TSharedPtr<FJsonObject> Endings = Find(Story, { TEXT("endings") });
	return Endings ? Text(*Endings, IsHighChaos() ? TEXT("high") : TEXT("low")) : FString();
}

void UNightveilMission::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Story)
	{
		return;
	}
	if (bRunning && !IsComplete())
	{
		MissionTime += DeltaSeconds;
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	Subtitles.RemoveAll([Now](const FSubtitle& S) { return S.Expires < Now; });
	Toasts.RemoveAll([Now](const FToast& T) { return T.Expires < Now; });

	for (int32 i = Scenes.Num() - 1; i >= 0; --i)
	{
		Scenes[i].Wait -= DeltaSeconds;
		if (Scenes[i].Wait <= 0.f && !SceneNextLine(Scenes[i]))
		{
			Scenes.RemoveAt(i);
		}
	}

	// Walking away or a fight breaking out ends a conversation.
	if (InDialogue() && DialogueSpeaker.IsValid())
	{
		const ANightveilCharacter* P = Player();
		if (!DialogueSpeaker->IsCalm() || !P || P->IsDead() || FVector::Dist(P->GetActorLocation(), DialogueSpeaker->GetActorLocation()) > 450.f)
		{
			EndDialogue();
		}
	}

	if (HasFact(TEXT("hask_exposed")) && Outcome.IsEmpty())
	{
		Outcome = TEXT("Arrested by Captain Wren");
		SetFact(TEXT("hask_dealt"));
	}
	if (HasFact(TEXT("hask_delivered")) && Outcome.IsEmpty())
	{
		Outcome = TEXT("Carried off to a very remote island");
		SetFact(TEXT("hask_dealt"));
	}
}
