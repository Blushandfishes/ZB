#include "ZBZombieSpawnZone.h"

#include "Components/BoxComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

#if WITH_EDITORONLY_DATA
#include "Components/ArrowComponent.h"
#endif

#if WITH_EDITOR
#include "DrawDebugHelpers.h"
#include "NavigationSystem.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogZBZombieZones, Log, All);

static TAutoConsoleVariable<int32> CVarZBZombieZonesEnabled(
	TEXT("zb.ZombieZones.Enabled"), 1,
	TEXT("Register hand-placed city zombie zones at world start or RefreshRegistry. 0 also stops new spawns."));

static TAutoConsoleVariable<int32> CVarZBZombieMaxAlive(
	TEXT("zb.ZombieZones.MaxAlive"), 24,
	TEXT("World-wide cap for living city zombies. Decreasing it does not remove existing zombies."));

namespace
{
	constexpr float SpawnIntervalSeconds = 0.5f;

	double DistanceToZoneSquared(const UBoxComponent& Box, const FVector& Location)
	{
		const FVector Local = Box.GetComponentQuat().UnrotateVector(Location - Box.GetComponentLocation());
		const FVector Extent = Box.GetScaledBoxExtent().GetAbs();
		const FVector Outside = (Local.GetAbs() - Extent).ComponentMax(FVector::ZeroVector);
		return Outside.SizeSquared();
	}

	const TSoftClassPtr<ACharacter>& GetEnemyClass(const AZBZombieSpawnZone& Zone, bool bWalker)
	{
		// Enemy classes are class defaults. Older level instances can have an empty serialized value.
		const AZBZombieSpawnZone* Defaults = Zone.GetClass()->GetDefaultObject<AZBZombieSpawnZone>();
		return bWalker ? Defaults->WalkerClass : Defaults->RunnerClass;
	}

	UActorComponent* FindCharacterManager(ACharacter& Character)
	{
		static const FName ManagerName(TEXT("BP_AC_CharacterManager_C"));
		for (UActorComponent* Component : TInlineComponentArray<UActorComponent*>(&Character))
		{
			for (UClass* Class = Component->GetClass(); Class; Class = Class->GetSuperClass())
			{
				if (Class->GetFName() == ManagerName)
				{
					return Component;
				}
			}
		}
		return nullptr;
	}

	bool IsConfirmedDead(const UActorComponent* CharacterManager)
	{
		static const FName AliveName(TEXT("IsAlive"));
		const FBoolProperty* Alive = CharacterManager
			? FindFProperty<FBoolProperty>(CharacterManager->GetClass(), AliveName) : nullptr;
		return Alive && !Alive->GetPropertyValue_InContainer(CharacterManager);
	}
}

AZBZombieSpawnZone::AZBZombieSpawnZone()
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	ZoneBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBox"));
	SetRootComponent(ZoneBox);
	ZoneBox->InitBoxExtent(FVector(500.0, 500.0, 150.0));
	ZoneBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ZoneBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ZoneBox->SetGenerateOverlapEvents(false);
	ZoneBox->SetCanEverAffectNavigation(false);
	ZoneBox->SetHiddenInGame(true);
	ZoneBox->ShapeColor = FColor(255, 107, 42);
	ZoneBox->bDrawOnlyIfSelected = false;
	ZoneBox->bShouldCollideWhenPlacing = false;
#if WITH_EDITORONLY_DATA
	if (UArrowComponent* Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("ZoneDirection")))
	{
		Arrow->SetupAttachment(ZoneBox);
		Arrow->SetIsVisualizationComponent(true);
		Arrow->SetArrowFColor(ZoneBox->ShapeColor);
		Arrow->SetCanEverAffectNavigation(false);
		Arrow->SetHiddenInGame(true);
	}
#endif
}

