#pragma once

#include "CoreMinimal.h"

class ACharacter;
class APlayerController;
class UActorComponent;
struct FMinimalViewInfo;

class FZBCityInteraction
{
public:
	void Update(ACharacter& Pawn, APlayerController& Controller, const FMinimalViewInfo& View);
	void Reset();

private:
	TWeakObjectPtr<UActorComponent> Manager;
	TWeakObjectPtr<ACharacter> BoundPawn;
	bool bOriginalTickEnabled = false;
	bool bOriginalCheckOverlap = false;
	bool bOriginalCheckDistance = false;
	bool bOriginalCheckTrace = false;
	bool bLinkedPawnToManager = false;
};
