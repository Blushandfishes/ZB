#pragma once

#include "CoreMinimal.h"
#include "Components/SkinnedMeshComponent.h"

class ACharacter;
class UMeshComponent;
class UPrimitiveComponent;
class USkeletalMeshComponent;
struct FMinimalViewInfo;

class FZBCityViewModel
{
public:
	void Update(ACharacter* Character, const FMinimalViewInfo& View, bool bFirstPerson, bool bAiming, float DeltaSeconds);
	void Reset();

private:
	struct FWeaponPart
	{
		TWeakObjectPtr<UMeshComponent> Source;
		TWeakObjectPtr<UMeshComponent> Display;
		bool bSourceOwnerNoSee = false;
		EVisibilityBasedAnimTickOption SourceTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	};

	struct FWristOffsets
	{
		FQuat Gameplay = FQuat::Identity;
		FQuat Display = FQuat::Identity;
	};

	bool Initialize(ACharacter& Character);
	void RefreshHeldWeapon(ACharacter& Character);
	void ClearHeldWeapon();

	TWeakObjectPtr<ACharacter> BoundCharacter;
	TWeakObjectPtr<USkeletalMeshComponent> GameplayPoseSource;
	TWeakObjectPtr<USkeletalMeshComponent> DisplayPoseSource;
	TWeakObjectPtr<USkeletalMeshComponent> DisplayArms;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, bool> BodyOwnerVisibility;
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, EVisibilityBasedAnimTickOption> SavedPoseTickOptions;
	TArray<FWeaponPart> WeaponParts;
	FWristOffsets LeftWrist;
	FWristOffsets RightWrist;
	FVector GripFramingOffset = FVector::ZeroVector;
	float GripFramingPitch = 0.0f;
	float TimeUntilWeaponScan = 0.0f;
};