FString AZBZombieSpawnZone::GetConfigurationError() const
{
	if (!ZoneId.IsValid())
	{
		return TEXT("缺少区域 ID");
	}
	if (!ZoneBox || ZoneBox->GetUnscaledBoxExtent().GetMin() <= 0.0 ||
		ZoneBox->GetScaledBoxExtent().ContainsNaN() || ZoneBox->GetScaledBoxExtent().GetAbsMin() < 0.01)
	{
		return TEXT("范围尺寸无效");
	}
	if (InitialCount < 0 || MaxAlive < 1 || InitialCount > MaxAlive)
	{
		return TEXT("初始数量须在零与存活上限之间，上限须为正数");
	}
	if (WalkerWeight < 0 || RunnerWeight < 0 || (WalkerWeight == 0 && RunnerWeight == 0))
	{
		return TEXT("权重不能为负，至少一种权重须为正数");
	}
	if (!(SpawnChancePercent >= 0.0f && SpawnChancePercent <= 100.0f))
	{
		return TEXT("生成概率须在 0 至 100 之间");
	}
	for (const float Value : {ActivationDistanceMeters, SleepDistanceMeters, PlayerBufferMeters,
		PlayerStartBufferMeters, ExtractionBufferMeters, RespawnCooldownSeconds})
	{
		if (!FMath::IsFinite(Value) || Value < 0.0f)
		{
			return TEXT("距离和冷却时间须为非负有限值");
		}
	}
	if (SleepDistanceMeters <= ActivationDistanceMeters)
	{
		return TEXT("休眠距离须大于激活距离");
	}
	return {};
}

#if WITH_EDITOR
void AZBZombieSpawnZone::AssignNewEditorId()
{
	if (!IsTemplate() && GetWorld() && GetWorld()->WorldType == EWorldType::Editor)
	{
		ZoneId = FGuid::NewGuid();
	}
}

void AZBZombieSpawnZone::PostActorCreated()
{
	Super::PostActorCreated();
	if (!ZoneId.IsValid())
	{
		AssignNewEditorId();
	}
}

void AZBZombieSpawnZone::PostEditImport()
{
	Super::PostEditImport();
	AssignNewEditorId();
}

void AZBZombieSpawnZone::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	if (DuplicateMode == EDuplicateMode::Normal)
	{
		AssignNewEditorId();
	}
}

void AZBZombieSpawnZone::ResetPreview()
{
	PreviewGreenCount = PreviewYellowCount = PreviewRedCount = 0;
	PreviewPoints.Reset();
	PreviewDiagnostics.Reset();
	PreviewSummary.Reset();
	FullSizeMeters = ZoneBox->GetScaledBoxExtent().GetAbs() * 0.02;
}

void AZBZombieSpawnZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (ZoneBox && GetWorld() && GetWorld()->WorldType == EWorldType::Editor)
	{
		ResetPreview();
	}
}
#endif

