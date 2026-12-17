#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UGameViewportClient;
class ULocalPlayer;
class SWidget;

class FZBCityReticle
{
public:
	void SetVisible(APlayerController& Controller, bool bVisible);
	void Reset();

private:
	TWeakObjectPtr<ULocalPlayer> Player;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TSharedPtr<SWidget> Widget;
};
