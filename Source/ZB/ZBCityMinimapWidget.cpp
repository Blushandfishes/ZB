#include "ZBCityMinimapWidget.h"

#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	constexpr float DesiredSide = 162.0f;
	constexpr double LocalViewSide = 12000.0;
	constexpr double OverviewZoomLimit = 9.0;

	// Capture and HUD crop extents in world centimeters. +X points left and +Y points up.
	const FBox2d CaptureBounds(FVector2d(-34500.0, -54000.0), FVector2d(19500.0, 32000.0));
	const FVector2d LocalViewHalfUV = FVector2d(LocalViewSide * 0.5, LocalViewSide * 0.5) / CaptureBounds.GetSize();
	const FVector2d TextureCenter(0.5, 0.5);

	FVector2d WorldToMapUV(FVector2d Position)
	{
		return (CaptureBounds.Max - Position) / CaptureBounds.GetSize();
	}

	FVector2d ClampCenter(const FVector2d& Center, const FVector2d& HalfSize)
	{
		return FVector2d(FMath::Clamp(Center.X, HalfSize.X, 1.0 - HalfSize.X),
			FMath::Clamp(Center.Y, HalfSize.Y, 1.0 - HalfSize.Y));
	}

	void DrawArrow(FSlateWindowElementList& Elements, int32 Layer, const FSlateRenderTransform& Transform,
		const FVector2f& Center, const FVector2f& Forward, float Scale, FColor Color)
	{
		const FVector2f Right(-Forward.Y, Forward.X);
		const FVector2f Tip = Center + Forward * (7.0f * Scale);
		const FVector2f Tail = Center - Forward * (4.5f * Scale);
		const FVector2f Wing = Right * (5.0f * Scale);
		const FVector2f Notch = Center - Forward * (1.5f * Scale);

		TArray<FSlateVertex> Vertices;
		Vertices.Reserve(4);
		for (const FVector2f& Point : {Tip, Tail + Wing, Notch, Tail - Wing})
		{
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
				Transform, Point, FVector4f(0.0f, 0.0f, 1.0f, 1.0f), FVector2f::ZeroVector, Color));
		}
		static const TArray<SlateIndex> Indices = {0, 1, 2, 0, 2, 3};
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
	}
}

