#include "ZBCityReticle.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

void FZBCityReticle::SetVisible(APlayerController& Controller, bool bVisible)
{
	ULocalPlayer* LocalPlayer = Controller.GetLocalPlayer();
	UGameViewportClient* CurrentViewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
	if (Player.Get() != LocalPlayer || Viewport.Get() != CurrentViewport)
	{
		Reset();
	}
	if (!Widget && bVisible && CurrentViewport)
	{
		Player = LocalPlayer;
		Viewport = CurrentViewport;
		Widget = SNew(SOverlay)
			.Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(14.0f).HeightOverride(2.0f)
				[SNew(SColorBlock).Color(FLinearColor::White)]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(2.0f).HeightOverride(14.0f)
				[SNew(SColorBlock).Color(FLinearColor::White)]
			];
		CurrentViewport->AddViewportWidgetForPlayer(LocalPlayer, Widget.ToSharedRef(), 5);
	}
	if (Widget)
	{
		Widget->SetVisibility(bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void FZBCityReticle::Reset()
{
	if (Widget && Player.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetForPlayer(Player.Get(), Widget.ToSharedRef());
	}
	Widget.Reset();
	Player.Reset();
	Viewport.Reset();
}