void AZBZombieSpawnZone::CheckZone()
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor || IsTemplate() || !ZoneBox)
	{
		return;
	}
	ResetPreview();
	FString Error = GetConfigurationError();
	for (TActorIterator<AZBZombieSpawnZone> It(World); Error.IsEmpty() && It; ++It)
	{
		if (*It != this && It->ZoneId == ZoneId)
		{
			Error = FString::Printf(TEXT("区域 ID 与 %s 重复"), *It->GetActorNameOrLabel());
		}
	}
	const FString Label = ZoneName.IsEmpty() ? GetActorNameOrLabel() : ZoneName;
	const FTransform Box = ZoneBox->GetComponentTransform();
	const FVector Extent = ZoneBox->GetUnscaledBoxExtent();
	constexpr float Duration = 12.0f;
	DrawDebugBox(World, Box.GetLocation(), ZoneBox->GetScaledBoxExtent().GetAbs(), Box.GetRotation(),
		Error.IsEmpty() ? ZoneBox->ShapeColor : FColor::Red, false, Duration, 0, 3.0f);
	if (!Error.IsEmpty())
	{
		PreviewSummary = Label + TEXT(" · ") + Error;
		UE_LOG(LogZBZombieZones, Warning, TEXT("%s (%s)"), *PreviewSummary, *GetPathName());
		return;
	}

	// Sample nine spread-out columns in stable order. This editor check never creates nav data.
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World);
	const ANavigationData* Data = Nav ? Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(ZBZonePreview), false, this);
	constexpr double Radius = 42.0;
	constexpr double HalfHeight = 96.0;
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	const int32 Offset = ZoneId.A % 9;
	for (int32 Index = 0; Index < 9 && PreviewPoints.Num() < 3; ++Index)
	{
		const int32 Cell = (Offset + Index * 5) % 9;
		const FVector Local((Cell % 3 - 1) * Extent.X * 0.66, (Cell / 3 - 1) * Extent.Y * 0.66, 0.0);
		const FVector Up(0.0, 0.0, Extent.Z);
		const FVector Start = Box.TransformPosition(Local + Up);
		const FVector End = Box.TransformPosition(Local - Up);
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Query);
		FVector Point = bHit ? Hit.ImpactPoint : Box.TransformPosition(Local);
		FColor Color = FColor::Red;
		FString Reason;
		if (!bHit || Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.71)
		{
			Reason = !bHit ? TEXT("无地面") : (Hit.bStartPenetrating ? TEXT("起点受阻") : TEXT("坡度过大"));
		}
		else if (World->OverlapBlockingTestByChannel(Point + FVector(0, 0, HalfHeight + 3.0),
			FQuat::Identity, ECC_Pawn, Capsule, Query))
		{
			Reason = TEXT("胶囊净空不足");
		}
		else if (PreviewPoints.ContainsByPredicate([&Point](const FVector& Other)
			{ return FVector::DistSquared2D(Other, Point) < FMath::Square(2.0 * Radius); }))
		{
			Reason = TEXT("候选间距不足");
		}
		else
		{
			FNavLocation Projected;
			if (!Data || !Nav->ProjectPointToNavigation(Point, Projected, FVector(25, 25, 35), Data))
			{
				Color = FColor::Yellow;
				Reason = Data ? TEXT("待验证导航覆盖") : TEXT("导航未就绪");
			}
			else if (!FBox(-Extent, Extent).IsInsideOrOn(Box.InverseTransformPosition(Projected.Location)))
			{
				Reason = TEXT("导航投影超出范围");
			}
			else
			{
				Color = FColor::Green;
				Reason = TEXT("地面和导航投影通过");
			}
		}

		if (Color == FColor::Red)
		{
			++PreviewRedCount;
		}
		else
		{
			PreviewPoints.Add(Point);
			if (Color == FColor::Green) { ++PreviewGreenCount; }
			else { ++PreviewYellowCount; }
		}
		PreviewDiagnostics.Add(FString::Printf(TEXT("%d · %s · %s"), Cell + 1, *Reason, *Point.ToCompactString()));
		DrawDebugSphere(World, Point + FVector(0, 0, 16), 16, 10, Color, false, Duration, 0, 2.0f);
	}
	PreviewSummary = FString::Printf(TEXT("%s · %s · 静态通过 %d，待验导航 %d，排除 %d。路径与动态条件需运行验证。"),
		*Label, bEnabled ? TEXT("启用") : TEXT("禁用"), PreviewGreenCount, PreviewYellowCount, PreviewRedCount);
	UE_LOG(LogZBZombieZones, Display, TEXT("%s (%s)"), *PreviewSummary, *ZoneId.ToString());
#endif
}

bool UZBZombieSpawnSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	if (!Super::ShouldCreateSubsystem(Outer) || !World || !World->IsGameWorld())
	{
		return false;
	}
	const FString Package = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
#if !UE_BUILD_SHIPPING
	if (Package == TEXT("/Game/ZB/Tests/Maps/Compatibility/ZombieStage01/L_ZB_City"))
	{
		return true;
	}
#endif
	return Package == TEXT("/Game/ZB/Maps/Raids/City/L_ZB_City");
}

void UZBZombieSpawnSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bRuntimeStarted = true;
	RefreshRegistry();
}

void UZBZombieSpawnSubsystem::ResetRegistry()
{
	bRegistryEnabled = false;
	RegisteredCount = EnabledCount = DisabledCount = InvalidCount = 0;
	RegisteredZones.Reset();
	EnabledZoneIds.Reset();
	InvalidZones.Reset();
}

void UZBZombieSpawnSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	bRuntimeStarted = false;
	InWorld.GetTimerManager().ClearTimer(SpawnTimer);
	for (const FTrackedZombie& Zombie : LiveZombies)
	{
		if (ACharacter* Character = Zombie.Character.Get())
		{
			Character->OnDestroyed.RemoveDynamic(this, &ThisClass::OnZombieDestroyed);
		}
	}
	LiveZombies.Reset();
	ZoneRuntime.Reset();
	AlivePerZone.Reset();
	EnemyClassLoad.Reset();
	AliveCount = TotalSpawned = NextZoneIndex = 0;
	LastZoneId.Invalidate();
	LastSpawnStatus.Reset();
	ResetRegistry();
	Super::OnWorldEndPlay(InWorld);
}

void UZBZombieSpawnSubsystem::RefreshRegistry()
{
	ResetRegistry();
	bRegistryEnabled = CVarZBZombieZonesEnabled.GetValueOnGameThread() != 0;
	if (!bRegistryEnabled)
	{
		UE_LOG(LogZBZombieZones, Display, TEXT("Registry disabled"));
		UpdateScheduling();
		return;
	}

	// Validate the complete snapshot before admitting any ID, including disabled copies.
	TArray<AZBZombieSpawnZone*> Zones;
	TMap<FGuid, int32> Frequencies;
	for (TActorIterator<AZBZombieSpawnZone> It(GetWorld()); It; ++It)
	{
		Zones.Add(*It);
		++Frequencies.FindOrAdd(It->ZoneId);
	}
	for (AZBZombieSpawnZone* Zone : Zones)
	{
		const FGuid Id = Zone->ZoneId;
		FString Error = Zone->GetConfigurationError();
		if (Id.IsValid() && Frequencies.FindChecked(Id) > 1)
		{
			Error = TEXT("区域 ID 重复");
		}
		if (!Error.IsEmpty())
		{
			const FString Entry = FString::Printf(TEXT("%s [%s] %s"), *Zone->GetPathName(), *Id.ToString(), *Error);
			InvalidZones.Add(Entry);
			UE_LOG(LogZBZombieZones, Warning, TEXT("%s"), *Entry);
			continue;
		}
		RegisteredZones.Add(Id, Zone);
		if (Zone->bEnabled)
		{
			EnabledZoneIds.Add(Id);
		}
	}
	RegisteredCount = RegisteredZones.Num();
	EnabledCount = EnabledZoneIds.Num();
	DisabledCount = RegisteredCount - EnabledCount;
	InvalidCount = InvalidZones.Num();
	UE_LOG(LogZBZombieZones, Display, TEXT("Registered=%d Enabled=%d Disabled=%d Invalid=%d"),
		RegisteredCount, EnabledCount, DisabledCount, InvalidCount);
	UpdateScheduling();
}

void UZBZombieSpawnSubsystem::UpdateScheduling()
{
	UWorld* World = GetWorld();
	if (!World || !bRuntimeStarted)
	{
		return;
	}

	TArray<FSoftObjectPath> ClassesToLoad;
	for (const FGuid& Id : EnabledZoneIds)
	{
		const AZBZombieSpawnZone& Zone = *RegisteredZones.FindChecked(Id);
		if (Zone.InitialCount > 0)
		{
			ZoneRuntime.FindOrAdd(Id);
			const TSoftClassPtr<ACharacter>& WalkerClass = GetEnemyClass(Zone, true);
			const TSoftClassPtr<ACharacter>& RunnerClass = GetEnemyClass(Zone, false);
			if (Zone.WalkerWeight > 0 && !WalkerClass.IsNull())
			{
				ClassesToLoad.AddUnique(WalkerClass.ToSoftObjectPath());
			}
			if (Zone.RunnerWeight > 0 && !RunnerClass.IsNull())
			{
				ClassesToLoad.AddUnique(RunnerClass.ToSoftObjectPath());
			}
		}
	}

	if (ClassesToLoad.IsEmpty())
	{
		World->GetTimerManager().ClearTimer(SpawnTimer);
		EnemyClassLoad.Reset();
		SetStatus(FGuid(), EnabledZoneIds.IsEmpty() ? TEXT("没有已启用的范围") : TEXT("初始数量为 0 或出生类别未设置"));
		return;
	}

	ZBZombieSpawnPlacement::CaptureProtection(*World, ProtectionCache);
	EnemyClassLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(ClassesToLoad));
	if (!World->GetTimerManager().IsTimerActive(SpawnTimer))
	{
		World->GetTimerManager().SetTimer(SpawnTimer, this, &ThisClass::TrySpawn, SpawnIntervalSeconds, true);
	}
}

