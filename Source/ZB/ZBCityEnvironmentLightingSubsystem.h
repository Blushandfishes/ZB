#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZBCityEnvironmentLightingSubsystem.generated.h"

class USkyLightComponent;
namespace Scalability { struct FQualityLevels; }

UCLASS(Config=Game, DefaultConfig)
class UZBCityEnvironmentLightingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category="Environment Lighting")
	static float GetSavedBrightnessPercent();

	UFUNCTION(BlueprintPure, Category="Environment Lighting")
	static float GetDefaultBrightnessPercent();

	UFUNCTION(BlueprintCallable, Category="Environment Lighting")
	static void SaveBrightnessPercent(float Percent);

	UFUNCTION(BlueprintCallable, Category="Environment Lighting")
	void PreviewBrightnessPercent(float Percent);

	UFUNCTION(BlueprintCallable, Category="Environment Lighting")
	void RestoreSavedBrightness();

	UFUNCTION(BlueprintPure, Category="Environment Lighting")
	float GetEffectiveSkyIntensity() const;

private:
	void ApplyBrightness() const;
	void HandleScalabilityChanged(const Scalability::FQualityLevels&);

	UPROPERTY(Config)
	float MinimumSkyIntensity = 0.35f;

	UPROPERTY(Config)
	float MaximumSkyIntensity = 0.80f;

	UPROPERTY(Config)
	float DefaultBrightnessPercent = 66.666667f;

	TWeakObjectPtr<USkyLightComponent> Sky;
	FDelegateHandle ScalabilityChanged;
	float CurrentPercent = 0.0f;
};
