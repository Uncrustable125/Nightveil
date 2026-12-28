#include "NightveilCharacter.h"
#include "Nightveil.h"
#include "NightveilGrip.h"
#include "NightveilGuard.h"
#include "NightveilMission.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr float StandHalfHeight = 92.f;
	constexpr float SneakHalfHeight = 50.f;
	constexpr float StandEyes = 168.f;
	constexpr float SneakEyes = 88.f;

	/** Eye position inside the mannequin mesh. Must match EYE in Tools/make_animations.py. */
	const FVector MeshEye(0.f, 8.f, 165.f);

	const TCHAR* ArmsAnimNames[] = {
		TEXT("Idle"), TEXT("Walk"), TEXT("Sprint"), TEXT("Slide"), TEXT("Block"), TEXT("BlinkAim"), TEXT("CrossbowHold"), TEXT("Choke"),
		TEXT("Equip"), TEXT("Slash1"), TEXT("Slash2"), TEXT("Slash3"), TEXT("Parry"), TEXT("Assassinate"), TEXT("BlinkCast"),
		TEXT("CrossbowFire"), TEXT("DarkVision"), TEXT("Jump"), TEXT("Land"), TEXT("Mantle"), TEXT("HitReact"),
		TEXT("PistolFire"), TEXT("WindCast"), TEXT("Reach"), TEXT("Drink"), TEXT("Carry")
	};
}

ANightveilCharacter::ANightveilCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, StandHalfHeight);
	bUseControllerRotationYaw = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, StandEyes - StandHalfHeight));
	Camera->SetFieldOfView(95.f);
	// Arms and weapons render with their own lens and are scaled towards the eye, so they never poke through walls.
	Camera->bEnableFirstPersonFieldOfView = true;
	Camera->bEnableFirstPersonScale = true;
	Camera->FirstPersonFieldOfView = 70.f;
	Camera->FirstPersonScale = 0.6f;

	ArmsPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ArmsPivot"));
	ArmsPivot->SetupAttachment(Camera);

	ArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ArmsMesh"));
	ArmsMesh->SetupAttachment(ArmsPivot);
	ArmsMesh->SetRelativeLocationAndRotation(FVector(-MeshEye.Y, MeshEye.X, -MeshEye.Z), FRotator(0.f, -90.f, 0.f));
	ArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArmsMesh->SetOnlyOwnerSee(true);
	ArmsMesh->SetCastShadow(false);
	ArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	ArmsMesh->BoundsScale = 4.f;

	auto MakeWeapon = [this](const TCHAR* Name, const TCHAR* Bone)
	{
		UStaticMeshComponent* Weapon = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Weapon->SetupAttachment(ArmsMesh, Bone);
		Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Weapon->SetOnlyOwnerSee(true);
		Weapon->SetCastShadow(false);
		Weapon->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		Weapon->BoundsScale = 4.f;
		return Weapon;
	};
	Blade = MakeWeapon(TEXT("Blade"), TEXT("hand_r"));
	Crossbow = MakeWeapon(TEXT("Crossbow"), TEXT("hand_l"));
	Pistol = MakeWeapon(TEXT("Pistol"), TEXT("hand_l"));

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(Camera);
	MuzzleLight->SetRelativeLocation(FVector(70.f, -15.f, -10.f));
	MuzzleLight->SetLightColor(FLinearColor(1.f, 0.7f, 0.3f));
	MuzzleLight->SetIntensity(30000.f);
	MuzzleLight->SetAttenuationRadius(900.f);
	MuzzleLight->SetCastShadows(false);
	MuzzleLight->SetVisibility(false);

	BlinkMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlinkMarker"));
	BlinkMarker->SetupAttachment(GetCapsuleComponent());
	BlinkMarker->SetUsingAbsoluteLocation(true);
	BlinkMarker->SetUsingAbsoluteRotation(true);
	BlinkMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlinkMarker->SetCastShadow(false);
	BlinkMarker->SetHiddenInGame(true);

	BlinkLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlinkLight"));
	BlinkLight->SetupAttachment(BlinkMarker);
	BlinkLight->SetRelativeLocation(FVector(0.f, 0.f, 40.f));
	BlinkLight->SetLightColor(FLinearColor(0.25f, 0.55f, 1.f));
	BlinkLight->SetIntensity(3000.f);
	BlinkLight->SetAttenuationRadius(350.f);
	BlinkLight->SetCastShadows(false);
	BlinkLight->SetVisibility(false);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GetNavAgentPropertiesRef().bCanCrouch = true;
	Move->SetCrouchedHalfHeight(SneakHalfHeight);
	Move->bCanWalkOffLedgesWhenCrouching = true;
	Move->JumpZVelocity = 520.f;
	Move->GravityScale = 1.25f;
	Move->AirControl = 0.45f;
	Move->MaxAcceleration = 3200.f;
	Move->BrakingDecelerationWalking = 2600.f;
	Move->MaxStepHeight = 40.f;
}

void ANightveilCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!ArmsMesh->GetSkeletalMeshAsset())
	{
		ArmsMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
	}
	if (UMaterialInterface* Coat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Nightveil/Materials/M_Coat.M_Coat")))
	{
		for (int32 i = 0; i < ArmsMesh->GetNumMaterials(); ++i) { ArmsMesh->SetMaterial(i, Coat); }
	}
	ArmsMesh->SetAnimInstanceClass(UNightveilArmsAnimInstance::StaticClass());
	// The mesh rides on the camera, so keep only what belongs in view.
	for (const TCHAR* Bone : { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("neck_01") })
	{
		ArmsMesh->HideBoneByName(Bone, PBO_None);
	}

	for (const TCHAR* Name : ArmsAnimNames)
	{
		const FString Asset = FString::Printf(TEXT("/Game/Nightveil/Animations/Arms/A_Arms_%s.A_Arms_%s"), Name, Name);
		if (UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *Asset))
		{
			ArmsAnims.Add(Name, Sequence);
		}
		else
		{
			UE_LOG(LogNightveil, Error, TEXT("Missing arms animation %s. Run Tools/build_content.ps1."), *Asset);
		}
	}

	auto Equip = [this](UStaticMeshComponent* Component, const TCHAR* Asset, bool bRight)
	{
		if (!Component->GetStaticMesh())
		{
			Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Asset));
		}
		Component->SetRelativeTransform(NightveilGrip::Get(ArmsMesh->GetSkeletalMeshAsset(), bRight));
	};
	Equip(Blade, TEXT("/Game/Nightveil/Meshes/SM_Blade.SM_Blade"), true);
	Equip(Crossbow, TEXT("/Game/Nightveil/Meshes/SM_Crossbow.SM_Crossbow"), false);
	Equip(Pistol, TEXT("/Game/Nightveil/Meshes/SM_Pistol.SM_Pistol"), false);
	if (!BlinkMarker->GetStaticMesh())
	{
		BlinkMarker->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Nightveil/Meshes/SM_BlinkMarker.SM_BlinkMarker")));
	}

	Health = MaxHealth;
	Mana = ManaRegenTarget = MaxMana;
	Bolts = MaxBolts;
	Supplies = { { TEXT("darts"), 2 }, { TEXT("bullets"), 6 }, { TEXT("health_elixirs"), 1 }, { TEXT("mana_elixirs"), 1 }, { TEXT("coins"), 0 } };
	Checkpoint = GetActorTransform();
	LastControlRotation = GetControlRotation();
	SelectOffhand(EOffhand::Blink);
	UpdateArms();
	PlayArms(TEXT("Equip"), ENightveilArmMask::Right);
	UpdateSpeed();
}

// --- Input --------------------------------------------------------------------------------------

UInputAction* ANightveilCharacter::MakeAction(const TCHAR* Name, bool bAxis2D, bool bAxis1D)
{
	UInputAction* Action = NewObject<UInputAction>(this, Name);
	Action->ValueType = bAxis2D ? EInputActionValueType::Axis2D : bAxis1D ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
	InputActions.Add(Name, Action);
	return Action;
}

void ANightveilCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);

	InputMapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Nightveil"));
	// bSwizzle turns a key into forward/back (Y); bNegate flips it.
	auto Map = [this](UInputAction* Action, FKey Key, bool bNegate = false, bool bSwizzle = false)
	{
		FEnhancedActionKeyMapping& Mapping = InputMapping->MapKey(Action, Key);
		if (bNegate) { Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InputMapping)); }
		if (bSwizzle) { Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(InputMapping)); }
	};

	UInputAction* Move = MakeAction(TEXT("IA_Move"), true);
	Map(Move, EKeys::W, false, true);
	Map(Move, EKeys::S, true, true);
	Map(Move, EKeys::D);
	Map(Move, EKeys::A, true);
	Map(Move, EKeys::Gamepad_Left2D);
	Input->BindAction(Move, ETriggerEvent::Triggered, this, &ANightveilCharacter::OnMove);
	Input->BindAction(Move, ETriggerEvent::Completed, this, &ANightveilCharacter::OnMove);

	UInputAction* Look = MakeAction(TEXT("IA_Look"), true);
	Map(Look, EKeys::Mouse2D);
	Map(Look, EKeys::Gamepad_Right2D);
	Input->BindAction(Look, ETriggerEvent::Triggered, this, &ANightveilCharacter::OnLook);

	UInputAction* Lean = MakeAction(TEXT("IA_Lean"), false, true);
	Map(Lean, EKeys::E);
	Map(Lean, EKeys::Q, true);
	Input->BindAction(Lean, ETriggerEvent::Triggered, this, &ANightveilCharacter::OnLean);
	Input->BindAction(Lean, ETriggerEvent::Completed, this, &ANightveilCharacter::OnLean);

	// Buttons: pressed and (optionally) released.
	auto Button = [&](const TCHAR* Name, std::initializer_list<FKey> Keys, TFunction<void()> Pressed, TFunction<void()> Released = nullptr)
	{
		UInputAction* Action = MakeAction(Name);
		for (const FKey& Key : Keys) { Map(Action, Key); }
		Input->BindActionValueLambda(Action, ETriggerEvent::Started, [Pressed](const FInputActionValue&) { Pressed(); });
		if (Released)
		{
			Input->BindActionValueLambda(Action, ETriggerEvent::Completed, [Released](const FInputActionValue&) { Released(); });
		}
	};
	Button(TEXT("IA_Jump"), { EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }, [this] { JumpOrMantle(); }, [this] { StopJumping(); });
	Button(TEXT("IA_Sprint"), { EKeys::LeftShift, EKeys::Gamepad_LeftThumbstick }, [this] { SetSprinting(true); }, [this] { SetSprinting(false); });
	Button(TEXT("IA_Sneak"), { EKeys::C, EKeys::Gamepad_FaceButton_Right }, [this] { ToggleSneak(); });
	Button(TEXT("IA_Attack"), { EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger }, [this] { Attack(); });
	Button(TEXT("IA_Block"), { EKeys::LeftControl, EKeys::Gamepad_RightShoulder }, [this] { SetBlocking(true); }, [this] { SetBlocking(false); });
	Button(TEXT("IA_Offhand"), { EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger }, [this] { BeginOffhand(); }, [this] { EndOffhand(); });
	Button(TEXT("IA_Choke"), { EKeys::F, EKeys::Gamepad_FaceButton_Left }, [this] { PressInteract(); }, [this] { EndChoke(); });
	const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Numbers); ++i)
	{
		Button(*FString::Printf(TEXT("IA_Number%d"), i + 1), { Numbers[i] }, [this, i] { PressNumber(i + 1); });
	}
	Button(TEXT("IA_Wheel"), { EKeys::Tab, EKeys::MiddleMouseButton, EKeys::Gamepad_LeftShoulder }, [this] { OpenWheel(); }, [this] { CloseWheel(); });
	Button(TEXT("IA_NextGear"), { EKeys::MouseScrollUp, EKeys::Gamepad_DPad_Right }, [this] { CycleGear(1); });
	Button(TEXT("IA_LastGear"), { EKeys::MouseScrollDown, EKeys::Gamepad_DPad_Left }, [this] { CycleGear(-1); });
	Button(TEXT("IA_Journal"), { EKeys::J, EKeys::Gamepad_Special_Left }, [this] { ToggleJournal(); });
	Button(TEXT("IA_DrinkHealth"), { EKeys::R }, [this] { DrinkElixir(false); });
	Button(TEXT("IA_DrinkMana"), { EKeys::T }, [this] { DrinkElixir(true); });
	Button(TEXT("IA_Confirm"), { EKeys::Enter }, [this] { Confirm(); });
	Button(TEXT("IA_DarkVision"), { EKeys::V, EKeys::Gamepad_DPad_Up }, [this] { ToggleDarkVision(); });
	Button(TEXT("IA_Help"), { EKeys::H }, [this] { bShowHelp = !bShowHelp; });

	// The pause menu shares keys with the game, and has to work while everything else is stopped.
	auto MenuButton = [&](const TCHAR* Name, std::initializer_list<FKey> Keys, TFunction<void()> Pressed)
	{
		Button(Name, Keys, Pressed);
		InputActions[Name]->bTriggerWhenPaused = true;
		InputActions[Name]->bConsumeInput = false;
	};
	MenuButton(TEXT("IA_Menu"), { EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right }, [this] { ToggleMenu(); });
	MenuButton(TEXT("IA_MenuUp"), { EKeys::W, EKeys::Up, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }, [this] { SelectMenuItem(MenuIndex - 1); });
	MenuButton(TEXT("IA_MenuDown"), { EKeys::S, EKeys::Down, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }, [this] { SelectMenuItem(MenuIndex + 1); });
	MenuButton(TEXT("IA_MenuPick"), { EKeys::Enter, EKeys::SpaceBar, EKeys::F, EKeys::Gamepad_FaceButton_Bottom }, [this] { PickMenuItem(); });
	MenuButton(TEXT("IA_MenuClick"), { EKeys::LeftMouseButton }, [this] { if (bMenuHovered) { PickMenuItem(); } });

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->ClearAllMappings();
			Subsystem->AddMappingContext(InputMapping, 0);
		}
	}
}

