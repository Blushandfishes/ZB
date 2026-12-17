#include "ZBCityExtraction.h"

#include "ZBCityPlayerStart.h"
#include "Blueprint/UserWidget.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ZBCityExtraction"

DEFINE_LOG_CATEGORY_STATIC(LogZBCityExtraction, Log, All);

namespace
{
	const TCHAR* CityPackage = TEXT("/Game/ZB/Maps/Raids/City/L_ZB_City");
	const FName BunkerPackage(TEXT("/Game/ZB/Maps/Frontend/L_ZB_BunkerMenu"));
	const FName SpawnA(TEXT("Spawn_A"));
	const FName SpawnB(TEXT("Spawn_B"));
	const FName CheckpointExit(TEXT("Exit_01"));
	const FName InterchangeExit(TEXT("Exit_02"));
	const FName TunnelExit(TEXT("Exit_03"));
	const FName SaveManagerClass(TEXT("BP_AC_SaveGameManager_C"));

	UObject* ReadObject(const UObject* Owner, FName Name)
	{
		const FObjectPropertyBase* Property = Owner ? FindFProperty<FObjectPropertyBase>(Owner->GetClass(), Name) : nullptr;
		return Property ? Property->GetObjectPropertyValue_InContainer(Owner) : nullptr;
	}

	UActorComponent* FindSaveManager(const UWorld& World)
	{
		const AGameStateBase* GameState = World.GetGameState();
		if (!GameState)
		{
			return nullptr;
		}
		for (UActorComponent* Component : GameState->GetComponents())
		{
			if (Component && Component->GetClass()->GetFName() == SaveManagerClass)
			{
				return Component;
			}
		}
		return nullptr;
	}

	bool CommitNewRunSave(UActorComponent& Manager)
	{
		const FStrProperty* CurrentSlot = FindFProperty<FStrProperty>(Manager.GetClass(), TEXT("CurrentSaveSlotName"));
		UFunction* Save = Manager.FindFunction(TEXT("TrySaveGameToSlot"));
		const FStrProperty* SlotParam = Save ? FindFProperty<FStrProperty>(Save, TEXT("SaveSlotName")) : nullptr;
		const FBoolProperty* SuccessParam = Save ? FindFProperty<FBoolProperty>(Save, TEXT("Success")) : nullptr;
		if (!CurrentSlot || !SlotParam || !SuccessParam
			|| !SlotParam->HasAnyPropertyFlags(CPF_Parm) || !SuccessParam->HasAnyPropertyFlags(CPF_OutParm))
		{
			return false;
		}

		const FString Slot = CurrentSlot->GetPropertyValue_InContainer(&Manager);
		if (Slot.IsEmpty())
		{
			return false;
		}

		FStructOnScope Parameters(Save);
		uint8* Params = Parameters.GetStructMemory();
		SlotParam->SetPropertyValue_InContainer(Params, Slot);
		Manager.ProcessEvent(Save, Params);
		return SuccessParam->GetPropertyValue_InContainer(Params);
	}

	template <typename PropertyType>
	const PropertyType* FindSaveMember(const UStruct& Structure, const TCHAR* Name)
	{
		const FString GeneratedPrefix = FString(Name) + TEXT("_");
		for (TFieldIterator<PropertyType> It(&Structure); It; ++It)
		{
			const FString PropertyName = It->GetName();
			if (PropertyName == Name || PropertyName.StartsWith(GeneratedPrefix))
			{
				return *It;
			}
		}
		return nullptr;
	}

