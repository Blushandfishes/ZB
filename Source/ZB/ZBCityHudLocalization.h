#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZBCityHudLocalization.generated.h"

class UFont;
class UEnhancedInputComponent;
class UInputAction;
class ULocalPlayer;
class UTexture2D;
class UUserWidget;
class UWidget;
class UZBCityMinimapWidget;
struct FInputActionValue;

UCLASS()
class UZBCityHudLocalization : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void TrackViewportWidget(UWidget* Widget, ULocalPlayer* Player);
	void RemoveViewportWidget(UWidget* Widget);
	void StopTracking();
	void InstallCityMaps(UUserWidget& Widget);
	void BindMapInput(UUserWidget& Widget);
	void UnbindMapInput();
	bool UpdateOverviewState();
	void PanMap(const FInputActionValue& Value);
	void ZoomMap(const FInputActionValue& Value);
	void LocalizeWidget(UUserWidget& Widget) const;

	TSet<TWeakObjectPtr<UUserWidget>> ViewportWidgets;
	FDelegateHandle WidgetAdded;
	FDelegateHandle WidgetRemoved;
	double NextRefresh = 0.0;
	TWeakObjectPtr<UZBCityMinimapWidget> OverviewWidget;
	TWeakObjectPtr<UObject> MapManager;
	TWeakObjectPtr<UEnhancedInputComponent> MapInput;
	TArray<uint32> MapInputHandles;
	bool bOverviewWasOpen = false;

	UPROPERTY(Transient)
	TObjectPtr<UFont> ChineseFont;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CityMapTexture;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MapNavigationAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MapZoomAction;
};
