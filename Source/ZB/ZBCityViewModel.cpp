#include "ZBCityViewModel.h"

#include "AnimationRuntime.h"
#include "Camera/CameraTypes.h"
#include "Components/ArrowComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UnrealType.h"

namespace
{
	const FName HandsComponentName(TEXT("HandsSkeletal"));
	const FName RoleArmsComponentName(TEXT("ZBFirstPersonArmsSource"));
	const FName RolePoseComponentName(TEXT("ZBVisualMesh"));
	const FName HeadBoneName(TEXT("head"));
	const FName RightWeaponSocket(TEXT("weapon_r"));
	const FName LeftWeaponSocket(TEXT("weapon_l"));
	const FName RightHandBone(TEXT("hand_r"));
	const FName LeftHandBone(TEXT("hand_l"));
	constexpr float WeaponScanInterval = 0.15f;

	void RegisterDisplayMesh(ACharacter& Character, UMeshComponent& Display, const UMeshComponent& Source)
	{
		Display.SetupAttachment(Character.GetRootComponent());
		Display.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Display.SetGenerateOverlapEvents(false);
		Display.SetCanEverAffectNavigation(false);
		Display.SetCastShadow(false);
		Display.SetOnlyOwnerSee(true);
		Display.SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		for (int32 Index = 0; Index < Source.GetNumMaterials(); ++Index)
		{
			Display.SetMaterial(Index, Source.GetMaterial(Index));
		}
		Character.AddInstanceComponent(&Display);
		Display.RegisterComponent();
	}

	UClass* FindUsableItemClass()
	{
		return FindObject<UClass>(nullptr, TEXT("/Game/EasyTopDown/Blueprints/Systems/CharacterSystem/Actors/BP_UsableItem_Base.BP_UsableItem_Base_C"));
	}

	FName GetHoldingHand(const AActor& Item, const ACharacter& Character)
	{
		const FName Socket = Item.GetAttachParentSocketName();
		const USceneComponent* Root = Item.GetRootComponent();
		const USceneComponent* Parent = Root ? Root->GetAttachParent() : nullptr;
		const FName ParentName = Parent && Parent->GetOwner() == &Character ? Parent->GetFName() : NAME_None;
		if (Socket == RightWeaponSocket || Socket == RightHandBone || ParentName == TEXT("Socket_Equipped_R"))
		{
			return RightHandBone;
		}
		if (Socket == LeftWeaponSocket || Socket == LeftHandBone || ParentName == TEXT("Socket_Equipped_L"))
		{
			return LeftHandBone;
		}
		return NAME_None;
	}

	bool IsHeldUsableItem(const AActor& Item, const ACharacter& Character, const UClass& UsableItemClass)
	{
		if (!Item.IsA(&UsableItemClass) || GetHoldingHand(Item, Character).IsNone())
		{
			return false;
		}

		const FBoolProperty* Equipped = FindFProperty<FBoolProperty>(Item.GetClass(), TEXT("IsEquipped"));
		return !Equipped || Equipped->GetPropertyValue_InContainer(&Item);
	}

	bool CanFollowPose(const USkeletalMeshComponent* Mesh, const USkeletalMeshComponent* Pose)
	{
		return Mesh && Pose && Mesh->GetSkeletalMeshAsset() && Pose->GetSkeletalMeshAsset()
			&& Mesh->GetSkeletalMeshAsset()->GetSkeleton() == Pose->GetSkeletalMeshAsset()->GetSkeleton()
			&& Pose->GetBoneIndex(HeadBoneName) != INDEX_NONE;
	}