void ANightveilCharacter::OnMove(const FInputActionValue& Value)
{
	MoveInput = Value.Get<FVector2D>();
	if (IsDead() || IsChoking() || IsSliding() || IsInputBlocked())
	{
		return;
	}
	AddMovementInput(GetActorForwardVector(), MoveInput.Y);
	AddMovementInput(GetActorRightVector(), MoveInput.X);
}

void ANightveilCharacter::OnLook(const FInputActionValue& Value)
{
	const FVector2D Look = Value.Get<FVector2D>() * LookSensitivity;
	if (bWheelOpen)
	{
		MoveWheelCursor(Look * 0.25f);
	}
	else if (!IsDead() && !IsInputBlocked())
	{
		AddControllerYawInput(Look.X);
		AddControllerPitchInput(-Look.Y);
	}
}

void ANightveilCharacter::OnLean(const FInputActionValue& Value)
{
	SetLean(Value.Get<float>());
}

// --- Movement -----------------------------------------------------------------------------------

bool ANightveilCharacter::IsSprinting() const
{
	return bWantsSprint && !bIsCrouched && !bBlocking && !IsChoking() && !Carried.IsValid()
		&& FVector::DotProduct(GetVelocity(), GetActorForwardVector()) > WalkSpeed * 0.5f;
}

void ANightveilCharacter::UpdateSpeed()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = bBlocking || bAimingBlink || Carried.IsValid() ? WalkSpeed * 0.7f : IsSprinting() ? SprintSpeed : WalkSpeed;
	Move->MaxWalkSpeedCrouched = IsSliding() ? SlideSpeed : SneakSpeed;
}

void ANightveilCharacter::SetSprinting(bool bNewSprinting)
{
	bWantsSprint = bNewSprinting;
	if (bWantsSprint && bIsCrouched && !IsSliding())
	{
		UnCrouch();
	}
}

void ANightveilCharacter::ToggleSneak()
{
	if (IsDead() || bScripted)
	{
		return;
	}
	if (IsSprinting() && GetCharacterMovement()->IsMovingOnGround())
	{
		StartSlide();
	}
	else if (bIsCrouched)
	{
		StopSlide();
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void ANightveilCharacter::StartSlide()
{
	SlideLeft = SlideTime;
	Crouch();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeedCrouched = SlideSpeed;
	Move->GroundFriction = 0.f;
	Move->BrakingDecelerationWalking = 700.f;
	Move->Velocity = GetActorForwardVector() * SlideSpeed;
	if (!IsTolerated())
	{
		ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), 600.f);
	}
}

void ANightveilCharacter::StopSlide()
{
	if (SlideLeft <= 0.f)
	{
		return;
	}
	SlideLeft = 0.f;
	const UCharacterMovementComponent* Defaults = GetClass()->GetDefaultObject<ANightveilCharacter>()->GetCharacterMovement();
	GetCharacterMovement()->GroundFriction = Defaults->GroundFriction;
	GetCharacterMovement()->BrakingDecelerationWalking = Defaults->BrakingDecelerationWalking;
}

