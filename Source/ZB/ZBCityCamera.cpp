#include "ZBCityCamera.h"

#include "Blueprint/UserWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Button.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* CityPackage = TEXT("/Game/ZB/Maps/Raids/City/L_ZB_City");

	UObject* ReadObject(const UObject* Object, FName Name)
	{
		const FObjectPropertyBase* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
		return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
	}

	bool ReadBool(const UObject* Object, FName Name)
	{
		const FBoolProperty* Property = Object ? FindFProperty<FBoolProperty>(Object->GetClass(), Name) : nullptr;
		return Property && Property->GetPropertyValue_InContainer(Object);
	}

	bool IsCharacterInput(const APlayerController& Controller)
	{
		const UObject* Manager = ReadObject(&Controller, TEXT("InputsManager"));
		const UObject* Mapping = ReadObject(Manager, TEXT("CurrentInputMapping"));
		const UObject* HUD = ReadObject(&Controller, TEXT("HUDManager"));
		const auto IsOpen = [HUD](FName Name)
		{
			const UUserWidget* Widget = Cast<UUserWidget>(ReadObject(HUD, Name));
			return IsValid(Widget) && Widget->IsInViewport() && Widget->IsVisible();
		};
		return Mapping && Mapping == ReadObject(Manager, TEXT("DefaultInputMapping"))
			&& !IsOpen(TEXT("LoadingScreenWidget")) && !IsOpen(TEXT("MessageBoxWidget"));
	}

	void EnableZombieHitCollision(AActor* Actor)
	{
		static const TSoftClassPtr<ACharacter> ZombieClass(FSoftObjectPath(
			TEXT("/Game/EasyTopDown/Blueprints/Game/Characters/Zombie/BP_Character_Zombie_Base.BP_Character_Zombie_Base_C")));
		ACharacter* Zombie = Cast<ACharacter>(Actor);
		const UClass* Base = Zombie ? ZombieClass.Get() : nullptr;
		if (Base && Zombie->IsA(Base) && Zombie->GetMesh())
		{
			// ET21's instant-hit abilities use Visibility against the skeletal hit bodies.
			Zombie->GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
	}
}

UZBCityCameraModifier::UZBCityCameraModifier()
{
	Priority = 0;
}

void UZBCityCameraModifier::SetCharacter(ACharacter* NewCharacter)
{
	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	if (ACharacter* OldCharacter = Character.Get())
	{
		OldCharacter->bUseControllerRotationYaw = bSavedUseControllerYaw;
		if (UCharacterMovementComponent* Movement = OldCharacter->GetCharacterMovement())
		{
			Movement->bOrientRotationToMovement = bSavedOrientToMovement;
			Movement->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
		}
		if (Controller && Controller->GetPawn() == OldCharacter)
		{
			Controller->SetControlRotation(PreviousControlRotation);
		}
	}

	Interaction.Reset();
	ViewModel.Reset();
	Character = NewCharacter;
	if (!NewCharacter || !Controller)
	{
		return;
	}

	PreviousControlRotation = Controller->GetControlRotation();
	LookRotation = FRotator(0.0, NewCharacter->GetActorRotation().Yaw, 0.0);
	EyeHeight = NewCharacter->GetPawnViewLocation().Z - NewCharacter->GetActorLocation().Z;
	ShoulderReach = 1.0f;
	CurrentFOV = bFirstPerson ? FirstPersonFOV : ThirdPersonFOV;
	bSavedUseControllerYaw = NewCharacter->bUseControllerRotationYaw;
	NewCharacter->bUseControllerRotationYaw = true;
	if (UCharacterMovementComponent* Movement = NewCharacter->GetCharacterMovement())
	{
		bSavedOrientToMovement = Movement->bOrientRotationToMovement;
		bSavedUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
	}
	Controller->SetControlRotation(LookRotation);
}

