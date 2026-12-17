#include "ZBZombieSpawnPlacement.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "ZBCityExtraction.h"
#include "ZBCityPlayerStart.h"
#include "ZBZombieSpawnZone.h"

namespace
{
	constexpr int32 SamplesPerAttempt = 8;
	constexpr int32 CandidatePathChecksPerAttempt = 2;

	struct FZoneBounds
	{
		explicit FZoneBounds(const UBoxComponent& Box)
			: Center(Box.GetComponentLocation()), Rotation(Box.GetComponentQuat()), Extent(Box.GetScaledBoxExtent().GetAbs())
		{
		}

		bool Contains(const FVector& Location, double Tolerance = 0.0) const
		{
			const FVector Local = Rotation.UnrotateVector(Location - Center).GetAbs();
			return Local.X <= Extent.X + Tolerance && Local.Y <= Extent.Y + Tolerance
				&& Local.Z <= Extent.Z + Tolerance;
		}

		double DistanceSquared(const FVector& Location) const
		{
			const FVector Local = Rotation.UnrotateVector(Location - Center).GetAbs() - Extent;
			return FVector(FMath::Max(0.0, Local.X), FMath::Max(0.0, Local.Y), FMath::Max(0.0, Local.Z)).SizeSquared();
		}

		FVector Center;
		FQuat Rotation;
		FVector Extent;
	};

	double SampleFraction(uint32 Index, uint32 Base)
	{
		double Value = 0.0;
		double Weight = 1.0 / Base;
		for (; Index; Index /= Base, Weight /= Base)
		{
			Value += static_cast<double>(Index % Base) * Weight;
		}
		return Value;
	}