	FQuat GetWristToGripRotation(const USkeletalMeshComponent& Pose, FName Hand, FName Index, FName Thumb)
	{
		const FReferenceSkeleton& Skeleton = Pose.GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 HandIndex = Skeleton.FindBoneIndex(Hand);
		const int32 FingerIndex = Skeleton.FindBoneIndex(Index);
		const int32 ThumbIndex = Skeleton.FindBoneIndex(Thumb);
		if (HandIndex == INDEX_NONE || FingerIndex == INDEX_NONE || ThumbIndex == INDEX_NONE)
		{
			return FQuat::Identity;
		}

		const FTransform Wrist = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, HandIndex);
		const FVector Fingers = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, FingerIndex).GetLocation();
		const FVector ThumbJoint = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, ThumbIndex).GetLocation();
		const FQuat ReferenceGrip = FRotationMatrix::MakeFromXY(Fingers - Wrist.GetLocation(), ThumbJoint - Wrist.GetLocation()).ToQuat();
		return Wrist.GetRotation().Inverse() * ReferenceGrip;
	}

	FTransform GetAnimatedGrip(const USkeletalMeshComponent& Pose, FName Hand, const FQuat& WristOffset)
	{
		FTransform Grip = Pose.GetSocketTransform(Hand);
		Grip.SetRotation(Grip.GetRotation() * WristOffset);
		return Grip;
	}

	double GetMuzzleReach(const AActor& Item)
	{
		TInlineComponentArray<UArrowComponent*> Markers(&Item);
		for (const UArrowComponent* Marker : Markers)
		{
			if (Marker->GetFName() == TEXT("ShootDirectionArrow"))
			{
				return FVector::Distance(Item.GetActorLocation(), Marker->GetComponentLocation());
			}
		}
		return 0.0;
	}

	UMeshComponent* MakeWeaponDisplay(ACharacter& Character, UMeshComponent& Source)
	{
		if (USkeletalMeshComponent* SourceSkeletal = Cast<USkeletalMeshComponent>(&Source))
		{
			if (USkeletalMesh* Mesh = SourceSkeletal->GetSkeletalMeshAsset())
			{
				USkeletalMeshComponent* Display = NewObject<USkeletalMeshComponent>(&Character, NAME_None, RF_Transient);
				Display->SetSkeletalMeshAsset(Mesh);
				Display->SetLeaderPoseComponent(SourceSkeletal);
				RegisterDisplayMesh(Character, *Display, Source);
				return Display;
			}
		}
		else if (UStaticMeshComponent* SourceStatic = Cast<UStaticMeshComponent>(&Source))
		{
			if (UStaticMesh* Mesh = SourceStatic->GetStaticMesh())
			{
				UStaticMeshComponent* Display = NewObject<UStaticMeshComponent>(&Character, NAME_None, RF_Transient);
				Display->SetStaticMesh(Mesh);
				RegisterDisplayMesh(Character, *Display, Source);
				return Display;
			}
		}
		return nullptr;
	}
}

bool FZBCityViewModel::Initialize(ACharacter& Character)
{
	USkeletalMeshComponent* GameplayPose = Character.GetMesh();
	if (!GameplayPose || !GameplayPose->GetSkeletalMeshAsset())
	{
		return false;
	}

	TInlineComponentArray<USkeletalMeshComponent*> CharacterMeshes(&Character);
	const auto FindMesh = [&CharacterMeshes](FName Name) -> USkeletalMeshComponent*
	{
		USkeletalMeshComponent** Match = CharacterMeshes.FindByPredicate([Name](const USkeletalMeshComponent* Mesh)
		{
			return Mesh->GetFName() == Name;
		});
		return Match ? *Match : nullptr;
	};
	USkeletalMeshComponent* ArmSource = FindMesh(RoleArmsComponentName);
	USkeletalMeshComponent* Pose = FindMesh(RolePoseComponentName);
	if (!CanFollowPose(ArmSource, Pose))
	{
		ArmSource = FindMesh(HandsComponentName);
		Pose = GameplayPose;
	}
	if (!CanFollowPose(ArmSource, Pose))
	{
		return false;
	}

	USkeletalMeshComponent* Arms = NewObject<USkeletalMeshComponent>(&Character, TEXT("ZBFirstPersonArms"), RF_Transient);
	Arms->SetSkeletalMeshAsset(ArmSource->GetSkeletalMeshAsset());
	Arms->SetLeaderPoseComponent(Pose);
	RegisterDisplayMesh(Character, *Arms, *ArmSource);
	BoundCharacter = &Character;
	GameplayPoseSource = GameplayPose;
	DisplayPoseSource = Pose;
	DisplayArms = Arms;
	const auto KeepPoseUpdated = [this](USkeletalMeshComponent& Mesh)
	{
		SavedPoseTickOptions.Add(&Mesh, Mesh.VisibilityBasedAnimTickOption);
		Mesh.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	};
	KeepPoseUpdated(*GameplayPose);
	if (Pose != GameplayPose)
	{
		KeepPoseUpdated(*Pose);
		LeftWrist = {
			GetWristToGripRotation(*GameplayPose, LeftHandBone, TEXT("index_01_l"), TEXT("thumb_01_l")),
			GetWristToGripRotation(*Pose, LeftHandBone, TEXT("indexFinger_01_l"), TEXT("thumb_01_l"))
		};
		RightWrist = {
			GetWristToGripRotation(*GameplayPose, RightHandBone, TEXT("index_01_r"), TEXT("thumb_01_r")),
			GetWristToGripRotation(*Pose, RightHandBone, TEXT("indexFinger_01_r"), TEXT("thumb_01_r"))
		};
	}
	for (USkeletalMeshComponent* Mesh : CharacterMeshes)
	{
		BodyOwnerVisibility.Add(Mesh, Mesh->bOwnerNoSee);
		Mesh->SetOwnerNoSee(true);
	}
	return true;
}

