#include "ZBCityHudLocalization.h"

#include "ZBCityMinimapWidget.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/TextBlock.h"
#include "EnhancedInputComponent.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Misc/App.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "ZBCityHUD"

namespace
{
	const TCHAR* CityPackage = TEXT("/Game/ZB/Maps/Raids/City/L_ZB_City");
	const TCHAR* CityHUDPackage = TEXT("/Game/ZB/UI/HUD/WBP_ZB_CityHUD");
	constexpr double RefreshInterval = 0.15;

	UObject* ReadObject(UObject* Object, FName PropertyName)
	{
		const FObjectPropertyBase* Property = Object
			? FindFProperty<FObjectPropertyBase>(Object->GetClass(), PropertyName) : nullptr;
		return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
	}

	UZBCityMinimapWidget* InstallMapImage(UUserWidget& Page, FName ImageName, FName NativeName,
		APlayerController& Controller, UTexture2D* Texture, bool bOverview)
	{
		if (UZBCityMinimapWidget* Existing = Cast<UZBCityMinimapWidget>(Page.GetWidgetFromName(NativeName)))
		{
			return Existing;
		}
		UImage* Original = Cast<UImage>(Page.GetWidgetFromName(ImageName));
		UOverlay* Overlay = Original ? Cast<UOverlay>(Original->GetParent()) : nullptr;
		const UOverlaySlot* OriginalSlot = Overlay ? Cast<UOverlaySlot>(Original->Slot) : nullptr;
		if (!OriginalSlot || !Page.WidgetTree)
		{
			return nullptr;
		}

		UZBCityMinimapWidget* Native = Page.WidgetTree->ConstructWidget<UZBCityMinimapWidget>(
			UZBCityMinimapWidget::StaticClass(), NativeName);
		if (bOverview)
		{
			Native->ConfigureOverview(&Controller, Texture);
		}
		else
		{
			Native->Configure(&Controller, Texture);
		}
		UOverlaySlot* Slot = Overlay->AddChildToOverlay(Native);
		if (!Slot)
		{
			return nullptr;
		}
		Slot->SetPadding(OriginalSlot->GetPadding());
		Slot->SetHorizontalAlignment(bOverview ? HAlign_Fill : OriginalSlot->GetHorizontalAlignment());
		Slot->SetVerticalAlignment(bOverview ? VAlign_Fill : OriginalSlot->GetVerticalAlignment());
		// The original image still provides the ET21 slot's layout and Blueprint bindings.
		Original->SetRenderOpacity(0.0f);
		return Native;
	}

