#include "ZBGraphicSettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "ZBCityEnvironmentLightingSubsystem.h"

#define LOCTEXT_NAMESPACE "ZBGraphicSettings"

void UZBGraphicSettingsWidget::SetVisibility(ESlateVisibility InVisibility)
{
	if (bBrightnessPreviewPending && (InVisibility == ESlateVisibility::Hidden || InVisibility == ESlateVisibility::Collapsed))
	{
		CancelEnvironmentBrightness();
	}
	Super::SetVisibility(InVisibility);
}

void UZBGraphicSettingsWidget::NativeConstruct()
{
	BuildEnvironmentBrightnessRow();
	PendingBrightnessPercent = UZBCityEnvironmentLightingSubsystem::GetSavedBrightnessPercent();
	bBrightnessPreviewPending = false;
	UpdateEnvironmentBrightnessControl();
	Super::NativeConstruct();
	BindSettingsAction(TEXT("ApplyMasterButton"), GET_FUNCTION_NAME_CHECKED(UZBGraphicSettingsWidget, OnApplySettingsClicked));
	BindSettingsAction(TEXT("CancelMasterButton"), GET_FUNCTION_NAME_CHECKED(UZBGraphicSettingsWidget, OnCancelSettingsClicked));
}

void UZBGraphicSettingsWidget::NativeDestruct()
{
	if (bBrightnessPreviewPending)
	{
		// Keep the pending value alive for the remainder of an Apply click dispatch.
		if (UZBCityEnvironmentLightingSubsystem* Lighting = GetEnvironmentLighting())
		{
			Lighting->RestoreSavedBrightness();
		}
	}
	Super::NativeDestruct();
}

void UZBGraphicSettingsWidget::BuildEnvironmentBrightnessRow()
{
	if (!WidgetTree || EnvironmentBrightnessSlider)
	{
		return;
	}

	UVerticalBox* Options = Cast<UVerticalBox>(WidgetTree->FindWidget(TEXT("VerticalBox_1")));
	if (!Options)
	{
		return;
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ZBEnvironmentBrightnessRow"));
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
	const FText LabelText = LOCTEXT("EnvironmentBrightnessLabel", "环境暗部亮度");
	Label->SetText(LabelText);
	LabelBox->SetMinDesiredWidth(160.0f);
	LabelBox->AddChild(Label);
	Row->AddChildToHorizontalBox(LabelBox)->SetVerticalAlignment(VAlign_Center);

	EnvironmentBrightnessSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), TEXT("ZBEnvironmentBrightnessSlider"));
	EnvironmentBrightnessSlider->SetMinValue(0.0f);
	EnvironmentBrightnessSlider->SetMaxValue(100.0f);
	EnvironmentBrightnessSlider->SetStepSize(1.0f);
	EnvironmentBrightnessSlider->SetToolTipText(LOCTEXT("EnvironmentBrightnessHelp", "调整天空环境光强度，也会影响室外阴影区域。"));
	EnvironmentBrightnessSlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::SetEnvironmentBrightnessPercent);
	UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(EnvironmentBrightnessSlider);
	SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SliderSlot->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetMinDesiredWidth(55.0f);
	EnvironmentBrightnessValue = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ZBEnvironmentBrightnessValue"));
	EnvironmentBrightnessValue->SetJustification(ETextJustify::Center);
	ValueBox->AddChild(EnvironmentBrightnessValue);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);

	UButton* ResetButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ZBEnvironmentBrightnessReset"));
	UTextBlock* ResetLabel = WidgetTree->ConstructWidget<UTextBlock>();
	ResetLabel->SetText(LOCTEXT("EnvironmentBrightnessReset", "恢复默认"));
	ResetLabel->SetColorAndOpacity(FSlateColor(FLinearColor::Black));
	ResetButton->AddChild(ResetLabel);
	ResetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ResetEnvironmentBrightness);
	Row->AddChildToHorizontalBox(ResetButton)->SetVerticalAlignment(VAlign_Center);
	Options->AddChildToVerticalBox(Row)->SetPadding(FMargin(5.0f, 3.0f));

	// Keep the existing Apply and Cancel row inside the settings viewport after adding a row.
	if (UWidget* SettingsColumn = WidgetTree->FindWidget(TEXT("VerticalBox_0")))
	{
		SettingsColumn->SetRenderTranslation(SettingsColumn->GetRenderTransform().Translation + FVector2D(0.0, -28.0));
	}
}