void ANightveilCharacter::JumpOrMantle()
{
	if (IsDead() || bScripted || IsChoking() || IsInputBlocked() || TryMantle())
	{
		return;
	}
	StopSlide();
	if (bIsCrouched)
	{
		UnCrouch();
	}
	if (GetCharacterMovement()->IsMovingOnGround())
	{
		PlayArms(TEXT("Jump"), ENightveilArmMask::Both);
	}
	Jump();
}

bool ANightveilCharacter::CapsuleFits(const FVector& Location, float HalfHeight) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CapsuleFits), false, this);
	return !GetWorld()->OverlapBlockingTestByProfile(Location, FQuat::Identity, GetCapsuleComponent()->GetCollisionProfileName(),
		FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetUnscaledCapsuleRadius() - 2.f, HalfHeight - 2.f), Params);
}

bool ANightveilCharacter::TryMantle(float MinHeight)
{
	if (IsDead() || bScripted || IsChoking())
	{
		return false;
	}
	const FVector Location = GetActorLocation();
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = Location.Z - HalfHeight;
	const FVector Over = Location + GetActorForwardVector() * 75.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(Mantle), false, this);
	FHitResult Ledge;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Ledge, FVector(Over.X, Over.Y, Feet + MantleReach), FVector(Over.X, Over.Y, Feet + MinHeight), ECC_Visibility, Params);
	if (!bHit || Ledge.bStartPenetrating || Ledge.ImpactNormal.Z < 0.7f || Cast<APawn>(Ledge.GetActor()))
	{
		return false;
	}

	// Stand on the ledge if there is room, otherwise crawl in crouched.
	FVector End = Ledge.ImpactPoint + FVector(0.f, 0.f, StandHalfHeight + 3.f);
	const bool bStand = CapsuleFits(End, StandHalfHeight);
	if (!bStand)
	{
		End = Ledge.ImpactPoint + FVector(0.f, 0.f, SneakHalfHeight + 3.f);
		if (!CapsuleFits(End, SneakHalfHeight))
		{
			return false;
		}
	}
	const FVector Via(Location.X, Location.Y, FMath::Max(Location.Z, End.Z));
	if (GetWorld()->LineTraceTestByChannel(Location, Via + FVector(0.f, 0.f, 40.f), ECC_Visibility, Params))
	{
		return false;
	}

	StopSlide();
	if (!bStand)
	{
		Crouch();
	}
	else if (bIsCrouched)
	{
		UnCrouch();
	}
	const float Height = Ledge.ImpactPoint.Z - Feet;
	StartScriptedMove(Via, End, FMath::GetMappedRangeValueClamped(FVector2D(45.f, MantleReach), FVector2D(0.3f, 0.55f), Height));
	PlayArms(TEXT("Mantle"), ENightveilArmMask::Both);
	return true;
}

void ANightveilCharacter::StartScriptedMove(const FVector& Via, const FVector& End, float Duration)
{
	bScripted = true;
	ScriptStart = GetActorLocation();
	ScriptVia = Via;
	ScriptEnd = End;
	ScriptTime = 0.f;
	ScriptDuration = FMath::Max(Duration, 0.01f);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
}

void ANightveilCharacter::UpdateScriptedMove(float DeltaSeconds)
{
	if (!bScripted)
	{
		return;
	}
	ScriptTime += DeltaSeconds;
	const float T = FMath::Min(ScriptTime / ScriptDuration, 1.f);
	const float Up = FMath::InterpEaseOut(0.f, 1.f, FMath::Min(T / 0.6f, 1.f), 2.f);
	const float Across = FMath::InterpEaseInOut(0.f, 1.f, FMath::Max((T - 0.5f) / 0.5f, 0.f), 2.f);
	const FVector Location = bBlinking
		? FMath::Lerp(ScriptStart, ScriptEnd, FMath::InterpEaseOut(0.f, 1.f, T, 1.6f))
		: FMath::Lerp(FMath::Lerp(ScriptStart, ScriptVia, Up), ScriptEnd, Across);
	SetActorLocation(Location);
	if (T >= 1.f)
	{
		bScripted = false;
		bBlinking = false;
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}

void ANightveilCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Impact = FMath::Abs(GetCharacterMovement()->Velocity.Z);
	LandDip = FMath::Clamp(Impact / 1000.f, 0.f, 1.f);
	if (Impact > 350.f)
	{
		PlayArms(TEXT("Land"), ENightveilArmMask::Both);
		if (!IsTolerated())
		{
			ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), bIsCrouched ? 250.f : FMath::Min(Impact, 1000.f));
		}
	}
}