void UZBCityCameraModifier::SetGameplayInput(bool bActive, APlayerController& Controller)
{
	Input.SetActive(bActive);
	bActive = bActive && Input.IsActive();
	if (bActive)
	{
		if (!bInputActive)
		{
			bSavedMouseCursor = Controller.bShowMouseCursor;
		}
		if (!bInputActive || Controller.bShowMouseCursor)
		{
			Controller.bShowMouseCursor = false;
			FInputModeGameOnly GameInputMode;
			GameInputMode.SetConsumeCaptureMouseDown(false);
			Controller.SetInputMode(GameInputMode);
		}
	}
	else if (!bActive && bInputActive && !Controller.bShowMouseCursor)
	{
		Controller.bShowMouseCursor = bSavedMouseCursor;
		Controller.SetInputMode(FInputModeGameAndUI());
	}

	bInputActive = bActive;
	Reticle.SetVisible(Controller, bActive);
	if (!bActive)
	{
		Interaction.Reset();
	}
}

void UZBCityCameraModifier::UpdatePlayer()
{
	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	ACharacter* NewCharacter = Controller && Controller->IsLocalController()
		? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (!NewCharacter || Controller->GetViewTarget() != NewCharacter || ReadBool(NewCharacter, TEXT("CharacterIsDead")))
	{
		ReleasePlayer();
		return;
	}

	if (Character.Get() != NewCharacter)
	{
		SetCharacter(NewCharacter);
	}

	if (!bInputReady)
	{
		const TWeakObjectPtr<UZBCityCameraModifier> WeakThis(this);
		bInputReady = Input.Initialize(
			Controller,
			[WeakThis](const FVector2D& Value) { if (auto* Self = WeakThis.Get()) { Self->Look(Value); } },
			[WeakThis]() { if (auto* Self = WeakThis.Get()) { Self->TogglePerspective(); } },
			[WeakThis]() { if (auto* Self = WeakThis.Get()) { Self->SwapShoulder(); } },
			[WeakThis]() { if (auto* Self = WeakThis.Get()) { Self->OpenSettings(); } },
			ShoulderSwapKey
		);
	}

	const bool bCanPlay = bInputReady && IsCharacterInput(*Controller)
		&& !UGameplayStatics::IsGamePaused(Controller) && !Controller->IsLookInputIgnored();
	SetGameplayInput(bCanPlay, *Controller);
	if (bInputActive)
	{
		NewCharacter->bUseControllerRotationYaw = true;
		if (UCharacterMovementComponent* Movement = NewCharacter->GetCharacterMovement())
		{
			Movement->bOrientRotationToMovement = false;
			Movement->bUseControllerDesiredRotation = false;
		}
		Controller->SetControlRotation(LookRotation);
	}
}

void UZBCityCameraModifier::OpenSettings()
{
	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	if (!bInputActive || !Controller || !IsCharacterInput(*Controller) || UGameplayStatics::IsGamePaused(Controller))
	{
		return;
	}

	UObject* Manager = ReadObject(Controller, TEXT("PlayerControllerManager"));
	UFunction* OpenPause = Manager ? Manager->FindFunction(TEXT("HandleInput_PauseMenu")) : nullptr;
	if (!OpenPause || OpenPause->ParmsSize != 0 || ReadBool(Manager, TEXT("PauseMenuIsOpened")))
	{
		return;
	}

	// The template owns pause, input mapping and restoration of the HUD when the player resumes.
	Manager->ProcessEvent(OpenPause, nullptr);
	const UObject* HUD = ReadObject(Controller, TEXT("HUDManager"));
	UUserWidget* PauseMenu = Cast<UUserWidget>(ReadObject(HUD, TEXT("PauseMenuWidget")));
	UUserWidget* Settings = Cast<UUserWidget>(ReadObject(PauseMenu, TEXT("SettingsMasterButton")));
	if (UButton* Button = Settings ? Cast<UButton>(Settings->GetWidgetFromName(TEXT("Button"))) : nullptr)
	{
		Button->OnClicked.Broadcast();
	}
}

