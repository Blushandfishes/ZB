#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPtr.h"
#include "ZBZombieSpawnPlacement.h"
#include "ZBZombieSpawnZone.generated.h"

class ACharacter;
class UActorComponent;
class UBoxComponent;
struct FStreamableHandle;

/** A hand-placed volume registered with the city's spawn subsystem. */
UCLASS(Blueprintable, meta=(DisplayName="ZB 丧尸生成范围"))
class ZB_API AZBZombieSpawnZone : public AActor
{
	GENERATED_BODY()

public:
	AZBZombieSpawnZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="范围", meta=(DisplayName="范围盒", ToolTip="选择 ZoneBox，编辑 Box Extent 半尺寸（厘米），或直接缩放范围。"))
	TObjectPtr<UBoxComponent> ZoneBox;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="范围", meta=(DisplayName="区域 ID", NoResetToDefault))
	FGuid ZoneId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="范围", meta=(DisplayName="区域名称", ToolTip="可自由改名。留空时检查结果使用大纲中的名称。"))
	FString ZoneName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="范围", meta=(DisplayName="启用范围"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="初始数量", ClampMin="0"))
	int32 InitialCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="区域存活上限", ClampMin="1"))
	int32 MaxAlive = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="Walker 权重", ClampMin="0"))
	int32 WalkerWeight = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="Runner 权重", ClampMin="0"))
	int32 RunnerWeight = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="生成类")
	TSoftClassPtr<ACharacter> WalkerClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="生成类")
	TSoftClassPtr<ACharacter> RunnerClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="生成尝试概率（%）", ClampMin="0", ClampMax="100"))
	float SpawnChancePercent = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="允许死亡后重生"))
	bool bAllowRespawn = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="生成设置", meta=(DisplayName="重生冷却（秒）", ClampMin="0", EditCondition="bAllowRespawn"))
	float RespawnCooldownSeconds = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="距离设置", meta=(DisplayName="激活距离（米）", ClampMin="0", ToolTip="从玩家到范围边界的最近距离，范围内视作零。"))
	float ActivationDistanceMeters = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="距离设置", meta=(DisplayName="休眠距离（米）", ClampMin="0", ToolTip="必须大于激活距离。"))
	float SleepDistanceMeters = 55.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="距离设置", meta=(DisplayName="玩家保护距离（米）", ClampMin="0"))
	float PlayerBufferMeters = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="距离设置", meta=(DisplayName="出生点保护距离（米）", ClampMin="0"))
	float PlayerStartBufferMeters = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="距离设置", meta=(DisplayName="撤离盒外缘保护距离（米）", ClampMin="0"))
	float ExtractionBufferMeters = 12.0f;

	UFUNCTION(CallInEditor, BlueprintCallable, Category="范围检查", meta=(DisplayName="检查范围", ToolTip="只在编辑器中检测地面、坡度、胶囊净空与导航投影。不会创建丧尸。"))
	void CheckZone();

	FString GetConfigurationError() const;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="完整尺寸（米）"))
	FVector FullSizeMeters = FVector::ZeroVector;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="上次检查", MultiLine="true"))
	FString PreviewSummary;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="上次候选位置（世界厘米）"))
	TArray<FVector> PreviewPoints;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="上次逐点结果"))
	TArray<FString> PreviewDiagnostics;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="绿色 · 静态通过"))
	int32 PreviewGreenCount = 0;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="黄色 · 待核验导航"))
	int32 PreviewYellowCount = 0;

	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="范围检查", meta=(DisplayName="红色 · 已排除"))
	int32 PreviewRedCount = 0;
#endif

#if WITH_EDITOR
	virtual void PostActorCreated() override;
	virtual void PostEditImport() override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	void AssignNewEditorId();
	void ResetPreview();
#endif
};

/** City-only snapshot of user placements. Includes valid disabled volumes for inspection. */
UCLASS()
class ZB_API UZBZombieSpawnSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintCallable, Category="Zombie Zones")
	void RefreshRegistry();

	UFUNCTION(BlueprintPure, Category="Zombie Zones")
	int32 GetAliveCountForZone(FGuid ZoneId) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 AliveCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 TotalSpawned = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	FGuid LastZoneId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	FString LastSpawnStatus;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	bool bRegistryEnabled = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 RegisteredCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 EnabledCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 DisabledCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	int32 InvalidCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	TMap<FGuid, TObjectPtr<AZBZombieSpawnZone>> RegisteredZones;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	TArray<FGuid> EnabledZoneIds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Zombie Zones")
	TArray<FString> InvalidZones;

private:
	struct FZoneRuntime
	{
		int32 InitialSpawned = 0;
		int32 PlacementAttempt = 0;
		bool bActive = false;
		TArray<double> RespawnTimes;
	};

	struct FTrackedZombie
	{
		TWeakObjectPtr<ACharacter> Character;
		TWeakObjectPtr<UActorComponent> CharacterManager;
		FGuid ZoneId;
	};

	void ResetRegistry();
	void UpdateScheduling();
	void TrySpawn();
	void RetireZombie(int32 Index, bool bDied);
	void SetStatus(const FGuid& ZoneId, const FString& Status);

	UFUNCTION()
	void OnZombieDestroyed(AActor* Actor);

	TMap<FGuid, FZoneRuntime> ZoneRuntime;
	TArray<FTrackedZombie> LiveZombies;
	TMap<FGuid, int32> AlivePerZone;
	ZBZombieSpawnPlacement::FProtectionCache ProtectionCache;
	TSharedPtr<FStreamableHandle> EnemyClassLoad;
	FTimerHandle SpawnTimer;
	int32 NextZoneIndex = 0;
	bool bRuntimeStarted = false;
};
