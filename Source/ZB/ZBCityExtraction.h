#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "ZBCityExtraction.generated.h"

class ACharacter;
class APlayerController;
class FReply;
class SWidget;
class UBoxComponent;
class UGameViewportClient;

UCLASS(Blueprintable)
class AZBCityExtractionZone : public AActor
{
	GENERATED_BODY()

public:
	AZBCityExtractionZone();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "City Extraction")
	FName ExtractionId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "City Extraction")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "City Extraction")
	bool bExtractionEnabled = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "City Extraction")
	TObjectPtr<UBoxComponent> ZoneBox;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleZoneEntry(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Sweep);
};

UCLASS()
class UZBCityExtractionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "City Extraction")
	bool IsExtractionComplete() const { return !CompletedZoneId.IsNone(); }

	UFUNCTION(BlueprintPure, Category = "City Extraction")
	FName GetCompletedZoneId() const { return CompletedZoneId; }

	UFUNCTION(BlueprintPure, Category = "City Extraction")
	FName GetRunSpawnId() const { return RunSpawnId; }

	UFUNCTION(BlueprintPure, Category = "City Extraction")
	bool IsExtractionZoneAllowed(FName ZoneId) const;

	void TryExtract(const AZBCityExtractionZone& Zone, ACharacter& Character);

private:
	void ResolveRunSpawn();
	void StopResolvingRunSpawn();
	void ShowResult(APlayerController& Controller, const FText& ZoneName);
	void RemoveResult();
	FReply ReturnToBunker();

	FName CompletedZoneId;
	FName RunSpawnId;
	FTimerHandle ResolveRunSpawnTimer;
	TSharedPtr<SWidget> ResultWidget;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	bool bRunSpawnResolved = false;
	bool bReturningToBunker = false;
};
