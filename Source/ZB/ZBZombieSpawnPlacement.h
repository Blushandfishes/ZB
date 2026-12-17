#pragma once

#include "CoreMinimal.h"

class ACharacter;
class APlayerController;
class APlayerStart;
class AZBCityExtractionZone;
class AZBZombieSpawnZone;
class UWorld;

namespace ZBZombieSpawnPlacement
{
	struct FProtectionCache
	{
		TArray<TWeakObjectPtr<APlayerStart>> Starts;
		TArray<TWeakObjectPtr<AZBCityExtractionZone>> Exits;
	};

	void CaptureProtection(UWorld& World, FProtectionCache& OutProtection);

	bool FindSpawnTransform(const AZBZombieSpawnZone& Zone, const APlayerController& Player,
		const ACharacter& Prototype, const FProtectionCache& Protection, int32 AttemptIndex,
		FTransform& OutTransform, FString& OutReason);
}