int32 UZBZombieSpawnSubsystem::GetAliveCountForZone(FGuid ZoneId) const
{
	return AlivePerZone.FindRef(ZoneId);
}

void UZBZombieSpawnSubsystem::SetStatus(const FGuid& ZoneId, const FString& Status)
{
	if (LastZoneId != ZoneId || LastSpawnStatus != Status)
	{
		LastZoneId = ZoneId;
		LastSpawnStatus = Status;
		UE_LOG(LogZBZombieZones, Verbose, TEXT("%s: %s"), *ZoneId.ToString(), *Status);
	}
}

void UZBZombieSpawnSubsystem::RetireZombie(int32 Index, bool bDied)
{
	const FTrackedZombie& Zombie = LiveZombies[Index];
	if (ACharacter* Character = Zombie.Character.Get())
	{
		Character->OnDestroyed.RemoveDynamic(this, &ThisClass::OnZombieDestroyed);
	}

	const FGuid Id = Zombie.ZoneId;
	if (int32* Count = AlivePerZone.Find(Id); Count && --*Count <= 0)
	{
		AlivePerZone.Remove(Id);
	}
	--AliveCount;
	LiveZombies.RemoveAtSwap(Index, 1, EAllowShrinking::No);

	const AZBZombieSpawnZone* Zone = RegisteredZones.FindRef(Id);
	if (bRuntimeStarted && bDied && IsValid(Zone) && Zone->bAllowRespawn)
	{
		ZoneRuntime.FindOrAdd(Id).RespawnTimes.Add(GetWorld()->GetTimeSeconds() + Zone->RespawnCooldownSeconds);
		UE_LOG(LogZBZombieZones, Display, TEXT("Zone %s confirmed a death. Replacement cooldown: %.1f s"),
			*Id.ToString(), Zone->RespawnCooldownSeconds);
	}
}

void UZBZombieSpawnSubsystem::OnZombieDestroyed(AActor* Actor)
{
	const int32 Index = LiveZombies.IndexOfByPredicate([Actor](const FTrackedZombie& Zombie)
	{
		return Zombie.Character.Get(true) == Actor;
	});
	if (Index != INDEX_NONE)
	{
		RetireZombie(Index, IsConfirmedDead(LiveZombies[Index].CharacterManager.Get(true)));
	}
}

