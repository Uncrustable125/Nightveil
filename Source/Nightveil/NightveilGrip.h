#pragma once

#include "CoreMinimal.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

/**
 * Finds where a held weapon sits in a mannequin's fist, relative to the hand bone.
 * Weapon meshes use: origin = grip centre, +Z = out of the thumb side (blade), +X = along the knuckles (edge / barrel).
 * Tools/make_animations.py uses the same definition when posing hands.
 */
namespace NightveilGrip
{
	inline FTransform ComponentSpace(const FReferenceSkeleton& Skeleton, FName Bone)
	{
		FTransform Result = FTransform::Identity;
		for (int32 Index = Skeleton.FindBoneIndex(Bone); Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
		{
			Result = Result * Skeleton.GetRefBonePose()[Index];
		}
		return Result;
	}

	inline FTransform Get(const USkeletalMesh* Mesh, bool bRightHand)
	{
		if (!Mesh)
		{
			return FTransform::Identity;
		}
		const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
		const TCHAR* Suffix = bRightHand ? TEXT("_r") : TEXT("_l");
		auto Bone = [&](const TCHAR* Name) { return ComponentSpace(Skeleton, FName(*(FString(Name) + Suffix))); };

		const FTransform Hand = Bone(TEXT("hand"));
		const FVector Middle = Bone(TEXT("middle_01")).GetLocation();
		const FVector Fingers = (Middle - Hand.GetLocation()).GetSafeNormal();
		const FVector Across = Bone(TEXT("index_01")).GetLocation() - Bone(TEXT("pinky_01")).GetLocation();
		const FVector Thumb = (Across - Fingers * FVector::DotProduct(Across, Fingers)).GetSafeNormal();
		const FVector Palm = bRightHand ? FVector::CrossProduct(Fingers, Thumb) : FVector::CrossProduct(Thumb, Fingers);

		const FTransform Grip(FRotationMatrix::MakeFromXZ(Fingers, Thumb).ToQuat(), Middle - Fingers * 1.f + Palm * 3.5f);
		return Grip.GetRelativeTransform(Hand);
	}
}
