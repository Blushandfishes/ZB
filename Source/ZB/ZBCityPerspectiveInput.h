#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "UObject/StrongObjectPtr.h"

class APlayerController;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;

class FZBCityPerspectiveInput
{
public:
    FZBCityPerspectiveInput() = default;
    ~FZBCityPerspectiveInput();

    FZBCityPerspectiveInput(const FZBCityPerspectiveInput&) = delete;
    FZBCityPerspectiveInput& operator=(const FZBCityPerspectiveInput&) = delete;

    bool Initialize(
        APlayerController* InController,
        TFunction<void(const FVector2D&)> OnLook,
        TFunction<void()> OnTogglePerspective,
        TFunction<void()> OnSwapShoulder,
        TFunction<void()> OnOpenSettings,
        FKey ShoulderKey = EKeys::V);

    void SetActive(bool bActive);
    void Reset();
    bool IsActive() const { return bIsActive; }

private:
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UEnhancedInputComponent> InputComponent;
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;
    TStrongObjectPtr<UInputMappingContext> MappingContext;
    bool bIsActive = false;
};