	TOptional<bool> HasSavedPlayerTransform(const USaveGame& Save)
	{
		const FMapProperty* Levels = FindFProperty<FMapProperty>(Save.GetClass(), TEXT("LevelsActorsData"));
		const FStructProperty* LevelData = Levels ? CastField<FStructProperty>(Levels->ValueProp) : nullptr;
		const FMapProperty* Actors = LevelData ? FindSaveMember<FMapProperty>(*LevelData->Struct, TEXT("ActorsData")) : nullptr;
		const FStructProperty* ActorData = Actors ? CastField<FStructProperty>(Actors->ValueProp) : nullptr;
		if (!ActorData)
		{
			return {};
		}

		const FStructProperty* Transform = FindSaveMember<FStructProperty>(*ActorData->Struct, TEXT("Transform"));
		const FMapProperty* Variables = FindSaveMember<FMapProperty>(*ActorData->Struct, TEXT("StringVariables"));
		const FStrProperty* VariableValue = Variables ? CastField<FStrProperty>(Variables->ValueProp) : nullptr;
		if (!Transform || Transform->Struct != TBaseStructure<FTransform>::Get() || !VariableValue
			|| !CastField<FNameProperty>(Variables->KeyProp))
		{
			return {};
		}

		// PlayersData only holds customization in ET21. The player's saved pose lives with the level's actor data.
		const FObjectPropertyBase* ActorClass = FindSaveMember<FObjectPropertyBase>(*ActorData->Struct, TEXT("ActorClass"));
		const FName PlayerIdKey(TEXT("PlayerID"));
		const FScriptMapHelper SavedLevels(Levels, Levels->ContainerPtrToValuePtr<void>(&Save));
		for (auto Level = SavedLevels.CreateIterator(); Level; ++Level)
		{
			const FScriptMapHelper SavedActors(Actors, Actors->ContainerPtrToValuePtr<void>(SavedLevels.GetValuePtr(Level)));
			for (auto Actor = SavedActors.CreateIterator(); Actor; ++Actor)
			{
				const uint8* Record = SavedActors.GetValuePtr(Actor);
				const FTransform& Pose = *Transform->ContainerPtrToValuePtr<FTransform>(Record);
				if (!Pose.IsValid())
				{
					continue;
				}

				FScriptMapHelper SavedVariables(Variables, Variables->ContainerPtrToValuePtr<void>(Record));
				const uint8* SavedId = SavedVariables.FindValueFromHash(&PlayerIdKey);
				const UClass* Class = ActorClass ? Cast<UClass>(ActorClass->GetObjectPropertyValue_InContainer(Record)) : nullptr;
				const FString ClassName = Class ? Class->GetName() : FString();
				if ((SavedId && !VariableValue->GetPropertyValue(SavedId).IsEmpty())
					|| ClassName.StartsWith(TEXT("BP_ZB_Player_")) || ClassName.StartsWith(TEXT("BP_Character_Player_")))
				{
					return true;
				}
			}
		}
		return false;
	}

	FName ResolveFirstArrivalStart(const APlayerController& Controller)
	{
		const AZBCityPlayerStart* StartSpot = Cast<AZBCityPlayerStart>(Controller.StartSpot.Get());
		if (StartSpot && (StartSpot->PlayerStartTag == SpawnA || StartSpot->PlayerStartTag == SpawnB))
		{
			return StartSpot->PlayerStartTag;
		}

		// ET21 can create the first pawn without retaining the engine StartSpot.
		const ACharacter* Pawn = Cast<ACharacter>(Controller.GetPawn());
		if (!Pawn)
		{
			return NAME_None;
		}
		const FVector PawnLocation = Pawn->GetActorLocation();
		const double VerticalTolerance = 2.0 * Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		double NearestDistanceSq = FMath::Square(150.0);
		FName Arrival = NAME_None;
		for (TActorIterator<AZBCityPlayerStart> It(Controller.GetWorld()); It; ++It)
		{
			const FName Tag = It->PlayerStartTag;
			const FVector StartLocation = It->GetActorLocation();
			const double DistanceSq = FVector::DistSquared2D(PawnLocation, StartLocation);
			if ((Tag == SpawnA || Tag == SpawnB) && FMath::Abs(PawnLocation.Z - StartLocation.Z) <= VerticalTolerance
				&& DistanceSq < NearestDistanceSq)
			{
				Arrival = Tag;
				NearestDistanceSq = DistanceSq;
			}
		}
		return Arrival;
	}

	bool IsDead(const ACharacter& Character)
	{
		const FBoolProperty* Dead = FindFProperty<FBoolProperty>(Character.GetClass(), TEXT("CharacterIsDead"));
		return Dead && Dead->GetPropertyValue_InContainer(&Character);
	}
}