	bool FindFloor(UWorld& World, const FZoneBounds& Bounds, const FVector& XY,
		const FCollisionQueryParams& Query, FVector& OutFloor)
	{
		const FVector AtCenterHeight(XY.X, XY.Y, Bounds.Center.Z);
		const FVector LocalXY = Bounds.Rotation.UnrotateVector(AtCenterHeight - Bounds.Center);
		const FVector LocalUp = Bounds.Rotation.UnrotateVector(FVector::UpVector);
		double MinHeight = -Bounds.Extent.Size();
		double MaxHeight = Bounds.Extent.Size();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Limit = Bounds.Extent[Axis] + 2.0;
			if (FMath::IsNearlyZero(LocalUp[Axis]))
			{
				if (FMath::Abs(LocalXY[Axis]) > Limit)
				{
					return false;
				}
				continue;
			}
			const double A = (-Limit - LocalXY[Axis]) / LocalUp[Axis];
			const double B = (Limit - LocalXY[Axis]) / LocalUp[Axis];
			MinHeight = FMath::Max(MinHeight, FMath::Min(A, B));
			MaxHeight = FMath::Min(MaxHeight, FMath::Max(A, B));
		}
		if (MinHeight > MaxHeight)
		{
			return false;
		}
		FHitResult Hit;
		if (!World.LineTraceSingleByChannel(Hit, AtCenterHeight + FVector(0.0, 0.0, MaxHeight),
			AtCenterHeight + FVector(0.0, 0.0, MinHeight), ECC_Pawn, Query)
			|| Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.71 || !Bounds.Contains(Hit.ImpactPoint, 2.0))
		{
			return false;
		}
		OutFloor = Hit.ImpactPoint;
		return true;
	}

	bool IsProtected(const AZBZombieSpawnZone& Zone, const UWorld& World, const FVector& Location,
		const FVector& PlayerLocation, const ZBZombieSpawnPlacement::FProtectionCache& Protection)
	{
		if (FVector::DistSquared2D(Location, PlayerLocation) < FMath::Square(Zone.PlayerBufferMeters * 100.0))
		{
			return true;
		}
		const double StartBufferSquared = FMath::Square(Zone.PlayerStartBufferMeters * 100.0);
		for (const TWeakObjectPtr<APlayerStart>& Start : Protection.Starts)
		{
			if (const APlayerStart* Actor = Start.Get())
			{
				if (FVector::DistSquared2D(Location, Actor->GetActorLocation()) < StartBufferSquared)
				{
					return true;
				}
			}
		}
		const UZBCityExtractionSubsystem* Extraction = World.GetSubsystem<UZBCityExtractionSubsystem>();
		const bool bRunSpawnKnown = Extraction && !Extraction->GetRunSpawnId().IsNone();
		const double ExitBufferSquared = FMath::Square(Zone.ExtractionBufferMeters * 100.0);
		for (const TWeakObjectPtr<AZBCityExtractionZone>& Exit : Protection.Exits)
		{
			const AZBCityExtractionZone* Actor = Exit.Get();
			if (Actor && Actor->bExtractionEnabled && Actor->ZoneBox
				&& (!bRunSpawnKnown || Extraction->IsExtractionZoneAllowed(Actor->ExtractionId))
				&& FZoneBounds(*Actor->ZoneBox).DistanceSquared(Location) < ExitBufferSquared)
			{
				return true;
			}
		}
		return false;
	}

	bool IsVisible(UWorld& World, const APlayerController& Player, const FMinimalViewInfo& View,
		const FVector& Center, double Radius, double HalfHeight, const FCollisionQueryParams& Trace)
	{
		int32 Width = 0;
		int32 Height = 0;
		Player.GetViewportSize(Width, Height);
		const FVector Side = FRotationMatrix(View.Rotation).GetUnitAxis(EAxis::Y) * Radius;
		const FVector Points[] = {
			Center,
			Center + FVector(0.0, 0.0, HalfHeight * 0.85),
			Center - FVector(0.0, 0.0, HalfHeight * 0.65),
			Center + Side,
			Center - Side
		};
		for (const FVector& Point : Points)
		{
			bool bInScreen = false;
			if (Width > 0 && Height > 0)
			{
				FVector2D Screen;
				bInScreen = Player.ProjectWorldLocationToScreen(Point, Screen, false)
					&& Screen.X >= -16.0 && Screen.X <= Width + 16.0
					&& Screen.Y >= -16.0 && Screen.Y <= Height + 16.0;
			}
			else
			{
				const FVector Local = View.Rotation.UnrotateVector(Point - View.Location);
				const double Slope = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp<double>(View.FOV, 1.0, 170.0) * 0.5));
				bInScreen = Local.X > 0.0 && FMath::Abs(Local.Y) <= Local.X * Slope
					&& FMath::Abs(Local.Z) <= Local.X * Slope / FMath::Max(1.0, static_cast<double>(View.AspectRatio));
			}
			if (bInScreen && !World.LineTraceTestByChannel(View.Location, Point, ECC_Visibility, Trace))
			{
				return true;
			}
		}
		return false;
	}

	bool HasPath(UNavigationSystemV1& Navigation, const ANavigationData& Data, const APlayerController& Player,
		const FVector& From, const FVector& To)
	{
		FPathFindingQuery Query(&Player, Data, From, To);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = Navigation.FindPathSync(Query);
		return Result.IsSuccessful() && !Result.IsPartial();
	}

	bool HasLocalConnection(UNavigationSystemV1& Navigation, const ANavigationData& Data,
		const APlayerController& Player, const FVector& From, const FVector* NearbyPlayer)
	{
		if (NearbyPlayer)
		{
			return HasPath(Navigation, Data, Player, From, *NearbyPlayer);
		}
		// The activation radius can extend beyond the baked tiles. Require a complete route in
		// the local navmesh until the player's position can be projected onto it.
		constexpr double Step = 260.0;
		const FVector Offsets[] = {
			FVector(Step, 0.0, 0.0), FVector(-Step, 0.0, 0.0),
			FVector(0.0, Step, 0.0), FVector(0.0, -Step, 0.0)
		};
		for (const FVector& Offset : Offsets)
		{
			FNavLocation Endpoint;
			if (Navigation.ProjectPointToNavigation(From + Offset, Endpoint, FVector(48.0, 48.0, 70.0), &Data)
				&& FVector::DistSquared2D(From, Endpoint.Location) >= FMath::Square(160.0)
				&& HasPath(Navigation, Data, Player, From, Endpoint.Location))
			{
				return true;
			}
		}
		return false;
	}
}

void ZBZombieSpawnPlacement::CaptureProtection(UWorld& World, FProtectionCache& OutProtection)
{
	OutProtection.Starts.Reset();
	OutProtection.Exits.Reset();
	for (TActorIterator<AZBCityPlayerStart> It(&World); It; ++It)
	{
		OutProtection.Starts.Add(TWeakObjectPtr<APlayerStart>(*It));
	}
	for (TActorIterator<AZBCityExtractionZone> It(&World); It; ++It)
	{
		OutProtection.Exits.Add(TWeakObjectPtr<AZBCityExtractionZone>(*It));
	}
}