class SZBCityMinimap final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SZBCityMinimap) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		MapBrush.SetImageSize(FVector2f(DesiredSide, DesiredSide));
	}

	void Configure(APlayerController* Controller, UTexture2D* Texture, bool bInOverview)
	{
		PlayerController = Controller;
		MapBrush.SetResourceObject(Texture);
		if (bOverview != bInOverview)
		{
			bOverview = bInOverview;
			ResetOverview();
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	void ResetOverview()
	{
		OverviewCenter = TextureCenter;
		OverviewZoom = 1.0;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	void PanOverview(FVector2D ScreenDirection)
	{
		const double HalfSize = 0.5 / OverviewZoom;
		OverviewCenter = ClampCenter(OverviewCenter + ScreenDirection * (0.12 / OverviewZoom),
			FVector2d(HalfSize, HalfSize));
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	void ZoomOverview(double Steps)
	{
		OverviewZoom = FMath::Clamp(OverviewZoom * FMath::Pow(1.2, Steps), 1.0, OverviewZoomLimit);
		const double HalfSize = 0.5 / OverviewZoom;
		OverviewCenter = ClampCenter(OverviewCenter, FVector2d(HalfSize, HalfSize));
		Invalidate(EInvalidateWidgetReason::Paint);
	}

private:
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
	{
		return FVector2D(DesiredSide, DesiredSide);
	}

	virtual bool ComputeVolatility() const override
	{
		return true;
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f LocalSize = Geometry.GetLocalSize();
		if (!MapBrush.GetResourceObject() || LocalSize.X <= 0.0f || LocalSize.Y <= 0.0f)
		{
			return Layer;
		}

		const APlayerController* Controller = PlayerController.Get();
		const APawn* Pawn = Controller && Controller->IsLocalController() ? Controller->GetPawn() : nullptr;
		const FVector2d PlayerUV = Pawn ? WorldToMapUV(FVector2d(Pawn->GetActorLocation())) : TextureCenter;
		const double OverviewHalfUV = 0.5 / OverviewZoom;
		const FVector2d HalfSize = bOverview ? FVector2d(OverviewHalfUV, OverviewHalfUV) : LocalViewHalfUV;
		const FVector2d ViewCenter = bOverview ? OverviewCenter : ClampCenter(PlayerUV, HalfSize);
		const FBox2f View(FVector2f(ViewCenter - HalfSize), FVector2f(ViewCenter + HalfSize));
		MapBrush.SetUVRegion(View);

		const FVector2d CaptureSize = CaptureBounds.GetSize();
		const float Aspect = bOverview ? static_cast<float>(CaptureSize.X / CaptureSize.Y) : 1.0f;
		const float Width = FMath::Min(LocalSize.X, LocalSize.Y * Aspect);
		const FVector2f Size(Width, Width / Aspect);
		const FVector2f Offset = (LocalSize - Size) * 0.5f;
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Offset)),
			&MapBrush, ESlateDrawEffect::None, Style.GetColorAndOpacityTint());

		const FVector2f PlayerUVf(PlayerUV);
		if (!Pawn || (bOverview && !View.IsInsideOrOn(PlayerUVf)))
		{
			return Layer;
		}

		const FVector2f ViewUV = (PlayerUVf - View.Min) / View.GetSize();
		const float ArrowScale = FMath::Min(Width / DesiredSide, 1.0f);
		const float Margin = ArrowScale * 9.0f;
		const FVector2f Center = Offset + FVector2f(
			FMath::Clamp(ViewUV.X * Size.X, Margin, Size.X - Margin),
			FMath::Clamp(ViewUV.Y * Size.Y, Margin, Size.Y - Margin));

		const float Angle = FMath::DegreesToRadians(static_cast<float>(Controller->GetControlRotation().Yaw));
		const FVector2f Forward(-FMath::Cos(Angle), -FMath::Sin(Angle));
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		DrawArrow(Elements, Layer + 1, Transform, Center, Forward, ArrowScale * 1.2f, FColor(20, 36, 46));
		DrawArrow(Elements, Layer + 2, Transform, Center, Forward, ArrowScale, FColor(255, 231, 165));
		return Layer + 2;
	}

	TWeakObjectPtr<APlayerController> PlayerController;
	mutable FSlateBrush MapBrush;
	FVector2d OverviewCenter = TextureCenter;
	double OverviewZoom = 1.0;
	bool bOverview = false;
};

UZBCityMinimapWidget::UZBCityMinimapWidget()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UZBCityMinimapWidget::Configure(APlayerController* Controller, UTexture2D* Texture)
{
	bOverview = false;
	PlayerController = Controller;
	MapTexture = Texture;
	SynchronizeProperties();
}

void UZBCityMinimapWidget::ConfigureOverview(APlayerController* Controller, UTexture2D* Texture)
{
	bOverview = true;
	PlayerController = Controller;
	MapTexture = Texture;
	SynchronizeProperties();
}

void UZBCityMinimapWidget::ResetOverview()
{
	if (SlateMinimap && bOverview)
	{
		SlateMinimap->ResetOverview();
	}
}

void UZBCityMinimapWidget::PanOverview(FVector2D ScreenDirection)
{
	if (SlateMinimap && bOverview && FMath::IsFinite(ScreenDirection.X) && FMath::IsFinite(ScreenDirection.Y))
	{
		SlateMinimap->PanOverview(ScreenDirection);
	}
}

void UZBCityMinimapWidget::ZoomOverview(double Steps)
{
	if (SlateMinimap && bOverview && FMath::IsFinite(Steps))
	{
		SlateMinimap->ZoomOverview(Steps);
	}
}

void UZBCityMinimapWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (SlateMinimap)
	{
		APlayerController* Controller = PlayerController.IsValid() ? PlayerController.Get() : GetOwningPlayer();
		SlateMinimap->Configure(Controller, MapTexture, bOverview);
	}
}

TSharedRef<SWidget> UZBCityMinimapWidget::RebuildWidget()
{
	SlateMinimap = SNew(SZBCityMinimap);
	return SlateMinimap.ToSharedRef();
}

void UZBCityMinimapWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	SlateMinimap.Reset();
}
