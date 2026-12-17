#include "ZBCityEnvironmentLightingSubsystem.h"

#include "Components/SkyLightComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"

namespace
{
const TCHAR* const SettingsSection = TEXT("ZB.EnvironmentLighting");
const TCHAR* const SettingsKey = TEXT("BrightnessPercent");
const FName CitySkyTag(TEXT("ZBCityAmbientSky"));

float ClampPercent(float Percent, float Fallback)
{
	return FMath::Clamp(FMath::IsFinite(Percent) ? Percent : Fallback, 0.0f, 100.0f);
}

float GetEngineSkyMultiplier()
{
	const IConsoleVariable* Multiplier = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SkylightIntensityMultiplier"));
	return Multiplier ? Multiplier->GetFloat() : 1.0f;
}
}

bool UZBCityEnvironmentLightingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld()
		&& UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == TEXT("/Game/ZB/Maps/Raids/City/L_ZB_City");
}

void UZBCityEnvironmentLightingSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	for (TActorIterator<ASkyLight> It(&World); It; ++It)
	{
		if (It->ActorHasTag(CitySkyTag))
		{
			Sky = It->GetLightComponent();
			break;
		}
	}

	if (Sky.IsValid())
	{
		ScalabilityChanged = Scalability::OnScalabilitySettingsChanged.AddUObject(this, &ThisClass::HandleScalabilityChanged);
		RestoreSavedBrightness();
	}
}

void UZBCityEnvironmentLightingSubsystem::Deinitialize()
{
	Scalability::OnScalabilitySettingsChanged.Remove(ScalabilityChanged);
	Sky.Reset();
	Super::Deinitialize();
}

float UZBCityEnvironmentLightingSubsystem::GetDefaultBrightnessPercent()
{
	return ClampPercent(GetDefault<ThisClass>()->DefaultBrightnessPercent, 66.666667f);
}

float UZBCityEnvironmentLightingSubsystem::GetSavedBrightnessPercent()
{
	const float DefaultPercent = GetDefaultBrightnessPercent();
	float Percent = DefaultPercent;
	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		GConfig->GetFloat(SettingsSection, SettingsKey, Percent, GGameUserSettingsIni);
	}
	return ClampPercent(Percent, DefaultPercent);
}

void UZBCityEnvironmentLightingSubsystem::SaveBrightnessPercent(float Percent)
{
	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		GConfig->SetFloat(SettingsSection, SettingsKey, ClampPercent(Percent, GetDefaultBrightnessPercent()), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UZBCityEnvironmentLightingSubsystem::PreviewBrightnessPercent(float Percent)
{
	CurrentPercent = ClampPercent(Percent, GetDefaultBrightnessPercent());
	ApplyBrightness();
}

void UZBCityEnvironmentLightingSubsystem::RestoreSavedBrightness()
{
	PreviewBrightnessPercent(GetSavedBrightnessPercent());
}

float UZBCityEnvironmentLightingSubsystem::GetEffectiveSkyIntensity() const
{
	const USkyLightComponent* Component = Sky.Get();
	return Component ? Component->Intensity * GetEngineSkyMultiplier() : 0.0f;
}

void UZBCityEnvironmentLightingSubsystem::ApplyBrightness() const
{
	USkyLightComponent* Component = Sky.Get();
	const float Multiplier = GetEngineSkyMultiplier();
	if (Component && Multiplier > UE_SMALL_NUMBER)
	{
		// The engine also scales the Sky Light at Low GI quality. Keep the saved slider level consistent.
		const float Intensity = FMath::Lerp(MinimumSkyIntensity, MaximumSkyIntensity, CurrentPercent / 100.0f);
		Component->SetIntensity(Intensity / Multiplier);
	}
}

void UZBCityEnvironmentLightingSubsystem::HandleScalabilityChanged(const Scalability::FQualityLevels&)
{
	ApplyBrightness();
}