void UZBCityCameraModifier::ReleasePlayer()
{
	if (APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr)
	{
		SetGameplayInput(false, *Controller);
	}
	Input.Reset();
	Reticle.Reset();
	bInputReady = false;
	bInputActive = false;
	if (Character.IsValid())
	{
		SetCharacter(nullptr);
	}
	else
	{
		Interaction.Reset();
		ViewModel.Reset();
	}
}

void UZBCityCameraModifier::Look(const FVector2D& Value)
{
	if (!bInputActive || !CameraOwner)
	{
		return;
	}
	if (APlayerController* Controller = CameraOwner->GetOwningPlayerController())
	{
		LookRotation.Yaw = FRotator::NormalizeAxis(LookRotation.Yaw + Value.X * LookSensitivity);
		LookRotation.Pitch = FMath::Clamp(LookRotation.Pitch + Value.Y * LookSensitivity, -80.0, 80.0);
		Controller->SetControlRotation(LookRotation);
	}
}

void UZBCityCameraModifier::TogglePerspective()
{
	if (bInputActive)
	{
		bFirstPerson = !bFirstPerson;
		CurrentFOV = bFirstPerson ? FirstPersonFOV : ThirdPersonFOV;
		ShoulderReach = 1.0f;
	}
}

void UZBCityCameraModifier::SwapShoulder()
{
	if (bInputActive && !bFirstPerson)
	{
		bRightShoulder = !bRightShoulder;
		ShoulderReach = 1.0f;
	}
}

FVector UZBCityCameraModifier::ResolveShoulderLocation(ACharacter& Pawn, const FVector& Eye, float DeltaTime)
{
	const FVector Right = FRotationMatrix(FRotator(0.0, LookRotation.Yaw, 0.0)).GetUnitAxis(EAxis::Y);
	const FVector Offset = -LookRotation.Vector() * ShoulderDistance
		+ Right * (bRightShoulder ? ShoulderOffset : -ShoulderOffset)
		+ FVector(0.0, 0.0, ShoulderHeight);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(ZBCityShoulderCamera), false, &Pawn);
	TArray<AActor*> AttachedActors;
	Pawn.GetAttachedActors(AttachedActors, true, true);
	Query.AddIgnoredActors(AttachedActors);
	FHitResult Hit;
	const bool bBlocked = Pawn.GetWorld()->SweepSingleByChannel(Hit, Eye, Eye + Offset,
		FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(CameraProbeRadius), Query);
	const float AvailableReach = bBlocked ? FMath::Max(0.0f, Hit.Time - 0.01f) : 1.0f;
	ShoulderReach = AvailableReach <= ShoulderReach
		? AvailableReach : FMath::FInterpTo(ShoulderReach, AvailableReach, DeltaTime, ObstructionRecoverySpeed);
	return Eye + Offset * ShoulderReach;
}

bool UZBCityCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& POV)
{
	ACharacter* Pawn = Character.Get();
	if (!Pawn || !CameraOwner || CameraOwner->GetViewTarget() != Pawn)
	{
		return false;
	}

	const bool bAiming = ReadBool(Pawn, TEXT("AimingMode"));
	const float TargetFOV = bFirstPerson
		? (bAiming ? FirstPersonAimFOV : FirstPersonFOV)
		: (bAiming ? ThirdPersonAimFOV : ThirdPersonFOV);
	CurrentFOV = FMath::FInterpTo(CurrentFOV, TargetFOV, DeltaTime, 13.0f);
	const double TargetEyeHeight = Pawn->GetPawnViewLocation().Z - Pawn->GetActorLocation().Z;
	EyeHeight = FMath::FInterpTo(EyeHeight, static_cast<float>(TargetEyeHeight), DeltaTime, 16.0f);
	const FVector Eye = Pawn->GetActorLocation() + FVector(0.0, 0.0, EyeHeight);
	POV.Location = bFirstPerson ? Eye : ResolveShoulderLocation(*Pawn, Eye, DeltaTime);
	POV.Rotation = LookRotation;
	POV.FOV = CurrentFOV;
	POV.DesiredFOV = CurrentFOV;
	POV.ProjectionMode = ECameraProjectionMode::Perspective;
	POV.bUseFirstPersonParameters = bFirstPerson;
	POV.FirstPersonFOV = bAiming ? 68.0f : 78.0f;
	POV.FirstPersonScale = 0.75f;
	ViewModel.Update(Pawn, POV, bFirstPerson, bAiming, DeltaTime);
	if (APlayerController* Controller = CameraOwner->GetOwningPlayerController(); bInputActive && Controller)
	{
		Interaction.Update(*Pawn, *Controller, POV);
	}
	return false;
}