void FZBCityViewModel::RefreshHeldWeapon(ACharacter& Character)
{
	TArray<UMeshComponent*> HeldMeshes;
	if (const UClass* UsableItemClass = FindUsableItemClass())
	{
		TArray<AActor*> AttachedActors;
		Character.GetAttachedActors(AttachedActors, true, true);
		for (AActor* Item : AttachedActors)
		{
			if (IsValid(Item) && IsHeldUsableItem(*Item, Character, *UsableItemClass))
			{
				TInlineComponentArray<UMeshComponent*> Meshes(Item);
				HeldMeshes.Append(Meshes);
			}
		}
	}

	for (int32 Index = WeaponParts.Num() - 1; Index >= 0; --Index)
	{
		const FWeaponPart& Part = WeaponParts[Index];
		if (!Part.Source.IsValid() || !HeldMeshes.Contains(Part.Source.Get()))
		{
			if (UMeshComponent* Source = Part.Source.Get())
			{
				Source->SetOwnerNoSee(Part.bSourceOwnerNoSee);
				if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source))
				{
					Skeletal->VisibilityBasedAnimTickOption = Part.SourceTickOption;
				}
			}
			if (UMeshComponent* Display = Part.Display.Get())
			{
				Display->DestroyComponent();
			}
			WeaponParts.RemoveAtSwap(Index);
		}
	}

	for (UMeshComponent* Source : HeldMeshes)
	{
		if (!IsValid(Source) || WeaponParts.ContainsByPredicate([Source](const FWeaponPart& Part)
		{
			return Part.Source.Get() == Source;
		}))
		{
			continue;
		}
		if (UMeshComponent* Display = MakeWeaponDisplay(Character, *Source))
		{
			FWeaponPart& Part = WeaponParts.AddDefaulted_GetRef();
			Part.Source = Source;
			Part.Display = Display;
			Part.bSourceOwnerNoSee = Source->bOwnerNoSee;
			if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source))
			{
				Part.SourceTickOption = Skeletal->VisibilityBasedAnimTickOption;
				Skeletal->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
			Source->SetOwnerNoSee(true);
		}
	}
}

void FZBCityViewModel::ClearHeldWeapon()
{
	for (const FWeaponPart& Part : WeaponParts)
	{
		if (UMeshComponent* Source = Part.Source.Get())
		{
			Source->SetOwnerNoSee(Part.bSourceOwnerNoSee);
			if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source))
			{
				Skeletal->VisibilityBasedAnimTickOption = Part.SourceTickOption;
			}
		}
		if (UMeshComponent* Display = Part.Display.Get())
		{
			Display->DestroyComponent();
		}
	}
	WeaponParts.Reset();
	TimeUntilWeaponScan = 0.0f;
	GripFramingOffset = FVector::ZeroVector;
	GripFramingPitch = 0.0f;
}

