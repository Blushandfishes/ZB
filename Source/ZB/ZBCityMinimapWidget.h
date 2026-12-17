#pragma once

#include "Components/Widget.h"
#include "ZBCityMinimapWidget.generated.h"

class APlayerController;
class SZBCityMinimap;
class UTexture2D;

UCLASS(meta = (DisplayName = "ZB City Minimap"))
class UZBCityMinimapWidget : public UWidget
{
	GENERATED_BODY()

public:
	UZBCityMinimapWidget();

	UFUNCTION(BlueprintCallable, Category = "City Minimap")
	void Configure(APlayerController* Controller, UTexture2D* Texture);

	UFUNCTION(BlueprintCallable, Category = "City Map")
	void ConfigureOverview(APlayerController* Controller, UTexture2D* Texture);

	UFUNCTION(BlueprintCallable, Category = "City Map")
	void ResetOverview();

	// Positive X/Y shifts the viewport right/down. A unit step moves 12% of the current view.
	UFUNCTION(BlueprintCallable, Category = "City Map")
	void PanOverview(FVector2D ScreenDirection);

	// Positive steps zoom in.
	UFUNCTION(BlueprintCallable, Category = "City Map")
	void ZoomOverview(double Steps);

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "City Minimap")
	TObjectPtr<UTexture2D> MapTexture;

private:
	TWeakObjectPtr<APlayerController> PlayerController;
	TSharedPtr<SZBCityMinimap> SlateMinimap;
	bool bOverview = false;
};
