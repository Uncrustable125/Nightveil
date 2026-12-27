#include "NightveilArmsAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimationPoseData.h"

void FNightveilArmsProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	// Snapshot game-thread state for the worker thread.
	const UNightveilArmsAnimInstance* Arms = CastChecked<UNightveilArmsAnimInstance>(InAnimInstance);
	Layers.Reset();
	Layers.Append(Arms->Loops);
	Layers.Append(Arms->Actions);
}

bool FNightveilArmsProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FReferenceSkeleton& RefSkeleton = Bones.GetReferenceSkeleton();
	const int32 NumBones = Output.Pose.GetNumBones();

	// 0 = shared (spine, head), 1 = right arm, 2 = left arm. Parents always precede children.
	TArray<uint8, TInlineAllocator<128>> Side;
	Side.SetNumZeroed(NumBones);
	static const FName RightRoot(TEXT("clavicle_r"));
	static const FName LeftRoot(TEXT("clavicle_l"));
	for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const FName Name = RefSkeleton.GetBoneName(Bones.MakeMeshPoseIndex(Bone).GetInt());
		const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
		Side[Bone.GetInt()] = Name == RightRoot ? 1 : Name == LeftRoot ? 2 : Parent.IsValid() ? Side[Parent.GetInt()] : 0;
	}

	bool bFirst = true;
	for (const FNightveilAnimLayer& Layer : Layers)
	{
		if (!Layer.Sequence || Layer.Weight <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		FPoseContext LayerPose(Output);
		LayerPose.ResetToRefPose();
		FAnimationPoseData PoseData(LayerPose);
		Layer.Sequence->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(Layer.Time), false, {}, Layer.bLooping));

		for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const uint8 BoneSide = Side[Bone.GetInt()];
			const bool bDriven = Layer.Mask == ENightveilArmMask::Both
				|| (Layer.Mask == ENightveilArmMask::Right && BoneSide == 1)
				|| (Layer.Mask == ENightveilArmMask::Left && BoneSide == 2);
			if (bDriven)
			{
				// The first layer replaces the reference pose so a fade never shows a T-pose.
				Output.Pose[Bone].BlendWith(LayerPose.Pose[Bone], bFirst ? 1.f : FMath::Min(Layer.Weight, 1.f));
			}
		}
		bFirst = false;
	}

	Output.Pose.NormalizeRotations();
	return true;
}

void UNightveilArmsAnimInstance::SetLoop(UAnimSequence* Sequence, float TargetWeight, ENightveilArmMask Mask, float Rate)
{
	if (!Sequence)
	{
		return;
	}
	FNightveilAnimLayer* Layer = Loops.FindByPredicate([&](const FNightveilAnimLayer& L) { return L.Sequence == Sequence && L.Mask == Mask; });
	if (!Layer)
	{
		Layer = &Loops.AddDefaulted_GetRef();
		Layer->Sequence = Sequence;
		Layer->Mask = Mask;
		Layer->Weight = Loops.Num() == 1 ? TargetWeight : 0.f;
	}
	Layer->TargetWeight = TargetWeight;
	Layer->Rate = Rate;
}

void UNightveilArmsAnimInstance::PlayAction(UAnimSequence* Sequence, ENightveilArmMask Mask, float Rate, float BlendIn, float BlendOut)
{
	if (!Sequence)
	{
		return;
	}
	// Older actions on the same arm stay underneath for the blend-in, then expire.
	for (FNightveilAnimLayer& Old : Actions)
	{
		if (Old.Mask == Mask || Mask == ENightveilArmMask::Both)
		{
			Old.TargetWeight = 0.f;
		}
	}
	FNightveilAnimLayer& Layer = Actions.AddDefaulted_GetRef();
	Layer.Sequence = Sequence;
	Layer.Mask = Mask;
	Layer.Rate = Rate;
	Layer.BlendIn = FMath::Max(BlendIn, 0.001f);
	Layer.BlendOut = FMath::Max(BlendOut, 0.001f);
	Layer.bLooping = false;
	Layer.TargetWeight = 1.f;
}

void UNightveilArmsAnimInstance::StopAction(ENightveilArmMask Mask)
{
	for (FNightveilAnimLayer& Layer : Actions)
	{
		if (Layer.Mask == Mask || Mask == ENightveilArmMask::Both)
		{
			Layer.TargetWeight = 0.f;
		}
	}
}

UAnimSequence* UNightveilArmsAnimInstance::GetAction(ENightveilArmMask Mask) const
{
	for (int32 i = Actions.Num() - 1; i >= 0; --i)
	{
		if (Actions[i].TargetWeight > 0.f && (Actions[i].Mask == Mask || Actions[i].Mask == ENightveilArmMask::Both))
		{
			return Actions[i].Sequence;
		}
	}
	return nullptr;
}

void UNightveilArmsAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	for (FNightveilAnimLayer& Layer : Loops)
	{
		const float Length = Layer.Sequence->GetPlayLength();
		Layer.Time = Length > 0.f ? FMath::Fmod(Layer.Time + DeltaSeconds * Layer.Rate, Length) : 0.f;
		Layer.Weight = FMath::FInterpTo(Layer.Weight, Layer.TargetWeight, DeltaSeconds, 12.f);
	}

	for (int32 i = Actions.Num() - 1; i >= 0; --i)
	{
		FNightveilAnimLayer& Layer = Actions[i];
		const float Length = Layer.Sequence->GetPlayLength();
		Layer.Time = FMath::Min(Layer.Time + DeltaSeconds * Layer.Rate, Length);
		if (Layer.Time >= Length - Layer.BlendOut * Layer.Rate)
		{
			Layer.TargetWeight = 0.f;
		}
		const float Speed = 1.f / (Layer.TargetWeight > 0.f ? Layer.BlendIn : Layer.BlendOut);
		Layer.Weight = FMath::FInterpConstantTo(Layer.Weight, Layer.TargetWeight, DeltaSeconds, Speed);
		if (Layer.TargetWeight <= 0.f && Layer.Weight <= 0.f)
		{
			Actions.RemoveAt(i);
		}
	}
}
