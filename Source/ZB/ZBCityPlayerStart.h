#pragma once

#include "GameFramework/PlayerStart.h"
#include "ZBCityPlayerStart.generated.h"

/** A city insertion point. Its Player Start Tag identifies the placement. */
UCLASS(Blueprintable, meta = (DisplayName = "ZB City Player Start"))
class ZB_API AZBCityPlayerStart : public APlayerStart
{
	GENERATED_BODY()
};