bool UZBCityPerspectiveSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld()
		&& UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == CityPackage;
}

void UZBCityPerspectiveSubsystem::Tick(float DeltaTime)
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	APlayerCameraManager* CurrentManager = Controller && Controller->IsLocalController()
		? Controller->PlayerCameraManager : nullptr;
	if (CurrentManager != CameraManager.Get())
	{
		RemoveModifier();
		CameraManager = CurrentManager;
	}

	if (CurrentManager && !Modifier)
	{
		Modifier = Cast<UZBCityCameraModifier>(CurrentManager->AddNewCameraModifier(UZBCityCameraModifier::StaticClass()));
	}
	if (Modifier)
	{
		Modifier->UpdatePlayer();
	}
}

void UZBCityPerspectiveSubsystem::RemoveModifier()
{
	if (IsValid(Modifier))
	{
		Modifier->ReleasePlayer();
		if (APlayerCameraManager* Manager = CameraManager.Get())
		{
			Manager->RemoveCameraModifier(Modifier);
		}
	}
	Modifier = nullptr;
	CameraManager.Reset();
}

void UZBCityPerspectiveSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	SpawnHandler = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateStatic(&EnableZombieHitCollision));
	for (TActorIterator<ACharacter> It(&InWorld); It; ++It)
	{
		EnableZombieHitCollision(*It);
	}
}

void UZBCityPerspectiveSubsystem::RemoveSpawnHandler(UWorld& World)
{
	if (SpawnHandler.IsValid())
	{
		World.RemoveOnActorSpawnedHandler(SpawnHandler);
		SpawnHandler.Reset();
	}
}

void UZBCityPerspectiveSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	RemoveSpawnHandler(InWorld);
	RemoveModifier();
	Super::OnWorldEndPlay(InWorld);
}

void UZBCityPerspectiveSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		RemoveSpawnHandler(*World);
	}
	RemoveModifier();
	Super::Deinitialize();
}

TStatId UZBCityPerspectiveSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UZBCityPerspectiveSubsystem, STATGROUP_Tickables);
}

bool UZBCityPerspectiveSubsystem::IsGameplayInputActive() const
{
	return Modifier && Modifier->IsGameplayInputActive();
}

bool UZBGameViewportClient::InputKey(const FInputKeyEventArgs& EventArgs)
{
	UWorld* GameWorld = GetWorld();
	if (EventArgs.Key == EKeys::Tilde && GameWorld && GameWorld->GetSubsystem<UZBCityPerspectiveSubsystem>())
	{
		// In the city, forward the development shortcut before the debug console can take it.
		if (APlayerController* Controller = GameWorld->GetFirstPlayerController(); Controller && Controller->IsLocalController())
		{
			Controller->InputKey(EventArgs);
		}
		return true;
	}
	return Super::InputKey(EventArgs);
}

bool UZBGameViewportClient::GetMousePosition(FVector2D& MousePosition) const
{
	const UWorld* GameWorld = GetWorld();
	const UZBCityPerspectiveSubsystem* City = GameWorld ? GameWorld->GetSubsystem<UZBCityPerspectiveSubsystem>() : nullptr;
	if (City && City->IsGameplayInputActive() && Viewport)
	{
		const FIntPoint Size = Viewport->GetSizeXY();
		if (Size.X > 0 && Size.Y > 0)
		{
			// ET21's existing cursor traces now originate at the crosshair while looking in the city.
			MousePosition = FVector2D(Size.X * 0.5, Size.Y * 0.5);
			return true;
		}
	}

	return Super::GetMousePosition(MousePosition);
}
