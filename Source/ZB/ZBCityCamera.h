#pragma once

#include "Camera/CameraModifier.h"
#include "Engine/GameViewportClient.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZBCityInteraction.h"
#include "ZBCityPerspectiveInput.h"
#include "ZBCityReticle.h"
#include "ZBCityViewModel.h"
#include "ZBCityCamera.generated.h"

class ACharacter;
class APlayerCameraManager;
class APlayerController;

UCLASS(Config = Game)
class UZBCityCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	UZBCityCameraModifier();

	void UpdatePlayer();
	void ReleasePlayer();
	bool IsGameplayInputActive() const { return bInputActive; }
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;

private:
	void SetCharacter(ACharacter* NewCharacter);
	void SetGameplayInput(bool bActive, APlayerController& Controller);
	void Look(const FVector2D& Value);
	void TogglePerspective();
	void SwapShoulder();
	void OpenSettings();
	FVector ResolveShoulderLocation(ACharacter& Pawn, const FVector& Eye, float DeltaTime);

	FZBCityPerspectiveInput Input;
	FZBCityReticle Reticle;
	FZBCityInteraction Interaction;
	FZBCityViewModel ViewModel;
	TWeakObjectPtr<ACharacter> Character;
	FRotator LookRotation = FRotator::ZeroRotator;
	FRotator PreviousControlRotation = FRotator::ZeroRotator;
	float ShoulderReach = 1.0f;
	float CurrentFOV = 88.0f;
	float EyeHeight = 0.0f;
	bool bInputReady = false;
	bool bInputActive = false;
	bool bSavedMouseCursor = true;
	bool bSavedUseControllerYaw = false;
	bool bSavedOrientToMovement = false;
	bool bSavedUseControllerDesiredRotation = false;

	UPROPERTY(VisibleAnywhere, Category = "City Camera")
	bool bFirstPerson = true;

	UPROPERTY(VisibleAnywhere, Category = "City Camera")
	bool bRightShoulder = true;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	FKey ShoulderSwapKey = EKeys::V;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera", meta = (ClampMin = "0.01"))
	float LookSensitivity = 0.9f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float FirstPersonFOV = 88.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ThirdPersonFOV = 82.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float FirstPersonAimFOV = 73.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ThirdPersonAimFOV = 75.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ShoulderDistance = 250.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ShoulderOffset = 48.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ShoulderHeight = 13.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float CameraProbeRadius = 14.0f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "City Camera")
	float ObstructionRecoverySpeed = 12.0f;
};

UCLASS()
class UZBCityPerspectiveSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	bool IsGameplayInputActive() const;

private:
	void RemoveSpawnHandler(UWorld& World);
	void RemoveModifier();

	UPROPERTY(Transient)
	TObjectPtr<UZBCityCameraModifier> Modifier;

	TWeakObjectPtr<APlayerCameraManager> CameraManager;
	FDelegateHandle SpawnHandler;
};

UCLASS()
class UZBGameViewportClient : public UGameViewportClient
{
	GENERATED_BODY()

public:
	virtual bool InputKey(const FInputKeyEventArgs& EventArgs) override;
	virtual bool GetMousePosition(FVector2D& MousePosition) const override;
};