	FText TranslateHudLabel(const FText& Text)
	{
		static const TMap<FString, FText> Labels = {
			{ TEXT("Player Inventory"), LOCTEXT("PlayerInventory", "背包") },
			{ TEXT("Player Equipment"), LOCTEXT("PlayerEquipment", "装备") },
			{ TEXT("Container"), LOCTEXT("Container", "容器") },
			{ TEXT("Stats"), LOCTEXT("Stats", "属性") },
			{ TEXT("Characteristics"), LOCTEXT("Characteristics", "基础属性") },
			{ TEXT("Character Information"), LOCTEXT("CharacterInformation", "角色信息") },
			{ TEXT("Character Attributes"), LOCTEXT("CharacterAttributes", "战斗属性") },
			{ TEXT("Character Level"), LOCTEXT("CharacterLevel", "等级") },
			{ TEXT("Experience"), LOCTEXT("Experience", "经验") },
			{ TEXT("Skill Points"), LOCTEXT("SkillPoints", "技能点") },
			{ TEXT("Health"), LOCTEXT("Health", "生命") },
			{ TEXT("Energy"), LOCTEXT("Energy", "体力") },
			{ TEXT("Hunger"), LOCTEXT("Hunger", "饥饿") },
			{ TEXT("Thirst"), LOCTEXT("Thirst", "口渴") },
			{ TEXT("Strength"), LOCTEXT("Strength", "力量") },
			{ TEXT("Agility"), LOCTEXT("Agility", "敏捷") },
			{ TEXT("Stamina"), LOCTEXT("Stamina", "耐力") },
			{ TEXT("Intelligence"), LOCTEXT("Intelligence", "智力") },
			{ TEXT("Luck"), LOCTEXT("Luck", "运气") },
			{ TEXT("Max Weight"), LOCTEXT("MaxWeight", "负重上限") },
			{ TEXT("Max Health"), LOCTEXT("MaxHealth", "生命上限") },
			{ TEXT("Max Energy"), LOCTEXT("MaxEnergy", "体力上限") },
			{ TEXT("Health Regen"), LOCTEXT("HealthRegen", "生命恢复") },
			{ TEXT("Energy Regen"), LOCTEXT("EnergyRegen", "体力恢复") },
			{ TEXT("Base Armor"), LOCTEXT("BaseArmor", "基础护甲") },
			{ TEXT("Base Damage"), LOCTEXT("BaseDamage", "基础伤害") },
			{ TEXT("Melee Damage"), LOCTEXT("MeleeDamage", "近战伤害") },
			{ TEXT("Melee Damage %"), LOCTEXT("MeleeDamagePercent", "近战伤害加成") },
			{ TEXT("Ranged Damage"), LOCTEXT("RangedDamage", "远程伤害") },
			{ TEXT("Ranged Damage %"), LOCTEXT("RangedDamagePercent", "远程伤害加成") },
			{ TEXT("Explosive Damage"), LOCTEXT("ExplosiveDamage", "爆炸伤害") },
			{ TEXT("Explosive Damage %"), LOCTEXT("ExplosiveDamagePercent", "爆炸伤害加成") },
			{ TEXT("Critical Chance"), LOCTEXT("CriticalChance", "暴击率") },
			{ TEXT("Critical Damage"), LOCTEXT("CriticalDamage", "暴击伤害") },
			{ TEXT("Skills"), LOCTEXT("Skills", "技能") },
			{ TEXT("Character Skills"), LOCTEXT("CharacterSkills", "角色技能") },
			{ TEXT("Skill information"), LOCTEXT("SkillInformation", "技能详情") },
			{ TEXT("Skill is learned"), LOCTEXT("SkillLearned", "已学习") },
			{ TEXT("Conditions must be met"), LOCTEXT("SkillConditions", "未满足条件") },
			{ TEXT("Crafting"), LOCTEXT("Crafting", "制作") },
			{ TEXT("Crafting Recipe"), LOCTEXT("CraftingRecipe", "制作配方") },
			{ TEXT("Required Items"), LOCTEXT("RequiredItems", "所需材料") },
			{ TEXT("Global Map"), LOCTEXT("GlobalMap", "地图") },
			{ TEXT("Legend"), LOCTEXT("MapLegend", "图例") },
			{ TEXT("Vendor"), LOCTEXT("MapVendor", "商人") },
			{ TEXT("Journal"), LOCTEXT("Journal", "日志") },
			{ TEXT("Active Quests"), LOCTEXT("ActiveQuests", "进行中") },
			{ TEXT("Completed Quests"), LOCTEXT("CompletedQuests", "已完成") },
			{ TEXT("Failed Quests"), LOCTEXT("FailedQuests", "已失败") },
			{ TEXT("Information"), LOCTEXT("Information", "情报") },
			{ TEXT("Items to use"), LOCTEXT("ItemsToUse", "快捷使用") },
			{ TEXT("No available items"), LOCTEXT("NoAvailableItems", "没有可用物品") },
			{ TEXT("Equip"), LOCTEXT("Equip", "装备") },
			{ TEXT("Unequip"), LOCTEXT("Unequip", "卸下") },
			{ TEXT("Use"), LOCTEXT("Use", "使用") },
			{ TEXT("Drop"), LOCTEXT("Drop", "丢弃") },
			{ TEXT("Unload"), LOCTEXT("Unload", "卸弹") },
			{ TEXT("Take"), LOCTEXT("Take", "取出") },
			{ TEXT("Store"), LOCTEXT("Store", "放入") },
			{ TEXT("Buy"), LOCTEXT("Buy", "购买") },
			{ TEXT("Sell"), LOCTEXT("Sell", "出售") },
		};

		const FString Label = Text.ToString().TrimStartAndEnd();
		if (const FText* Exact = Labels.Find(Label))
		{
			return *Exact;
		}

		struct FLabelFormat
		{
			FStringView Prefix;
			FStringView Suffix;
			FText Format;
		};
		static const FLabelFormat Formats[] = {
			{ TEXTVIEW("Weight: "), TEXTVIEW(""), LOCTEXT("CurrentWeight", "负重 {0}") },
			{ TEXTVIEW("Required character level "), TEXTVIEW(""), LOCTEXT("RequiredLevel", "需要等级 {0}") },
			{ TEXTVIEW("Required "), TEXTVIEW(" skill points."), LOCTEXT("RequiredSkillPoints", "需要 {0} 技能点") },
			{ TEXTVIEW("Required "), TEXTVIEW(" skill point"), LOCTEXT("RequiredSingleSkillPoint", "需要 {0} 技能点") },
			{ TEXTVIEW("Hold ["), TEXTVIEW("] to learn"), LOCTEXT("HoldToLearn", "按住 [{0}] 学习") },
			{ TEXTVIEW("Hold ["), TEXTVIEW("] to craft"), LOCTEXT("HoldToCraft", "按住 [{0}] 制作") },
			{ TEXTVIEW("Crafting time: "), TEXTVIEW(""), LOCTEXT("CraftingTime", "制作耗时 {0}") },
		};

		const FStringView LabelView(Label);
		for (const FLabelFormat& Entry : Formats)
		{
			const int32 ValueLength = Label.Len() - Entry.Prefix.Len() - Entry.Suffix.Len();
			if (ValueLength > 0 && LabelView.StartsWith(Entry.Prefix) && LabelView.EndsWith(Entry.Suffix))
			{
				return FText::Format(Entry.Format, FText::AsCultureInvariant(LabelView.Mid(Entry.Prefix.Len(), ValueLength)));
			}
		}
		return FText::GetEmpty();
	}
}