void FZBCityViewModel::Update(ACharacter* Character, const FMinimalViewInfo& View, bool bFirstPerson, bool bAiming, float DeltaSeconds)
{
	if (!bFirstPerson || !IsValid(Character) || BoundCharacter.Get() != Character)
	{
		Reset();
	}
	if (!bFirstPerson || !IsValid(Character) || (!DisplayArms.IsValid() && !Initialize(*Character)))
	{
		return;
	}
	USkeletalMeshComponent* GameplayPose = GameplayPoseSource.Get();
	USkeletalMeshComponent* Pose = DisplayPoseSource.Get();
	USkeletalMeshComponent* Arms = DisplayArms.Get();
	if (!GameplayPose || !Pose || !Arms)
	{
		Reset();
		return;
	}

	const FQuat CameraRotation = View.Rotation.Quaternion();
	const FQuat MeshToCharacter = Character->GetActorQuat().Inverse() * Pose->GetComponentQuat();
	const FQuat ArmsRotation = CameraRotation * MeshToCharacter;
	const FVector MeshScale = Pose->GetComponentScale();
	const FVector LocalHead = Pose->GetSocketTransform(HeadBoneName, RTS_Component).GetLocation();
	const FVector HeadAnchor = View.Location + CameraRotation.RotateVector(FVector(10.0f, 0.0f, -6.0f));
	FTransform ArmsTransform(ArmsRotation, HeadAnchor - ArmsRotation.RotateVector(LocalHead * MeshScale), MeshScale);

	TimeUntilWeaponScan -= DeltaSeconds;
	if (TimeUntilWeaponScan <= 0.0f)
	{
		TimeUntilWeaponScan = WeaponScanInterval;
		RefreshHeldWeapon(*Character);
	}
	const FTransform PoseTransform = Pose->GetComponentTransform();
	const auto ToDisplayPose = [this, &PoseTransform, Pose, GameplayPose, Character](const FTransform& World, const AActor& Item)
	{
		const FName Hand = GetHoldingHand(Item, *Character);
		if (Pose == GameplayPose || Hand.IsNone())
		{
			return World.GetRelativeTransform(PoseTransform);
		}

		// Use the same grip space on both rigs. The animated hand bones have different local axes.
		const FWristOffsets& Wrist = Hand == LeftHandBone ? LeftWrist : RightWrist;
		const FTransform SourceGrip = GetAnimatedGrip(*GameplayPose, Hand, Wrist.Gameplay);
		const FTransform DisplayGrip = GetAnimatedGrip(*Pose, Hand, Wrist.Display);
		return (World.GetRelativeTransform(SourceGrip) * DisplayGrip).GetRelativeTransform(PoseTransform);
	};
	FVector DesiredFramingOffset = FVector::ZeroVector;
	FVector GripPivot = ArmsTransform.GetLocation();
	float DesiredFramingPitch = 0.0f;
	for (const FWeaponPart& Part : WeaponParts)
	{
		const UMeshComponent* Source = Part.Source.Get();
		const AActor* Item = Source ? Source->GetOwner() : nullptr;
		if (!Item || !Source->IsVisible() || Item->IsHidden())
		{
			continue;
		}

		// Lift the carry pose around the grip. Aiming uses the original pitch of the retargeted pose.
		const FVector GripInPose = ToDisplayPose(Item->GetActorTransform(), *Item).GetLocation();
		GripPivot = ArmsTransform.TransformPosition(GripInPose);
		const FVector GripInCamera = CameraRotation.UnrotateVector(GripPivot - View.Location);
		const double LowCarry = FMath::GetMappedRangeValueClamped(FVector2D(-30.0, -75.0), FVector2D(0.0, 1.0), GripInCamera.Z);
		DesiredFramingPitch = bAiming ? 0.0f : static_cast<float>(-72.0 * LowCarry);
		const float DisplayFOV = View.bUseFirstPersonParameters ? View.FirstPersonFOV : View.FOV;
		double Aspect = FMath::Max(1.0, static_cast<double>(View.AspectRatio));
		if (const APlayerController* Controller = Cast<APlayerController>(Character->GetController()))
		{
			int32 Width = 0;
			int32 Height = 0;
			Controller->GetViewportSize(Width, Height);
			if (Width > 0 && Height > 0)
			{
				Aspect = static_cast<double>(Width) / Height;
			}
		}

		const double MuzzleReach = bAiming && Pose != GameplayPose ? GetMuzzleReach(*Item) : 0.0;
		const bool bLongWeaponAim = MuzzleReach > 50.0;
		// Long weapons put their stock behind the hand. Give that geometry room in front of the camera.
		const double MinimumDepth = bLongWeaponAim ? FMath::Clamp(MuzzleReach + 8.0, 76.0, 100.0) : 45.0;
		const double Depth = FMath::Max(MinimumDepth, GripInCamera.X);
		const double HorizontalExtent = Depth * FMath::Tan(FMath::DegreesToRadians(DisplayFOV * 0.5));
		const double FramingHeight = bLongWeaponAim ? GripInCamera.Z - 10.0 : GripInCamera.Z;
		const FVector FramedGrip(
			Depth,
			FMath::Clamp(GripInCamera.Y, -HorizontalExtent * 0.65, HorizontalExtent * 0.65),
			FMath::Max(FramingHeight, -HorizontalExtent / Aspect * 0.75)
		);
		DesiredFramingOffset = FramedGrip - GripInCamera;
		break;
	}

	GripFramingOffset = FMath::VInterpTo(GripFramingOffset, DesiredFramingOffset, DeltaSeconds, 15.0f);
	GripFramingPitch = FMath::FInterpTo(GripFramingPitch, DesiredFramingPitch, DeltaSeconds, 15.0f);
	const FQuat CarryRotation(CameraRotation.GetAxisY(), FMath::DegreesToRadians(GripFramingPitch));
	ArmsTransform.SetRotation(CarryRotation * ArmsTransform.GetRotation());
	ArmsTransform.SetTranslation(GripPivot + CarryRotation.RotateVector(ArmsTransform.GetLocation() - GripPivot)
		+ CameraRotation.RotateVector(GripFramingOffset));
	Arms->SetWorldTransform(ArmsTransform);
	for (const FWeaponPart& Part : WeaponParts)
	{
		if (UMeshComponent* Display = Part.Display.Get())
		{
			const UMeshComponent* Source = Part.Source.Get();
			const AActor* Item = Source ? Source->GetOwner() : nullptr;
			const bool bVisible = Item && Source->IsVisible() && !Item->IsHidden();
			Display->SetVisibility(bVisible);
			if (bVisible)
			{
				const FTransform RelativeToPose = ToDisplayPose(Source->GetComponentTransform(), *Item);
				Display->SetWorldTransform(RelativeToPose * ArmsTransform);
			}
		}
	}
}

void FZBCityViewModel::Reset()
{
	ClearHeldWeapon();
	if (USkeletalMeshComponent* Arms = DisplayArms.Get())
	{
		Arms->DestroyComponent();
	}
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, bool>& State : BodyOwnerVisibility)
	{
		if (UPrimitiveComponent* Mesh = State.Key.Get())
		{
			Mesh->SetOwnerNoSee(State.Value);
		}
	}
	for (const TPair<TWeakObjectPtr<USkeletalMeshComponent>, EVisibilityBasedAnimTickOption>& State : SavedPoseTickOptions)
	{
		if (USkeletalMeshComponent* Pose = State.Key.Get())
		{
			Pose->VisibilityBasedAnimTickOption = State.Value;
		}
	}
	BodyOwnerVisibility.Reset();
	SavedPoseTickOptions.Reset();
	DisplayArms.Reset();
	DisplayPoseSource.Reset();
	GameplayPoseSource.Reset();
	BoundCharacter.Reset();
}