void UZBZombieSpawnSubsystem::TrySpawn()
{
	UWorld* World = GetWorld();
	if (!bRuntimeStarted || !World || EnabledZoneIds.IsEmpty())
	{
		return;
	}
	if (CVarZBZombieZonesEnabled.GetValueOnGameThread() == 0)
	{
		World->GetTimerManager().ClearTimer(SpawnTimer);
		SetStatus(FGuid(), TEXT("区域调度已关闭"));
		return;
	}

	for (int32 Index = LiveZombies.Num() - 1; Index >= 0; --Index)
	{
		const FTrackedZombie& Zombie = LiveZombies[Index];
		const bool bDied = IsConfirmedDead(Zombie.CharacterManager.Get());
		if (!Zombie.Character.IsValid() || bDied)
		{
			RetireZombie(Index, bDied);
		}
	}

	APlayerController* Player = World->GetFirstPlayerController();
	if (!IsValid(Player) || !IsValid(Player->GetPawn()))
	{
		SetStatus(FGuid(), TEXT("等待玩家进入城市"));
		return;
	}
	if (AliveCount >= FMath::Max(0, CVarZBZombieMaxAlive.GetValueOnGameThread()))
	{
		SetStatus(FGuid(), TEXT("已达到全局丧尸存活上限"));
		return;
	}

	const double Now = World->GetTimeSeconds();
	const FVector PlayerLocation = Player->GetPawn()->GetActorLocation();
	NextZoneIndex %= EnabledZoneIds.Num();
	for (int32 Scanned = 0; Scanned < EnabledZoneIds.Num(); ++Scanned)
	{
		const FGuid Id = EnabledZoneIds[NextZoneIndex];
		NextZoneIndex = (NextZoneIndex + 1) % EnabledZoneIds.Num();
		const AZBZombieSpawnZone* Zone = RegisteredZones.FindRef(Id);
		if (!IsValid(Zone) || !Zone->bEnabled || !Zone->ZoneBox || Zone->InitialCount == 0)
		{
			continue;
		}
		FZoneRuntime& Runtime = ZoneRuntime.FindChecked(Id);
		const double Limit = (Runtime.bActive ? Zone->SleepDistanceMeters : Zone->ActivationDistanceMeters) * 100.0;
		Runtime.bActive = DistanceToZoneSquared(*Zone->ZoneBox, PlayerLocation) <= FMath::Square(Limit);
		if (!Runtime.bActive)
		{
			SetStatus(Id, TEXT("玩家在激活距离外"));
			continue;
		}
		if (GetAliveCountForZone(Id) >= Zone->MaxAlive)
		{
			SetStatus(Id, TEXT("已达到区域存活上限"));
			continue;
		}

		const bool bInitial = Runtime.InitialSpawned < Zone->InitialCount;
		const int32 Ready = Zone->bAllowRespawn
			? Runtime.RespawnTimes.IndexOfByPredicate([Now](double Time) { return Time <= Now; })
			: INDEX_NONE;
		if (!bInitial && Ready == INDEX_NONE)
		{
			SetStatus(Id, Runtime.RespawnTimes.IsEmpty() ? TEXT("初始生成完成") : TEXT("等待重生冷却"));
			continue;
		}
		if (FMath::FRand() * 100.0f >= Zone->SpawnChancePercent)
		{
			SetStatus(Id, TEXT("本次生成未通过概率检查"));
			return;
		}

		const double TotalWeight = static_cast<double>(Zone->WalkerWeight) + Zone->RunnerWeight;
		const bool bWalker = FMath::FRand() * TotalWeight < Zone->WalkerWeight;
		UClass* EnemyClass = GetEnemyClass(*Zone, bWalker).Get();
		const ACharacter* Prototype = EnemyClass ? EnemyClass->GetDefaultObject<ACharacter>() : nullptr;
		if (!Prototype)
		{
			SetStatus(Id, TEXT("等待出生类别加载或设置"));
			return;
		}

		FString Reason;
		FTransform Transform;
		if (!ZBZombieSpawnPlacement::FindSpawnTransform(*Zone, *Player, *Prototype, ProtectionCache,
			Runtime.PlacementAttempt++, Transform, Reason))
		{
			SetStatus(Id, Reason);
			return;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		ACharacter* Enemy = World->SpawnActor<ACharacter>(EnemyClass, Transform, Params);
		if (!IsValid(Enemy))
		{
			SetStatus(Id, TEXT("生成时发生碰撞或角色创建失败"));
			return;
		}

		UActorComponent* Manager = FindCharacterManager(*Enemy);
		if (!Manager)
		{
			UE_LOG(LogZBZombieZones, Warning, TEXT("Spawned zombie %s has no ET21 character manager"), *Enemy->GetName());
		}
		LiveZombies.Add({Enemy, Manager, Id});
		Enemy->OnDestroyed.AddDynamic(this, &ThisClass::OnZombieDestroyed);
		++AlivePerZone.FindOrAdd(Id);
		++AliveCount;
		++TotalSpawned;
		if (bInitial)
		{
			++Runtime.InitialSpawned;
		}
		else
		{
			Runtime.RespawnTimes.RemoveAtSwap(Ready, 1, EAllowShrinking::No);
		}
		SetStatus(Id, FString::Printf(TEXT("已生成 %s，区域存活 %d/%d"), bWalker ? TEXT("Walker") : TEXT("Runner"),
			GetAliveCountForZone(Id), Zone->MaxAlive));
		UE_LOG(LogZBZombieZones, Display, TEXT("Zone %s spawned %s at %s (zone alive %d/%d, city alive %d)"),
			*Id.ToString(), *Enemy->GetName(), *Enemy->GetActorLocation().ToCompactString(),
			GetAliveCountForZone(Id), Zone->MaxAlive, AliveCount);
		return;
	}
}
