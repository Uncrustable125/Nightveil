#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "NightveilArmsAnimInstance.generated.h"

class UAnimSequence;

/** Which half of the first-person body an animation drives. */
UENUM(BlueprintType)
enum class ENightveilArmMask : uint8
{
	Both,
	Right,
	Left
};

/** One sequence sampled at a time and blended in at a weight. */
USTRUCT()
struct FNightveilAnimLayer
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Sequence = nullptr;

	float Time = 0.f;
	float Weight = 0.f;
	float Rate = 1.f;
	float BlendIn = 0.08f;
	float BlendOut = 0.15f;
	bool bLooping = true;
	/** Loops fade towards this; one-shots compute their own weight. */
	float TargetWeight = 0.f;
	ENightveilArmMask Mask = ENightveilArmMask::Both;
};

USTRUCT()
struct FNightveilArmsProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FNightveilArmsProxy() = default;
	explicit FNightveilArmsProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	TArray<FNightveilAnimLayer> Layers;
};

/**
 * Code-driven blender for the first-person arms.
 * Order: looping layers (idle, walk, sprint, block...), then one-shot actions per arm,
 * so the sword arm and the power arm can act independently.
 */
UCLASS(Transient)
class NIGHTVEIL_API UNightveilArmsAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	friend struct FNightveilArmsProxy;

public:
	/** Sets how strongly a looping animation should be shown. Call every frame or on change. */
	void SetLoop(UAnimSequence* Sequence, float TargetWeight, ENightveilArmMask Mask = ENightveilArmMask::Both, float Rate = 1.f);

	/** Plays a one-shot over the loops. Replaces any action on the same arm(s). */
	void PlayAction(UAnimSequence* Sequence, ENightveilArmMask Mask = ENightveilArmMask::Both, float Rate = 1.f, float BlendIn = 0.06f, float BlendOut = 0.15f);

	void StopAction(ENightveilArmMask Mask);

	/** Sequence playing as an action on the given arm, or null. */
	UAnimSequence* GetAction(ENightveilArmMask Mask) const;

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FNightveilArmsProxy(this); }

private:
	UPROPERTY(Transient)
	TArray<FNightveilAnimLayer> Loops;

	UPROPERTY(Transient)
	TArray<FNightveilAnimLayer> Actions;
};
