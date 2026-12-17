#include "ZBCityPerspectiveInput.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"

namespace
{
constexpr int32 CityPerspectiveInputPriority = 1000;
}

FZBCityPerspectiveInput::~FZBCityPerspectiveInput()
{
    Reset();
}

bool FZBCityPerspectiveInput::Initialize(
    APlayerController* InController,
    TFunction<void(const FVector2D&)> OnLook,
    TFunction<void()> OnTogglePerspective,
    TFunction<void()> OnSwapShoulder,
    TFunction<void()> OnOpenSettings,
    FKey ShoulderKey)
{
    Reset();
    if (!IsValid(InController) || !InController->IsLocalController()
        || !OnLook || !OnTogglePerspective || !OnSwapShoulder || !OnOpenSettings
        || !ShoulderKey.IsValid() || ShoulderKey == EKeys::H || ShoulderKey == EKeys::Tilde)
    {
        return false;
    }

    ULocalPlayer* LocalPlayer = InController->GetLocalPlayer();
    UEnhancedInputLocalPlayerSubsystem* Subsystem =
        ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
    if (!Subsystem || !Subsystem->GetPlayerInput())
    {
        return false;
    }

    Controller = InController;
    InputSubsystem = Subsystem;
    MappingContext.Reset(NewObject<UInputMappingContext>(GetTransientPackage(), NAME_None, RF_Transient));

    const auto MapAction = [this](FKey Key, EInputActionValueType ValueType)
    {
        UInputAction* Action = NewObject<UInputAction>(MappingContext.Get(), NAME_None, RF_Transient);
        Action->ValueType = ValueType;
        Action->bConsumeInput = true;
        MappingContext->MapKey(Action, Key);
        return Action;
    };

    UInputAction* LookHorizontal = MapAction(EKeys::MouseX, EInputActionValueType::Axis1D);
    UInputAction* LookVertical = MapAction(EKeys::MouseY, EInputActionValueType::Axis1D);
    UInputAction* TogglePerspective = MapAction(EKeys::H, EInputActionValueType::Boolean);
    UInputAction* SwapShoulder = MapAction(ShoulderKey, EInputActionValueType::Boolean);
    UInputAction* OpenSettings = MapAction(EKeys::Tilde, EInputActionValueType::Boolean);

    UEnhancedInputComponent* Component = NewObject<UEnhancedInputComponent>(
        InController, NAME_None, RF_Transient);
    Component->Priority = CityPerspectiveInputPriority;
    Component->BindActionValueLambda(
        LookHorizontal, ETriggerEvent::Triggered, [Callback = OnLook](const FInputActionValue& Value)
        {
            Callback(FVector2D(Value.Get<float>(), 0.0));
        });
    Component->BindActionValueLambda(
        LookVertical, ETriggerEvent::Triggered, [Callback = MoveTemp(OnLook)](const FInputActionValue& Value)
        {
            Callback(FVector2D(0.0, Value.Get<float>()));
        });
    Component->BindActionValueLambda(
        TogglePerspective, ETriggerEvent::Started, [Callback = MoveTemp(OnTogglePerspective)](const FInputActionValue&)
        {
            Callback();
        });
    Component->BindActionValueLambda(
        SwapShoulder, ETriggerEvent::Started, [Callback = MoveTemp(OnSwapShoulder)](const FInputActionValue&)
        {
            Callback();
        });
    Component->BindActionValueLambda(
        OpenSettings, ETriggerEvent::Started, [Callback = MoveTemp(OnOpenSettings)](const FInputActionValue&)
        {
            Callback();
        });
    Component->RegisterComponent();
    InputComponent = Component;
    return true;
}

void FZBCityPerspectiveInput::SetActive(bool bActive)
{
    APlayerController* PlayerController = Controller.Get();
    UEnhancedInputComponent* Component = InputComponent.Get();
    UEnhancedInputLocalPlayerSubsystem* Subsystem = InputSubsystem.Get();

    if (!bActive || !PlayerController || !Component || !Subsystem || !MappingContext)
    {
        if (PlayerController && Component && bIsActive)
        {
            PlayerController->PopInputComponent(Component);
        }
        if (Subsystem && MappingContext && Subsystem->HasMappingContext(MappingContext.Get()))
        {
            Subsystem->RemoveMappingContext(MappingContext.Get());
        }
        bIsActive = false;
        return;
    }

    if (!bIsActive)
    {
        PlayerController->PushInputComponent(Component);
        bIsActive = true;
    }

    // Restore the perspective keys if the ET21 input manager rebuilt its contexts.
    if (!Subsystem->HasMappingContext(MappingContext.Get()))
    {
        Subsystem->AddMappingContext(MappingContext.Get(), CityPerspectiveInputPriority);
    }
}

void FZBCityPerspectiveInput::Reset()
{
    SetActive(false);
    if (UEnhancedInputComponent* Component = InputComponent.Get())
    {
        Component->DestroyComponent();
    }

    InputComponent.Reset();
    InputSubsystem.Reset();
    Controller.Reset();
    MappingContext.Reset();
}