void ANightveilCharacter::UpdateFootsteps(float DeltaSeconds)
{
	if (!GetCharacterMovement()->IsMovingOnGround() || bIsCrouched)
	{
		return;
	}
	StepDistance += GetVelocity().Size2D() * DeltaSeconds;
	if (StepDistance > 190.f)
	{
		StepDistance = 0.f;
		UNightveilMission::PlaySound2D(this, TEXT("SFX_Step"), IsSprinting() ? 0.5f : 0.25f);
		if (IsTolerated())
		{
			return;
		}
		ANightveilGuard::ReportNoise(GetWorld(), GetActorLocation(), IsSprinting() ? 900.f : 450.f);
	}
}

// --- Camera and arms ----------------------------------------------------------------------------

void ANightveilCharacter::SetLean(float Direction)
{
	LeanInput = FMath::Clamp(Direction, -1.f, 1.f);
}

FVector ANightveilCharacter::GetEyeLocation() const
{
	return Camera->GetComponentLocation();
}

void ANightveilCharacter::UpdateCamera(float DeltaSeconds)
{
	const float TargetEyes = IsDead() ? 25.f : IsSliding() ? SneakEyes - 18.f : bIsCrouched ? SneakEyes : StandEyes;
	EyeHeight = FMath::FInterpTo(EyeHeight, TargetEyes, DeltaSeconds, 11.f);
	LandDip = FMath::FInterpTo(LandDip, 0.f, DeltaSeconds, 8.f);

	// Lean only as far as walls allow.
	float LeanTarget = IsSprinting() || bScripted || IsDead() ? 0.f : LeanInput;
	const float Relative = EyeHeight - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (LeanTarget != 0.f)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Lean), false, this);
		const FVector Base = GetActorLocation() + FVector(0.f, 0.f, Relative);
		const FVector Side = GetActorRightVector() * FMath::Sign(LeanTarget);
		if (GetWorld()->SweepSingleByChannel(Hit, Base, Base + Side * LeanDistance, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.f), Params))
		{
			LeanTarget *= Hit.Time;
		}
	}
	LeanAlpha = FMath::FInterpTo(LeanAlpha, LeanTarget, DeltaSeconds, 9.f);

	Camera->SetRelativeLocation(FVector(0.f, LeanAlpha * LeanDistance, Relative - LandDip * 16.f - FMath::Abs(LeanAlpha) * 6.f));
	FRotator View = GetControlRotation();
	View.Roll = LeanAlpha * LeanAngle + (IsSliding() ? -4.f : 0.f) + (IsDead() ? 60.f : 0.f);
	Camera->SetWorldRotation(View);

	const float Fov = bBlinking ? 118.f : IsSliding() ? 104.f : IsSprinting() ? 101.f : 95.f;
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, Fov, DeltaSeconds, bBlinking ? 25.f : 9.f));

	// Arms trail slightly behind the view.
	const FRotator Delta = (GetControlRotation() - LastControlRotation).GetNormalized();
	LastControlRotation = GetControlRotation();
	const FRotator Target(FMath::Clamp(-Delta.Pitch * 1.6f, -6.f, 6.f), FMath::Clamp(-Delta.Yaw * 1.6f, -8.f, 8.f), 0.f);
	Sway = FMath::RInterpTo(Sway, Target, DeltaSeconds, 10.f);
	const float Fall = FMath::Clamp(GetVelocity().Z * 0.004f, -3.f, 3.f);
	ArmsPivot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, bScripted ? 0.f : -Fall), Sway);
}

UAnimSequence* ANightveilCharacter::Anim(FName Name) const
{
	const TObjectPtr<UAnimSequence>* Found = ArmsAnims.Find(Name);
	return Found ? Found->Get() : nullptr;
}

UNightveilArmsAnimInstance* ANightveilCharacter::GetArms() const
{
	return Cast<UNightveilArmsAnimInstance>(ArmsMesh->GetAnimInstance());
}

void ANightveilCharacter::PlayArms(FName Name, ENightveilArmMask Mask, float Rate)
{
	if (UNightveilArmsAnimInstance* Arms = GetArms())
	{
		Arms->PlayAction(Anim(Name), Mask, Rate);
	}
}