void UZBGraphicSettingsWidget::BindSettingsAction(FName WidgetName, FName FunctionName)
{
	UWidget* Action = WidgetTree ? WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Action)
	{
		return;
	}

	const FMulticastDelegateProperty* Clicked = FindFProperty<FMulticastDelegateProperty>(Action->GetClass(), TEXT("OnClicked"));
	if (!Clicked || !Clicked->SignatureFunction || Clicked->SignatureFunction->NumParms != 1)
	{
		return;
	}
	TFieldIterator<FObjectPropertyBase> Parameters(Clicked->SignatureFunction);
	if (Parameters && Parameters->HasAnyPropertyFlags(CPF_Parm)
		&& Parameters->PropertyClass->IsChildOf(UUserWidget::StaticClass()))
	{
		FScriptDelegate Handler;
		Handler.BindUFunction(this, FunctionName);
		void* DelegateValue = Clicked->ContainerPtrToValuePtr<void>(Action);
		Clicked->RemoveDelegate(Handler, Action, DelegateValue);
		Clicked->AddDelegate(Handler, Action, DelegateValue);
	}
}

void UZBGraphicSettingsWidget::OnApplySettingsClicked(UUserWidget* ButtonWidget)
{
	ApplyEnvironmentBrightness();
}

void UZBGraphicSettingsWidget::OnCancelSettingsClicked(UUserWidget* ButtonWidget)
{
	CancelEnvironmentBrightness();
}

UZBCityEnvironmentLightingSubsystem* UZBGraphicSettingsWidget::GetEnvironmentLighting() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UZBCityEnvironmentLightingSubsystem>() : nullptr;
}

void UZBGraphicSettingsWidget::UpdateEnvironmentBrightnessControl()
{
	if (EnvironmentBrightnessSlider)
	{
		TGuardValue<bool> UpdatingControl(bUpdatingBrightnessControl, true);
		EnvironmentBrightnessSlider->SetValue(PendingBrightnessPercent);
		FNumberFormattingOptions PercentFormat;
		PercentFormat.SetMaximumFractionalDigits(0);
		EnvironmentBrightnessValue->SetText(FText::AsPercent(PendingBrightnessPercent / 100.0f, &PercentFormat));
	}
}

void UZBGraphicSettingsWidget::SetEnvironmentBrightnessPercent(float Percent)
{
	if (bUpdatingBrightnessControl || !FMath::IsFinite(Percent))
	{
		return;
	}
	PendingBrightnessPercent = FMath::Clamp(Percent, 0.0f, 100.0f);
	bBrightnessPreviewPending = true;
	UpdateEnvironmentBrightnessControl();
	if (UZBCityEnvironmentLightingSubsystem* Lighting = GetEnvironmentLighting())
	{
		Lighting->PreviewBrightnessPercent(PendingBrightnessPercent);
	}
}

float UZBGraphicSettingsWidget::GetEnvironmentBrightnessPercent() const
{
	return PendingBrightnessPercent;
}

void UZBGraphicSettingsWidget::ApplyEnvironmentBrightness()
{
	if (bBrightnessPreviewPending)
	{
		UZBCityEnvironmentLightingSubsystem::SaveBrightnessPercent(PendingBrightnessPercent);
		bBrightnessPreviewPending = false;
		if (UZBCityEnvironmentLightingSubsystem* Lighting = GetEnvironmentLighting())
		{
			Lighting->RestoreSavedBrightness();
		}
	}
}

void UZBGraphicSettingsWidget::CancelEnvironmentBrightness()
{
	PendingBrightnessPercent = UZBCityEnvironmentLightingSubsystem::GetSavedBrightnessPercent();
	bBrightnessPreviewPending = false;
	UpdateEnvironmentBrightnessControl();
	if (UZBCityEnvironmentLightingSubsystem* Lighting = GetEnvironmentLighting())
	{
		Lighting->RestoreSavedBrightness();
	}
}

void UZBGraphicSettingsWidget::ResetEnvironmentBrightness()
{
	SetEnvironmentBrightnessPercent(UZBCityEnvironmentLightingSubsystem::GetDefaultBrightnessPercent());
}

#undef LOCTEXT_NAMESPACE
