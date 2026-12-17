#include "ZBCityInteraction.h"

#include "Camera/CameraTypes.h"
#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	UObject* ReadObject(const UObject& Object, FName Name)
	{
		const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Object.GetClass(), Name);
		return Property ? Property->GetObjectPropertyValue_InContainer(&Object) : nullptr;
	}

	bool ReadBool(const UObject& Object, FName Name)
	{
		const FBoolProperty* Property = FindFProperty<FBoolProperty>(Object.GetClass(), Name);
		return Property && Property->GetPropertyValue_InContainer(&Object);
	}

	void WriteBool(UObject& Object, FName Name, bool bValue)
	{
		if (const FBoolProperty* Property = FindFProperty<FBoolProperty>(Object.GetClass(), Name))
		{
			Property->SetPropertyValue_InContainer(&Object, bValue);
		}
	}

	double GetInteractionRange(const UObject& Object)
	{
		const FName Name(TEXT("InteractionDistance"));
		if (const FDoubleProperty* Property = FindFProperty<FDoubleProperty>(Object.GetClass(), Name))
		{
			return FMath::Max(0.0, Property->GetPropertyValue_InContainer(&Object));
		}
		if (const FFloatProperty* Property = FindFProperty<FFloatProperty>(Object.GetClass(), Name))
		{
			return FMath::Max(0.0f, Property->GetPropertyValue_InContainer(&Object));
		}
		return 200.0;
	}

	void CallWithoutInputs(UObject& Manager, FName Name)
	{
		if (UFunction* Function = Manager.FindFunction(Name))
		{
			FStructOnScope Parameters(Function);
			Manager.ProcessEvent(Function, Parameters.GetStructMemory());
		}
	}

	bool SetTargetParameters(const UFunction& Function, void* Buffer, AActor* Actor, UPrimitiveComponent* Component)
	{
		const FObjectPropertyBase* ActorParam = FindFProperty<FObjectPropertyBase>(&Function, TEXT("TargetActor"));
		const FObjectPropertyBase* ComponentParam = FindFProperty<FObjectPropertyBase>(&Function, TEXT("TargetComponent"));
		if (!ActorParam || !ComponentParam)
		{
			return false;
		}

		ActorParam->SetObjectPropertyValue_InContainer(Buffer, Actor);
		ComponentParam->SetObjectPropertyValue_InContainer(Buffer, Component);
		return true;
	}

	void ApplyTarget(UObject& Manager, AActor* Actor, UPrimitiveComponent* Component)
	{
		if (ReadObject(Manager, TEXT("TargetActor")) == Actor
			&& ReadObject(Manager, TEXT("TargetComponent")) == Component)
		{
			return;
		}
		if (UFunction* Function = Manager.FindFunction(TEXT("SetTargetActorAndComponent")))
		{
			FStructOnScope Parameters(Function);
			if (SetTargetParameters(*Function, Parameters.GetStructMemory(), Actor, Component))
			{
				Manager.ProcessEvent(Function, Parameters.GetStructMemory());
			}
		}
	}

	bool FindPossibleTarget(UObject& Manager, AActor& Actor, UPrimitiveComponent*& HitComponent)
	{
		UFunction* Function = Manager.FindFunction(TEXT("FindPossibleTargetActorAndComponent"));
		const FObjectPropertyBase* ActorResult = Function
			? FindFProperty<FObjectPropertyBase>(Function, TEXT("PossibleActor")) : nullptr;
		const FObjectPropertyBase* ComponentResult = Function
			? FindFProperty<FObjectPropertyBase>(Function, TEXT("PossibleComponent")) : nullptr;
		const FBoolProperty* SuccessResult = Function ? FindFProperty<FBoolProperty>(Function, TEXT("Success")) : nullptr;
		if (!ActorResult || !ComponentResult || !SuccessResult)
		{
			return false;
		}

		const auto Resolve = [&](UPrimitiveComponent* Candidate)
		{
			FStructOnScope Parameters(Function);
			void* Buffer = Parameters.GetStructMemory();
			if (!SetTargetParameters(*Function, Buffer, &Actor, Candidate))
			{
				return false;
			}
			Manager.ProcessEvent(Function, Buffer);
			if (!SuccessResult->GetPropertyValue_InContainer(Buffer) || ActorResult->GetObjectPropertyValue_InContainer(Buffer) != &Actor)
			{
				return false;
			}
			HitComponent = Cast<UPrimitiveComponent>(ComponentResult->GetObjectPropertyValue_InContainer(Buffer));
			return true;
		};

		// Actor-level interactions such as pickups can resolve their own component.
		return Resolve(HitComponent) || (HitComponent && Resolve(nullptr));
	}

	void UseCameraTargeting(UActorComponent& Manager)
	{
		Manager.SetComponentTickEnabled(false);
		WriteBool(Manager, TEXT("CheckOverlappedActors"), false);
		WriteBool(Manager, TEXT("CheckInteractionDistance"), true);
		WriteBool(Manager, TEXT("CheckTraceToInteractable"), false);
	}
}

