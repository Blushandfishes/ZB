#pragma once

#include "Blueprint/UserWidget.h"
#include "ZBGraphicSettingsWidget.generated.h"

class USlider;
class UTextBlock;
class UZBCityEnvironmentLightingSubsystem;

UCLASS(Blueprintable)
class ZB_API UZBGraphicSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void SetVisibility(ESlateVisibility InVisibility) override;

	UFUNCTION(BlueprintCallable, Category = "ZB|Graphics")
	void SetEnvironmentBrightnessPercent(float Percent);

	UFUNCTION(BlueprintPure, Category = "ZB|Graphics")
	float GetEnvironmentBrightnessPercent() const;

	UFUNCTION(BlueprintCallable, Category = "ZB|Graphics")
	void ApplyEnvironmentBrightness();

	UFUNCTION(BlueprintCallable, Category = "ZB|Graphics")
	void CancelEnvironmentBrightness();

	UFUNCTION(BlueprintCallable, Category = "ZB|Graphics")
	void ResetEnvironmentBrightness();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildEnvironmentBrightnessRow();
	void BindSettingsAction(FName WidgetName, FName FunctionName);
	void UpdateEnvironmentBrightnessControl();
	UZBCityEnvironmentLightingSubsystem* GetEnvironmentLighting() const;

	UFUNCTION()
	void OnApplySettingsClicked(UUserWidget* ButtonWidget);

	UFUNCTION()
	void OnCancelSettingsClicked(UUserWidget* ButtonWidget);

	UPROPERTY(Transient)
	TObjectPtr<USlider> EnvironmentBrightnessSlider;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EnvironmentBrightnessValue;

	float PendingBrightnessPercent = 0.0f;
	bool bBrightnessPreviewPending = false;
	bool bUpdatingBrightnessControl = false;
};