bool UZBCityHudLocalization::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld()
		&& UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == CityPackage;
}

void UZBCityHudLocalization::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	ChineseFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	CityMapTexture = LoadObject<UTexture2D>(nullptr,
		TEXT("/Game/ZB/UI/Maps/Textures/T_ZB_City_Native_Orthographic.T_ZB_City_Native_Orthographic"));
	MapNavigationAction = LoadObject<UInputAction>(nullptr,
		TEXT("/Game/EasyTopDown/Blueprints/Systems/InputsSystem/InputActions/IA_Map_Navigation.IA_Map_Navigation"));
	MapZoomAction = LoadObject<UInputAction>(nullptr,
		TEXT("/Game/EasyTopDown/Blueprints/Systems/InputsSystem/InputActions/IA_Map_Zoom.IA_Map_Zoom"));
	if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
	{
		WidgetAdded = Viewport->OnWidgetAdded.AddUObject(this, &UZBCityHudLocalization::TrackViewportWidget);
		WidgetRemoved = Viewport->OnWidgetRemoved.AddUObject(this, &UZBCityHudLocalization::RemoveViewportWidget);
	}

	TArray<UUserWidget*> ExistingWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&InWorld, ExistingWidgets, UUserWidget::StaticClass(), true);
	for (UUserWidget* Widget : ExistingWidgets)
	{
		TrackViewportWidget(Widget, nullptr);
	}
}

void UZBCityHudLocalization::OnWorldEndPlay(UWorld& InWorld)
{
	StopTracking();
	Super::OnWorldEndPlay(InWorld);
}

void UZBCityHudLocalization::Deinitialize()
{
	StopTracking();
	Super::Deinitialize();
}

void UZBCityHudLocalization::TrackViewportWidget(UWidget* Widget, ULocalPlayer*)
{
	UUserWidget* UserWidget = Cast<UUserWidget>(Widget);
	if (!UserWidget || UserWidget->GetWorld() != GetWorld())
	{
		return;
	}
	const FString Package = UserWidget->GetClass()->GetOutermost()->GetName();
	if (Package.StartsWith(TEXT("/Game/ZB/UI/")) || Package.StartsWith(TEXT("/Game/EasyTopDown/Blueprints/Game/Widgets/")))
	{
		ViewportWidgets.Add(UserWidget);
		NextRefresh = 0.0;
	}
}

void UZBCityHudLocalization::RemoveViewportWidget(UWidget* Widget)
{
	if (UUserWidget* UserWidget = Cast<UUserWidget>(Widget))
	{
		ViewportWidgets.Remove(UserWidget);
	}
}

void UZBCityHudLocalization::StopTracking()
{
	if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
	{
		Viewport->OnWidgetAdded.Remove(WidgetAdded);
		Viewport->OnWidgetRemoved.Remove(WidgetRemoved);
	}
	WidgetAdded.Reset();
	WidgetRemoved.Reset();
	ViewportWidgets.Reset();
	UnbindMapInput();
	OverviewWidget.Reset();
	MapManager.Reset();
	bOverviewWasOpen = false;
}

void UZBCityHudLocalization::InstallCityMaps(UUserWidget& Widget)
{
	if (!CityMapTexture || Widget.GetClass()->GetOutermost()->GetName() != CityHUDPackage)
	{
		return;
	}

	APlayerController* Controller = Widget.GetOwningPlayer();
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}

	UZBCityMinimapWidget* SmallMap = nullptr;
	if (UUserWidget* Minimap = Cast<UUserWidget>(Widget.GetWidgetFromName(TEXT("MinimapWidget"))))
	{
		SmallMap = InstallMapImage(*Minimap, TEXT("MinimapImage"), TEXT("ZB_NativeCityMinimap"),
			*Controller, CityMapTexture, false);
	}

	if (UUserWidget* MapPage = Cast<UUserWidget>(Widget.GetWidgetFromName(TEXT("MapWidget"))))
	{
		OverviewWidget = InstallMapImage(*MapPage, TEXT("MapImage"), TEXT("ZB_NativeCityOverview"),
			*Controller, CityMapTexture, true);
	}
	MapManager = ReadObject(Controller, TEXT("MapManager"));
	if (OverviewWidget.IsValid())
	{
		BindMapInput(Widget);
	}
	if (SmallMap && OverviewWidget.IsValid())
	{
		// The render actor still provides ET21's map session state and legend. Its target is no longer displayed.
		UObject* RenderActor = ReadObject(MapManager.Get(), TEXT("MapRenderActor"));
		if (USceneCaptureComponent2D* Capture = Cast<USceneCaptureComponent2D>(ReadObject(RenderActor, TEXT("MapSceneCapture"))))
		{
			Capture->bCaptureEveryFrame = false;
			Capture->bCaptureOnMovement = false;
		}
	}
}