AZBCityExtractionZone::AZBCityExtractionZone()
{
	PrimaryActorTick.bCanEverTick = false;
	ZoneBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBox"));
	SetRootComponent(ZoneBox);
	ZoneBox->InitBoxExtent(FVector(250.0, 250.0, 140.0));
	ZoneBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ZoneBox->SetCollisionObjectType(ECC_WorldDynamic);
	ZoneBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ZoneBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ZoneBox->SetGenerateOverlapEvents(true);
	ZoneBox->SetCanEverAffectNavigation(false);
	ZoneBox->SetHiddenInGame(true);
	ZoneBox->ShapeColor = FColor(42, 233, 156);
}

void AZBCityExtractionZone::BeginPlay()
{
	Super::BeginPlay();
	ZoneBox->OnComponentBeginOverlap.AddDynamic(this, &AZBCityExtractionZone::HandleZoneEntry);
}

void AZBCityExtractionZone::HandleZoneEntry(UPrimitiveComponent*, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32, bool bFromSweep, const FHitResult& Sweep)
{
	// Initial overlaps during spawn and unswept position restoration do not complete the run.
	if (!bExtractionEnabled || ExtractionId.IsNone() || !bFromSweep || Sweep.bStartPenetrating)
	{
		return;
	}
	ACharacter* Character = Cast<ACharacter>(OtherActor);
	if (Character && OtherComponent == Character->GetRootComponent())
	{
		if (UZBCityExtractionSubsystem* Extraction = GetWorld()->GetSubsystem<UZBCityExtractionSubsystem>())
		{
			Extraction->TryExtract(*this, *Character);
		}
	}
}

bool UZBCityExtractionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld()
		&& UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == CityPackage;
}

void UZBCityExtractionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(ResolveRunSpawnTimer, this,
		&UZBCityExtractionSubsystem::ResolveRunSpawn, 0.25f, true);
}

void UZBCityExtractionSubsystem::ResolveRunSpawn()
{
	UWorld* World = GetWorld();
	if (!World || bRunSpawnResolved)
	{
		return;
	}

	APlayerController* Controller = World->GetFirstPlayerController();
	UActorComponent* Manager = FindSaveManager(*World);
	USaveGame* Save = Cast<USaveGame>(ReadObject(Manager, TEXT("CurrentSaveGame")));
	const UUserWidget* Loading = Cast<UUserWidget>(ReadObject(ReadObject(Controller, TEXT("HUDManager")), TEXT("LoadingScreenWidget")));
	if (!Controller || !Controller->IsLocalController() || !IsValid(Controller->GetPawn()) || !Save
		|| (Loading && Loading->IsInViewport()))
	{
		return;
	}

	const FNameProperty* Origin = FindFProperty<FNameProperty>(Save->GetClass(), TEXT("ZBRunSpawnId"));
	const FName SavedSpawn = Origin ? Origin->GetPropertyValue_InContainer(Save) : NAME_None;
	bool bPersistNewRun = false;
	if (SavedSpawn == SpawnA || SavedSpawn == SpawnB)
	{
		RunSpawnId = SavedSpawn;
	}
	else if (Origin && SavedSpawn.IsNone())
	{
		const TOptional<bool> SavedPlayerTransform = HasSavedPlayerTransform(*Save);
		// A progressed save without an origin has no reliable route metadata. It retains the universal exit.
		if (SavedPlayerTransform.IsSet() && !SavedPlayerTransform.GetValue())
		{
			RunSpawnId = ResolveFirstArrivalStart(*Controller);
			if (!RunSpawnId.IsNone())
			{
				Origin->SetPropertyValue_InContainer(Save, RunSpawnId);
				bPersistNewRun = true;
			}
		}
	}

	bRunSpawnResolved = true;
	StopResolvingRunSpawn();
	if (bPersistNewRun && !CommitNewRunSave(*Manager))
	{
		UE_LOG(LogZBCityExtraction, Warning,
			TEXT("Could not immediately persist the city spawn. The active progress save retains the route for the next save."));
	}
	UE_LOG(LogZBCityExtraction, Display, TEXT("City extraction route origin: %s"), *RunSpawnId.ToString());
}