bool ZBZombieSpawnPlacement::FindSpawnTransform(const AZBZombieSpawnZone& Zone, const APlayerController& Player,
	const ACharacter& Prototype, const FProtectionCache& Protection, int32 AttemptIndex,
	FTransform& OutTransform, FString& OutReason)
{
	UWorld* World = Zone.GetWorld();
	const APawn* Pawn = Player.GetPawn();
	const APlayerCameraManager* Camera = Player.PlayerCameraManager;
	const UCapsuleComponent* Capsule = Prototype.GetCapsuleComponent();
	if (!World || !Zone.ZoneBox || !Pawn || !Camera || !Capsule)
	{
		OutReason = TEXT("玩家、镜头或范围尚未就绪");
		return false;
	}
	const FMinimalViewInfo& View = Camera->GetCameraCacheView();
	if (View.Location.ContainsNaN() || View.Rotation.ContainsNaN() || !FMath::IsFinite(View.FOV)
		|| View.FOV <= 0.0f)
	{
		OutReason = TEXT("镜头尚未就绪");
		return false;
	}
	UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(World);
	const ANavigationData* Data = Navigation
		? Navigation->GetNavDataForProps(Prototype.GetNavAgentPropertiesRef(), Zone.GetActorLocation()) : nullptr;
	if (!Data)
	{
		OutReason = TEXT("尚无匹配丧尸的导航数据");
		return false;
	}

	const FZoneBounds Bounds(*Zone.ZoneBox);
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector PlayerLocation = Pawn->GetActorLocation();
	FVector PlayerFeet = PlayerLocation;
	if (const ACharacter* PlayerCharacter = Cast<ACharacter>(Pawn))
	{
		PlayerFeet.Z -= PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(ZBZombieSpawnFloor), false, &Zone);
	FCollisionQueryParams VisibilityQuery(SCENE_QUERY_STAT(ZBZombieSpawnVisibility), false, Pawn);
	VisibilityQuery.AddIgnoredActor(&Zone);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	TOptional<FNavLocation> NearbyPlayer;
	bool bTriedPlayerProjection = false;
	int32 PathChecks = 0;
	int32 MissingFloor = 0;
	int32 Protected = 0;
	int32 OffNav = 0;
	int32 Occupied = 0;
	int32 Visible = 0;
	int32 Disconnected = 0;
	const uint32 SampleStart = static_cast<uint32>(AttemptIndex) * SamplesPerAttempt + Zone.ZoneId.A % 1021;
	for (int32 Index = 0; Index < SamplesPerAttempt && PathChecks < CandidatePathChecksPerAttempt; ++Index)
	{
		const uint32 Sample = (SampleStart + Index) % 4093 + 1;
		const FVector Local(
			(SampleFraction(Sample, 2) * 2.0 - 1.0) * Bounds.Extent.X * 0.96,
			(SampleFraction(Sample, 3) * 2.0 - 1.0) * Bounds.Extent.Y * 0.96, 0.0);
		const FVector XY = Bounds.Center + Bounds.Rotation.RotateVector(Local);
		if (FVector::DistSquared2D(XY, PlayerLocation) < FMath::Square(Zone.PlayerBufferMeters * 100.0))
		{
			++Protected;
			continue;
		}
		FVector Floor;
		if (!FindFloor(*World, Bounds, XY, FloorQuery, Floor))
		{
			++MissingFloor;
			continue;
		}
		FNavLocation Projected;
		if (!Navigation->ProjectPointToNavigation(Floor, Projected, FVector(30.0, 30.0, 55.0), Data)
			|| !FindFloor(*World, Bounds, Projected.Location, FloorQuery, Floor)
			|| FMath::Abs(Projected.Location.Z - Floor.Z) > 40.0)
		{
			++OffNav;
			continue;
		}
		const FVector Origin = Floor + FVector(0.0, 0.0, HalfHeight + 2.0);
		if (!Bounds.Contains(Origin) || IsProtected(Zone, *World, Origin, PlayerLocation, Protection))
		{
			++Protected;
			continue;
		}
		if (World->OverlapBlockingTestByChannel(Origin, FQuat::Identity, ECC_Pawn, Shape, FloorQuery)
			|| World->OverlapAnyTestByObjectType(Origin, FQuat::Identity,
				FCollisionObjectQueryParams(ECC_Pawn), Shape, FloorQuery))
		{
			++Occupied;
			continue;
		}
		if (IsVisible(*World, Player, View, Origin, Radius, HalfHeight, VisibilityQuery))
		{
			++Visible;
			continue;
		}
		if (!bTriedPlayerProjection)
		{
			bTriedPlayerProjection = true;
			FNavLocation ProjectedPlayer;
			if (Navigation->ProjectPointToNavigation(PlayerFeet, ProjectedPlayer, FVector(90.0, 90.0, 75.0), Data))
			{
				NearbyPlayer = ProjectedPlayer;
			}
		}
		++PathChecks;
		if (!HasLocalConnection(*Navigation, *Data, Player, Projected.Location,
			NearbyPlayer.IsSet() ? &NearbyPlayer.GetValue().Location : nullptr))
		{
			++Disconnected;
			continue;
		}
		const FRotator Rotation(0.0, (PlayerLocation - Origin).Rotation().Yaw, 0.0);
		OutTransform = FTransform(Rotation, Origin);
		OutReason.Reset();
		return true;
	}
	OutReason = FString::Printf(TEXT("无合法候选点，地面 %d，保护或边界 %d，导航未覆盖 %d，占用 %d，镜头可见 %d，路径不连通 %d"),
		MissingFloor, Protected, OffNav, Occupied, Visible, Disconnected);
	return false;
}