void FZBCityInteraction::Update(ACharacter& Pawn, APlayerController& Controller, const FMinimalViewInfo& View)
{
	UActorComponent* CurrentManager =
		Cast<UActorComponent>(ReadObject(Controller, TEXT("PlayerInteractionsManager")));
	if (!IsValid(CurrentManager) || !ReadBool(*CurrentManager, TEXT("IsInitialized")))
	{
		Reset();
		return;
	}

	if (Manager.Get() != CurrentManager || BoundPawn.Get() != &Pawn)
	{
		Reset();
		Manager = CurrentManager;
		BoundPawn = &Pawn;
		bOriginalTickEnabled = CurrentManager->IsComponentTickEnabled();
		bOriginalCheckOverlap = ReadBool(*CurrentManager, TEXT("CheckOverlappedActors"));
		bOriginalCheckDistance = ReadBool(*CurrentManager, TEXT("CheckInteractionDistance"));
		bOriginalCheckTrace = ReadBool(*CurrentManager, TEXT("CheckTraceToInteractable"));
	}

	const FObjectPropertyBase* PawnLink =
		FindFProperty<FObjectPropertyBase>(Pawn.GetClass(), TEXT("PlayerInteractionManager"));
	if (PawnLink && !PawnLink->GetObjectPropertyValue_InContainer(&Pawn)
		&& CurrentManager->IsA(PawnLink->PropertyClass))
	{
		PawnLink->SetObjectPropertyValue_InContainer(&Pawn, CurrentManager);
		bLinkedPawnToManager = true;
	}
	UseCameraTargeting(*CurrentManager);

	const double Range = GetInteractionRange(*CurrentManager);
	const FVector TraceEnd = View.Location + View.Rotation.Vector() * (Range + FVector::Dist(View.Location, Pawn.GetActorLocation()));
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ZBCityInteraction), false, &Pawn);
	TArray<AActor*> Attachments;
	Pawn.GetAttachedActors(Attachments, true, true);
	Query.AddIgnoredActors(Attachments);

	AActor* Target = nullptr;
	UPrimitiveComponent* TargetComponent = nullptr;
	FHitResult CameraHit;
	UWorld* World = Pawn.GetWorld();
	if (World->LineTraceSingleByChannel(CameraHit, View.Location, TraceEnd, ECC_Visibility, Query)
		&& FVector::DistSquared(Pawn.GetActorLocation(), CameraHit.ImpactPoint) <= FMath::Square(Range))
	{
		AActor* HitActor = CameraHit.GetActor();
		if (IsValid(HitActor) && HitActor->FindFunction(TEXT("CheckCanInteractWithActor_BPI")))
		{
			FHitResult Obstruction;
			const FVector Eye = Pawn.GetPawnViewLocation();
			const FVector TargetPoint = CameraHit.ImpactPoint;
			if (!World->LineTraceSingleByChannel(Obstruction, Eye, TargetPoint, ECC_Visibility, Query)
				|| Obstruction.GetActor() == HitActor)
			{
				TargetComponent = CameraHit.GetComponent();
				if (FindPossibleTarget(*CurrentManager, *HitActor, TargetComponent))
				{
					Target = HitActor;
				}
				else
				{
					TargetComponent = nullptr;
				}
			}
		}
	}

	if (const UObject* ActiveInteraction = ReadObject(*CurrentManager, TEXT("InteractableActor")))
	{
		if (ActiveInteraction != Target || ReadObject(*CurrentManager, TEXT("InteractableComponent")) != TargetComponent)
		{
			CallWithoutInputs(*CurrentManager, TEXT("StopInteractionInput"));
		}
		else
		{
			CallWithoutInputs(*CurrentManager, TEXT("CheckInteractableActor"));
			return;
		}
	}
	ApplyTarget(*CurrentManager, Target, TargetComponent);
	UseCameraTargeting(*CurrentManager);
}

void FZBCityInteraction::Reset()
{
	if (UActorComponent* Previous = Manager.Get())
	{
		if (ReadObject(*Previous, TEXT("InteractableActor")))
		{
			CallWithoutInputs(*Previous, TEXT("StopInteractionInput"));
		}
		ApplyTarget(*Previous, nullptr, nullptr);
		WriteBool(*Previous, TEXT("CheckOverlappedActors"), bOriginalCheckOverlap);
		WriteBool(*Previous, TEXT("CheckInteractionDistance"), bOriginalCheckDistance);
		WriteBool(*Previous, TEXT("CheckTraceToInteractable"), bOriginalCheckTrace);
		Previous->SetComponentTickEnabled(bOriginalTickEnabled);

		if (ACharacter* Pawn = BoundPawn.Get(); Pawn && bLinkedPawnToManager)
		{
			const FObjectPropertyBase* PawnLink =
				FindFProperty<FObjectPropertyBase>(Pawn->GetClass(), TEXT("PlayerInteractionManager"));
			if (PawnLink && PawnLink->GetObjectPropertyValue_InContainer(Pawn) == Previous)
			{
				PawnLink->SetObjectPropertyValue_InContainer(Pawn, nullptr);
			}
		}
	}
	Manager.Reset();
	BoundPawn.Reset();
	bLinkedPawnToManager = false;
}