void ANightveilCharacter::UpdateArms()
{
	UNightveilArmsAnimInstance* Arms = GetArms();
	if (!Arms)
	{
		return;
	}
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	const float Speed = bGrounded ? GetVelocity().Size2D() : 0.f;
	const bool bSprint = IsSprinting() && bGrounded;
	const float WalkWeight = bSprint || IsSliding() ? 0.f : FMath::Clamp(Speed / WalkSpeed, 0.f, 1.f);

	// The order here is the layering order, bottom to top.
	Arms->SetLoop(Anim(TEXT("Idle")), 1.f);
	Arms->SetLoop(Anim(TEXT("Walk")), WalkWeight, ENightveilArmMask::Both, FMath::Clamp(Speed / WalkSpeed, 0.6f, 1.2f));
	Arms->SetLoop(Anim(TEXT("Sprint")), bSprint ? 1.f : 0.f);
	Arms->SetLoop(Anim(TEXT("Slide")), IsSliding() ? 1.f : 0.f);
	const bool bBow = Offhand == EOffhand::Crossbow || Offhand == EOffhand::SleepDart;
	const bool bGun = Offhand == EOffhand::Pistol;
	Arms->SetLoop(Anim(TEXT("CrossbowHold")), (bBow || bGun) && !bSprint ? 1.f : 0.f, ENightveilArmMask::Left);
	Arms->SetLoop(Anim(TEXT("Carry")), Carried.IsValid() ? 1.f : 0.f);
	Arms->SetLoop(Anim(TEXT("BlinkAim")), bAimingBlink ? 1.f : 0.f, ENightveilArmMask::Left);
	Arms->SetLoop(Anim(TEXT("Block")), bBlocking ? 1.f : 0.f);
	Arms->SetLoop(Anim(TEXT("Choke")), IsChoking() ? 1.f : 0.f);

	// Hands that are climbing or grabbing are empty.
	const bool bTakedown = BusyLeft > 0.f;
	const bool bClimbing = IsMantling() && !bTakedown;
	const bool bLeftFree = !bClimbing && !bTakedown && !IsChoking() && !bBlocking && !Carried.IsValid();
	Crossbow->SetVisibility(bBow && bLeftFree);
	Pistol->SetVisibility(bGun && bLeftFree);
	Blade->SetVisibility(!IsChoking() && !bClimbing && !Carried.IsValid());
}

void ANightveilCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	TimeAlive += DeltaSeconds;
	MenuCooldown = FMath::Max(0.f, MenuCooldown - DeltaSeconds);
	HurtFlash = FMath::Max(0.f, HurtFlash - DeltaSeconds * 1.6f);
	BlockTime += DeltaSeconds;
	BusyLeft = FMath::Max(0.f, BusyLeft - DeltaSeconds);
	ReloadLeft = FMath::Max(0.f, ReloadLeft - DeltaSeconds);
	ComboResetLeft = FMath::Max(0.f, ComboResetLeft - DeltaSeconds);
	SlashLockLeft = FMath::Max(0.f, SlashLockLeft - DeltaSeconds);
	if (SlashLockLeft <= 0.f && bSlashQueued)
	{
		bSlashQueued = false;
		StartSlash();
	}

	if (IsSliding())
	{
		SlideLeft -= DeltaSeconds;
		if (SlideLeft <= 0.f || GetVelocity().Size2D() < SneakSpeed)
		{
			SlideLeft = KINDA_SMALL_NUMBER;
			StopSlide();
			if (bWantsSprint)
			{
				UnCrouch();
			}
		}
	}

	UpdateScriptedMove(DeltaSeconds);
	// Catch ledges while airborne if the player is pushing towards them.
	if (GetCharacterMovement()->IsFalling() && MoveInput.Y > 0.5f && GetVelocity().Z < 150.f)
	{
		TryMantle(70.f);
	}
	if (bBlockHeld && !bBlocking)
	{
		SetBlocking(true);
	}
	UpdateCover(DeltaSeconds);
	UpdateFocus();
	UpdateSpeed();
	UpdateFootsteps(DeltaSeconds);
	UpdateChoke(DeltaSeconds);
	UpdatePowers(DeltaSeconds);
	UpdateCamera(DeltaSeconds);
	UpdateBlinkAim();
	UpdateArms();
}