void UZBCityExtractionSubsystem::StopResolvingRunSpawn()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ResolveRunSpawnTimer);
	}
}

bool UZBCityExtractionSubsystem::IsExtractionZoneAllowed(FName ZoneId) const
{
	return ZoneId == InterchangeExit
		|| (ZoneId == CheckpointExit && RunSpawnId == SpawnA)
		|| (ZoneId == TunnelExit && RunSpawnId == SpawnB);
}

void UZBCityExtractionSubsystem::TryExtract(const AZBCityExtractionZone& Zone, ACharacter& Character)
{
	APlayerController* Controller = Cast<APlayerController>(Character.GetController());
	if (IsExtractionComplete() || !Controller || !Controller->IsLocalController()
		|| Controller->GetPawn() != &Character || Controller != GetWorld()->GetFirstPlayerController()
		|| Character.IsActorBeingDestroyed() || IsDead(Character) || UGameplayStatics::IsGamePaused(this))
	{
		return;
	}

	ResolveRunSpawn();
	if (!IsExtractionZoneAllowed(Zone.ExtractionId))
	{
		return;
	}

	CompletedZoneId = Zone.ExtractionId;
	UE_LOG(LogZBCityExtraction, Display, TEXT("City extraction completed at %s"), *CompletedZoneId.ToString());
	UGameplayStatics::SetGamePaused(this, true);
	ShowResult(*Controller, Zone.DisplayName.IsEmpty() ? FText::FromName(CompletedZoneId) : Zone.DisplayName);
}

void UZBCityExtractionSubsystem::ShowResult(APlayerController& Controller, const FText& ZoneName)
{
	ULocalPlayer* Player = Controller.GetLocalPlayer();
	UGameViewportClient* CurrentViewport = Player ? Player->ViewportClient : nullptr;
	if (!CurrentViewport)
	{
		return;
	}

	Viewport = CurrentViewport;
	TSharedPtr<SButton> ReturnButton;
	ResultWidget = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.01f, 0.02f, 0.02f, 0.74f))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).MinDesiredWidth(360.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.04f, 0.065f, 0.06f, 1.0f))
				.Padding(24.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SNew(STextBlock).Text(LOCTEXT("Title", "撤离成功"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 20.0f)
					[
						SNew(STextBlock).Text(FText::Format(LOCTEXT("ZoneReached", "已从 {0} 撤离。"), ZoneName))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SAssignNew(ReturnButton, SButton)
						.Text(LOCTEXT("ReturnToBunker", "返回地堡"))
						.OnClicked_UObject(this, &UZBCityExtractionSubsystem::ReturnToBunker)
					]
				]
			]
		];
	// The result must cover the game layers, including ET21's fullscreen HUD.
	CurrentViewport->AddViewportWidgetContent(ResultWidget.ToSharedRef(), 10000);
	Controller.bShowMouseCursor = true;
	FInputModeUIOnly ResultInputMode;
	ResultInputMode.SetWidgetToFocus(ReturnButton);
	Controller.SetInputMode(ResultInputMode);
}

void UZBCityExtractionSubsystem::RemoveResult()
{
	if (ResultWidget && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(ResultWidget.ToSharedRef());
	}
	ResultWidget.Reset();
	Viewport.Reset();
}

FReply UZBCityExtractionSubsystem::ReturnToBunker()
{
	if (!bReturningToBunker)
	{
		bReturningToBunker = true;
		UGameplayStatics::SetGamePaused(this, false);
		UGameplayStatics::OpenLevel(this, BunkerPackage);
	}
	return FReply::Handled();
}

void UZBCityExtractionSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	StopResolvingRunSpawn();
	RemoveResult();
	Super::OnWorldEndPlay(InWorld);
}

void UZBCityExtractionSubsystem::Deinitialize()
{
	StopResolvingRunSpawn();
	RemoveResult();
	Super::Deinitialize();
}

#undef LOCTEXT_NAMESPACE