void UZBCityHudLocalization::BindMapInput(UUserWidget& Widget)
{
	APlayerController* Controller = Widget.GetOwningPlayer();
	UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	if (!Input || Input == MapInput.Get() || !MapNavigationAction || !MapZoomAction)
	{
		return;
	}
	UnbindMapInput();
	MapInput = Input;
	MapInputHandles.Add(Input->BindAction(MapNavigationAction, ETriggerEvent::Triggered,
		this, &UZBCityHudLocalization::PanMap).GetHandle());
	MapInputHandles.Add(Input->BindAction(MapZoomAction, ETriggerEvent::Triggered,
		this, &UZBCityHudLocalization::ZoomMap).GetHandle());
}

void UZBCityHudLocalization::UnbindMapInput()
{
	if (UEnhancedInputComponent* Input = MapInput.Get())
	{
		for (const uint32 Handle : MapInputHandles)
		{
			Input->RemoveBindingByHandle(Handle);
		}
	}
	MapInputHandles.Reset();
	MapInput.Reset();
}

bool UZBCityHudLocalization::UpdateOverviewState()
{
	UObject* Manager = MapManager.Get();
	UZBCityMinimapWidget* Map = OverviewWidget.Get();
	const FBoolProperty* IsOpen = Manager ? FindFProperty<FBoolProperty>(Manager->GetClass(), TEXT("MapIsOpened")) : nullptr;
	const bool bOpen = Map && IsOpen && IsOpen->GetPropertyValue_InContainer(Manager);
	if (bOpen && !bOverviewWasOpen)
	{
		Map->ResetOverview();
	}
	bOverviewWasOpen = bOpen;
	return bOpen;
}

void UZBCityHudLocalization::PanMap(const FInputActionValue& Value)
{
	if (UpdateOverviewState())
	{
		const FVector2D Direction = Value.Get<FVector2D>();
		const double FrameScale = FMath::Min(FApp::GetDeltaTime(), 0.05) * 5.0;
		// ET21's navigation uses positive X for up and positive Y for right.
		OverviewWidget->PanOverview(FVector2D(Direction.Y, -Direction.X) * FrameScale);
	}
}

void UZBCityHudLocalization::ZoomMap(const FInputActionValue& Value)
{
	if (UpdateOverviewState())
	{
		OverviewWidget->ZoomOverview(Value.Get<float>());
	}
}

void UZBCityHudLocalization::LocalizeWidget(UUserWidget& Widget) const
{
	if (!Widget.WidgetTree || !Widget.IsVisible())
	{
		return;
	}

	Widget.WidgetTree->ForEachWidgetAndDescendants([this](UWidget* Child)
	{
		UTextBlock* Text = Cast<UTextBlock>(Child);
		if (!Text || Text->TextDelegate.IsBound())
		{
			return;
		}
		const FText Chinese = TranslateHudLabel(Text->GetText());
		if (!Chinese.IsEmpty())
		{
			if (ChineseFont)
			{
				FSlateFontInfo Font = Text->GetFont();
				Font.FontObject = ChineseFont;
				Font.TypefaceFontName = FName(TEXT("Regular"));
				Text->SetFont(Font);
			}
			Text->SetText(Chinese);
		}
	});
}

void UZBCityHudLocalization::Tick(float DeltaTime)
{
	UpdateOverviewState();
	const double Now = FPlatformTime::Seconds();
	if (ViewportWidgets.IsEmpty() || Now < NextRefresh)
	{
		return;
	}
	NextRefresh = Now + RefreshInterval;

	// ET21 can rebuild its widgets and number formats when a panel opens or its contents change.
	for (const TWeakObjectPtr<UUserWidget>& Entry : ViewportWidgets.Array())
	{
		if (UUserWidget* Widget = Entry.Get(); Widget && Widget->IsInViewport())
		{
			InstallCityMaps(*Widget);
			LocalizeWidget(*Widget);
		}
		else
		{
			ViewportWidgets.Remove(Entry);
		}
	}
}

TStatId UZBCityHudLocalization::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UZBCityHudLocalization, STATGROUP_Tickables);
}

#undef LOCTEXT_NAMESPACE
