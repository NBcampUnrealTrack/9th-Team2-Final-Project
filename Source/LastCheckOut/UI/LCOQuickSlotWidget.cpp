#include "UI/LCOQuickSlotWidget.h"

#include "UI/LCOQuickSlotEntryWidget.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Item/ItemData.h"
#include "Inventory/InventoryComponent.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace LCOWheelPaint
{
	// 채운 도넛 조각 (R0 = 0이면 부채꼴 / 원). 굵은 선은 가장자리가 흐려져서 삼각형으로 직접 채움
	static void FillAnnulus(FPaintContext& Context, const FVector2D& Center, float R0, float R1, float StartDeg, float EndDeg, const FLinearColor& Color)
	{
		if (R1 <= R0 || EndDeg <= StartDeg || Color.A <= 0.f || !FSlateApplication::IsInitialized())
		{
			return;
		}

		const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
		FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
		if (!Brush || !Renderer)
		{
			return;
		}

		const FSlateResourceHandle Handle = Renderer->GetResourceHandle(*Brush);
		const FSlateRenderTransform& Transform = Context.AllottedGeometry.GetAccumulatedRenderTransform();

		FLinearColor Tinted = Color;
		Tinted.A *= Context.WidgetStyle.GetColorAndOpacityTint().A;
		const FColor VertexColor = Tinted.ToFColor(true);

		const float Span = EndDeg - StartDeg;
		const int32 NumSegments = FMath::Clamp(FMath::CeilToInt(Span / 2.f), 2, 180);

		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indices;
		Verts.Reserve((NumSegments + 1) * 2);
		Indices.Reserve(NumSegments * 6);

		for (int32 i = 0; i <= NumSegments; ++i)
		{
			const float Rad = FMath::DegreesToRadians(StartDeg + Span * i / NumSegments);
			const FVector2D Dir(FMath::Sin(Rad), -FMath::Cos(Rad));
			const FVector2D Inner = Center + Dir * R0;
			const FVector2D Outer = Center + Dir * R1;
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Inner.X, Inner.Y), FVector2f(0.f, 0.f), VertexColor));
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Outer.X, Outer.Y), FVector2f(1.f, 1.f), VertexColor));
		}

		for (int32 i = 0; i < NumSegments; ++i)
		{
			const SlateIndex Base = static_cast<SlateIndex>(i * 2);
			Indices.Add(Base);
			Indices.Add(Base + 1);
			Indices.Add(Base + 2);
			Indices.Add(Base + 1);
			Indices.Add(Base + 3);
			Indices.Add(Base + 2);
		}

		++Context.MaxLayer;
		FSlateDrawElement::MakeCustomVerts(Context.OutDrawElements, Context.MaxLayer, Handle, Verts, Indices, nullptr, 0, 0);
	}

	// 채운 삼각형 (선택 방향 화살표)
	static void FillTriangle(FPaintContext& Context, const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color)
	{
		if (Color.A <= 0.f || !FSlateApplication::IsInitialized())
		{
			return;
		}

		const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
		FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
		if (!Brush || !Renderer)
		{
			return;
		}

		FLinearColor Tinted = Color;
		Tinted.A *= Context.WidgetStyle.GetColorAndOpacityTint().A;
		const FColor VertexColor = Tinted.ToFColor(true);
		const FSlateRenderTransform& Transform = Context.AllottedGeometry.GetAccumulatedRenderTransform();

		TArray<FSlateVertex> Verts;
		Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(A.X, A.Y), FVector2f(0.f, 0.f), VertexColor));
		Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(B.X, B.Y), FVector2f(0.f, 0.f), VertexColor));
		Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(C.X, C.Y), FVector2f(0.f, 0.f), VertexColor));
		TArray<SlateIndex> Indices = { 0, 1, 2 };

		++Context.MaxLayer;
		FSlateDrawElement::MakeCustomVerts(Context.OutDrawElements, Context.MaxLayer, Renderer->GetResourceHandle(*Brush), Verts, Indices, nullptr, 0, 0);
	}
}

void ULCOQuickSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindLocalizationEvents();
	LayoutWheelEntries();
	UpdateCenterTexts();
}

void ULCOQuickSlotWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	Super::NativeDestruct();
}

ULCOQuickSlotEntryWidget* ULCOQuickSlotWidget::GetSlotEntry(int32 SlotIndex) const
{
	switch (SlotIndex)
	{
	case 0: return Slot_1;
	case 1: return Slot_2;
	case 2: return Slot_3;
	case 3: return Slot_4;
	case 4: return Slot_5;
	default: return nullptr;
	}
}

ULCOQuickSlotEntryWidget* ULCOQuickSlotWidget::GetWheelEntry(int32 WheelIndex) const
{
	if (WheelIndex == ULCOQuickSlotComponent::WheelBareHandIndex)
	{
		return Slot_BareHand;
	}

	if (WheelIndex == ULCOQuickSlotComponent::WheelCameraIndex)
	{
		return Slot_Camera;
	}

	if (WheelIndex == ULCOQuickSlotComponent::WheelFlashlightIndex)
	{
		return Slot_Flashlight;
	}

	return GetSlotEntry(ULCOQuickSlotComponent::WheelToSlotIndex(WheelIndex));
}

void ULCOQuickSlotWidget::LayoutWheelEntries()
{
	UpdateEntryTransforms();
}

void ULCOQuickSlotWidget::UpdateEntryTransforms()
{
	// 위쪽 0도, 시계 방향 → 화면 좌표 (X 오른쪽, Y 아래)
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		ULCOQuickSlotEntryWidget* Entry = GetWheelEntry(i);
		if (!Entry)
		{
			continue;
		}

		const float AngleRad = FMath::DegreesToRadians(ULCOQuickSlotComponent::GetWheelEntryAngle(i));
		FWidgetTransform Transform;
		Transform.Translation = FVector2D(FMath::Sin(AngleRad), -FMath::Cos(AngleRad)) * EntryRadius;
		const float Scale = (i == SelectedIndex) ? SelectedEntryScale : 1.f;
		Transform.Scale = FVector2D(Scale, Scale);
		Entry->SetRenderTransform(Transform);
	}
}

void ULCOQuickSlotWidget::RefreshSlots(ULCOQuickSlotComponent* QuickSlot)
{
	if (!QuickSlot)
	{
		CachedQuickSlot.Reset();
		return;
	}

	CachedQuickSlot = QuickSlot;

	EntryDescriptions.Init(FText::GetEmpty(), ULCOQuickSlotComponent::NumWheelEntries);

	// 소비 아이템 5칸
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumSlots; ++i)
	{
		const FName ItemID = QuickSlot->GetSlotItem(i);
		const FItemData* Data = QuickSlot->GetSlotItemData(i);
		const int32 Count = QuickSlot->GetSlotItemCount(i);

		const FText Name = ResolveItemName(ItemID, Data ? Data->ItemName : FText::GetEmpty());
		EntryDescriptions[ULCOQuickSlotComponent::WheelConsumableStart + i] =
			ResolveItemDesc(ItemID, Data ? Data->Description : FText::GetEmpty());

		if (ULCOQuickSlotEntryWidget* Entry = GetSlotEntry(i))
		{
			Entry->SetSlotData(i, ItemID, Data ? Data->Icon.Get() : nullptr, Name, Count);
			Entry->SetLightMode(false, false, FText::GetEmpty(), FText::GetEmpty());
		}
	}

	// 고정 칸 (카메라 / 손전등)
	RefreshWheelOnlyEntries(QuickSlot);

	UpdateEntryTransforms();
	UpdateCenterTexts();
	UpdateRingState();
}

void ULCOQuickSlotWidget::RefreshWheelOnlyEntries(ULCOQuickSlotComponent* QuickSlot)
{
	const UInventoryComponent* Inventory = QuickSlot->GetInventory();

	// 맨손 (아이콘 없이 글자만)
	if (Slot_BareHand)
	{
		const FText Name = GetUIText(BareHandTextKey);
		Slot_BareHand->SetSlotData(INDEX_NONE, TEXT("BareHand"), nullptr, Name, 1);
		Slot_BareHand->SetLightMode(false, false, FText::GetEmpty(), FText::GetEmpty());
		Slot_BareHand->SetLabel(Name);
		EntryDescriptions[ULCOQuickSlotComponent::WheelBareHandIndex] = GetUIText(BareHandDescTextKey);
	}

	// 카메라 (인벤토리에는 없음 - 아이콘 / 이름만 DT_ItemData에서)
	if (Slot_Camera)
	{
		const FName CameraID = QuickSlot->GetCameraItemID();
		const FItemData* Data = Inventory ? Inventory->GetItemData(CameraID) : nullptr;

		FText Name = ResolveItemName(CameraID, Data ? Data->ItemName : FText::GetEmpty());
		if (Name.IsEmpty())
		{
			Name = GetUIText(CameraNameTextKey);
		}

		Slot_Camera->SetSlotData(INDEX_NONE, CameraID, Data ? Data->Icon.Get() : nullptr, Name, QuickSlot->IsCameraBlocked() ? 0 : 1);
		Slot_Camera->SetLightMode(false, false, FText::GetEmpty(), FText::GetEmpty());
		Slot_Camera->SetLabel(FText::GetEmpty());
		EntryDescriptions[ULCOQuickSlotComponent::WheelCameraIndex] = ResolveItemDesc(CameraID, Data ? Data->Description : FText::GetEmpty());
	}

	// 손전등 (마우스 휠로 고른 모드의 아이콘 / 이름)
	const bool bHasFlashlight = QuickSlot->HasFlashlight();
	const bool bHasUV = QuickSlot->HasUVLight();
	bHasBothLights = bHasFlashlight && bHasUV;

	if (Slot_Flashlight)
	{
		const bool bUVMode = bHasUV && (QuickSlot->IsUVModeSelected() || !bHasFlashlight);
		const FName LightID = (bHasFlashlight || bHasUV)
			? (bUVMode ? QuickSlot->GetUVLightItemID() : QuickSlot->GetFlashlightItemID())
			: NAME_None;
		const FItemData* Data = (Inventory && !LightID.IsNone()) ? Inventory->GetItemData(LightID) : nullptr;

		const FText Name = ResolveItemName(LightID, Data ? Data->ItemName : FText::GetEmpty());
		Slot_Flashlight->SetSlotData(INDEX_NONE, LightID, Data ? Data->Icon.Get() : nullptr, Name, LightID.IsNone() ? 0 : 1);
		// 둘 다 있으면 아이콘 대신 "일반 / UV" (고른 쪽이 밝게)
		Slot_Flashlight->SetLightMode(bHasBothLights, bUVMode, GetUIText(LightNormalTextKey), GetUIText(LightUVTextKey));
		Slot_Flashlight->SetLabel(FText::GetEmpty());
		EntryDescriptions[ULCOQuickSlotComponent::WheelFlashlightIndex] = ResolveItemDesc(LightID, Data ? Data->Description : FText::GetEmpty());
	}
}

void ULCOQuickSlotWidget::SetSelectedIndex(int32 NewIndex)
{
	SelectedIndex = NewIndex;

	// 휠에서는 원판(WheelRing)이 선택을 표시하고 칸은 확대만
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		if (ULCOQuickSlotEntryWidget* Entry = GetWheelEntry(i))
		{
			Entry->SetHighlighted(i == SelectedIndex);
		}
	}

	UpdateEntryTransforms();
	UpdateCenterTexts();
	UpdateRingState();
	OnSelectedIndexChanged(SelectedIndex);
}

void ULCOQuickSlotWidget::UpdateRingState()
{
	if (!WheelRing)
	{
		return;
	}

	TArray<bool> HasItem;
	HasItem.Init(false, ULCOQuickSlotComponent::NumWheelEntries);
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		const ULCOQuickSlotEntryWidget* Entry = GetWheelEntry(i);
		HasItem[i] = Entry && !Entry->GetItemID().IsNone();
	}

	const ULCOQuickSlotComponent* QuickSlot = CachedQuickSlot.Get();
	WheelRing->SetWheelState(SelectedIndex, HasItem, QuickSlot && QuickSlot->IsCameraEquipped(), EntryRadius);
}

void ULCOQuickSlotWidget::UpdateCenterTexts()
{
	const ULCOQuickSlotEntryWidget* Entry = GetWheelEntry(SelectedIndex);
	const bool bHasSelection = Entry && !Entry->GetItemID().IsNone();

	if (Txt_SelectedName)
	{
		const FText Name = bHasSelection ? Entry->GetItemName() : FText::GetEmpty();
		Txt_SelectedName->SetText(Name);
		Txt_SelectedName->SetVisibility(Name.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (Txt_SelectedDesc)
	{
		const FText Desc = (bHasSelection && EntryDescriptions.IsValidIndex(SelectedIndex)) ? EntryDescriptions[SelectedIndex] : FText::GetEmpty();
		Txt_SelectedDesc->SetText(Desc);
		Txt_SelectedDesc->SetVisibility(Desc.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (Txt_Guide)
	{
		// 아무것도 안 골랐으면 "마우스로 방향 선택", 손전등 칸 + UV 라이트 보유면 마우스 휠 안내, 아니면 "Q를 떼면 사용"
		const bool bLightGuide = bHasBothLights && SelectedIndex == ULCOQuickSlotComponent::WheelFlashlightIndex;
		FName GuideKey = (SelectedIndex == INDEX_NONE) ? GuideSelectTextKey : (bLightGuide ? GuideUVTextKey : GuideReleaseTextKey);
		if (const ULCOQuickSlotComponent* QuickSlot = CachedQuickSlot.Get(); QuickSlot && QuickSlot->IsUsingGamepadWheel())
		{
			GuideKey = (SelectedIndex == INDEX_NONE) ? TEXT("QUICKSLOT_PAD_SELECT") : TEXT("QUICKSLOT_PAD_RELEASE");
		}
		FText Guide = GetUIText(GuideKey);
		if (GuideKey == TEXT("QUICKSLOT_PAD_RELEASE"))
		{
			const FKey WheelKey = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("QuickSlot"));
			Guide = FText::Format(Guide, ULCOGameSettingsSubsystem::GetGamepadButtonLabel(WheelKey));
		}
		Txt_Guide->SetText(Guide);
	}
}

FText ULCOQuickSlotWidget::GetUIText(FName Key) const
{
	if (Key.IsNone())
	{
		return FText::GetEmpty();
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	return Localization ? Localization->GetUIText(Key) : FText::FromName(Key);
}

FText ULCOQuickSlotWidget::ResolveItemName(FName ItemID, const FText& FallbackName) const
{
	if (!ItemID.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		if (Localization)
		{
			const FText LocalizedName = Localization->GetItemText(ItemID);
			if (!LocalizedName.IsEmpty())
			{
				return LocalizedName;
			}
		}
	}

	return FallbackName;
}

FText ULCOQuickSlotWidget::ResolveItemDesc(FName ItemID, const FText& FallbackDesc) const
{
	if (!ItemID.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		if (Localization)
		{
			// Items.csv <ID>_DESC
			const FText LocalizedDesc = Localization->GetItemText(FName(*(ItemID.ToString() + TEXT("_DESC"))));
			if (!LocalizedDesc.IsEmpty())
			{
				return LocalizedDesc;
			}
		}
	}

	return FallbackDesc;
}

void ULCOQuickSlotWidget::HandleLanguageChanged(FName NewLanguage)
{
	if (ULCOQuickSlotComponent* QuickSlot = CachedQuickSlot.Get())
	{
		RefreshSlots(QuickSlot);
		return;
	}

	UpdateCenterTexts();
}

void ULCOQuickSlotWidget::BindLocalizationEvents()
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOQuickSlotWidget::UnbindLocalizationEvents()
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOQuickSlotWidget::ShowQuickSlot_Implementation()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOQuickSlotWidget::HideQuickSlot_Implementation()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

// ======================================================================
// 휠 원판
// ======================================================================

void ULCOQuickSlotWheelRing::SetWheelState(int32 InSelectedIndex, const TArray<bool>& InHasItem, bool bInCameraActive, float InEntryRadius)
{
	SelectedIndex = InSelectedIndex;
	HasItem = InHasItem;
	bCameraActive = bInCameraActive;
	EntryRadius = InEntryRadius;
}

void ULCOQuickSlotWheelRing::DrawArc(FPaintContext& Context, const FVector2D& Center, float Radius, float StartDeg, float EndDeg,
	const FLinearColor& Color, float Thickness) const
{
	// 한 바퀴 원은 시작 / 끝이 만나는 곳에 이음매 틈이 보여서 약 1.5px만 겹쳐 그림 (많이 겹치면 반투명이 진하게 보임)
	if (EndDeg - StartDeg >= 360.f)
	{
		EndDeg = StartDeg + 360.f + FMath::RadiansToDegrees(1.5f / FMath::Max(Radius, 1.f));
	}

	const float Span = EndDeg - StartDeg;
	if (Span <= 0.f || Radius <= 0.f || Color.A <= 0.f)
	{
		return;
	}

	const int32 NumSegments = FMath::Clamp(FMath::CeilToInt(Span / 2.5f), 2, 160);

	TArray<FVector2D> Points;
	Points.Reserve(NumSegments + 1);
	for (int32 i = 0; i <= NumSegments; ++i)
	{
		const float AngleRad = FMath::DegreesToRadians(StartDeg + Span * i / NumSegments);
		Points.Add(Center + FVector2D(FMath::Sin(AngleRad), -FMath::Cos(AngleRad)) * Radius);
	}

	UWidgetBlueprintLibrary::DrawLines(Context, Points, Color, true, Thickness);
}

float ULCOQuickSlotWheelRing::GetCameraCooldownRatio() const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	const ULCOCameraCaptureComponent* Camera = Pawn ? Pawn->FindComponentByClass<ULCOCameraCaptureComponent>() : nullptr;
	if (!Camera || Camera->CaptureCooldown <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	return FMath::Clamp(Camera->GetCooldownRemaining() / Camera->CaptureCooldown, 0.f, 1.f);
}

int32 ULCOQuickSlotWheelRing::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FPaintContext Context(AllottedGeometry, MyCullingRect, OutDrawElements, MaxLayer, InWidgetStyle, bParentEnabled);

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;

	// 위젯이 작으면 맞춰 줄임 (바깥 눈금 포함)
	const float Fit = FMath::Min(Size.X, Size.Y) * 0.5f - TickGap - FMath::Max(TickLength, MajorTickLength) - 1.f;
	const float Scale = (Fit > 0.f && Fit < OuterRadius) ? Fit / OuterRadius : 1.f;
	const float Outer = OuterRadius * Scale;
	const float Inner = FMath::Clamp(InnerRadius * Scale, 1.f, Outer - 1.f);
	const float CenterR = FMath::Clamp(CenterRadius * Scale, 1.f, Inner);
	const float EntryR = EntryRadius * Scale;
	const float HalfWedge = 180.f / ULCOQuickSlotComponent::NumWheelEntries;

	auto DirOf = [](float Deg)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Sin(Rad), -FMath::Cos(Rad));
	};

	// 1. 칸 6개 (채운 도넛 조각)
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		const float CenterDeg = ULCOQuickSlotComponent::GetWheelEntryAngle(i);
		LCOWheelPaint::FillAnnulus(Context, Center, Inner, Outer, CenterDeg - HalfWedge, CenterDeg + HalfWedge,
			i == SelectedIndex ? SelectedWedgeColor : WedgeColor);
	}

	// 2. 가운데 원 (채움) + 흰 테두리 (안쪽 테두리와의 틈은 어두운 고리)
	LCOWheelPaint::FillAnnulus(Context, Center, CenterR, Inner, 0.f, 360.f, GapColor);
	LCOWheelPaint::FillAnnulus(Context, Center, 0.f, CenterR, 0.f, 360.f, CenterColor);

	// 2-1. 가운데 장식 (카메라 렌즈 느낌)
	//      선택한 칸 방향으로 은은한 빛 부채꼴, 안쪽 얇은 원, 칸 방향마다 작은 눈금, 선택 방향 화살표
	const bool bHasSelected = SelectedIndex >= 0 && SelectedIndex < ULCOQuickSlotComponent::NumWheelEntries;
	if (bHasSelected)
	{
		const float SelDeg = ULCOQuickSlotComponent::GetWheelEntryAngle(SelectedIndex);
		LCOWheelPaint::FillAnnulus(Context, Center, CenterR * 0.35f, CenterR, SelDeg - HalfWedge, SelDeg + HalfWedge, CenterGlowColor);
	}

	DrawArc(Context, Center, CenterR - CenterInnerRingGap * Scale, 0.f, 360.f, CenterAccentColor, 1.f);

	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		if (i == SelectedIndex)
		{
			continue;
		}

		const FVector2D Dir = DirOf(ULCOQuickSlotComponent::GetWheelEntryAngle(i));
		TArray<FVector2D> Tick = { Center + Dir * (CenterR - 7.f * Scale), Center + Dir * (CenterR - 2.f * Scale) };
		UWidgetBlueprintLibrary::DrawLines(Context, Tick, CenterAccentColor, true, 1.f);
	}

	DrawArc(Context, Center, CenterR, 0.f, 360.f, HighlightColor, 1.5f);

	if (bHasSelected)
	{
		const float SelDeg = ULCOQuickSlotComponent::GetWheelEntryAngle(SelectedIndex);
		const FVector2D Dir = DirOf(SelDeg);
		const FVector2D Side(-Dir.Y, Dir.X);
		const float PointerLen = PointerSize * Scale;
		const FVector2D Tip = Center + Dir * (CenterR - 1.f);
		const FVector2D Base = Center + Dir * (CenterR - 1.f - PointerLen);
		LCOWheelPaint::FillTriangle(Context, Tip, Base + Side * PointerLen * 0.6f, Base - Side * PointerLen * 0.6f, HighlightColor);
	}

	// 3. 칸 구분선 + 안쪽 / 바깥 테두리
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		const FVector2D Dir = DirOf(ULCOQuickSlotComponent::GetWheelEntryAngle(i) + HalfWedge);
		TArray<FVector2D> Divider = { Center + Dir * Inner, Center + Dir * Outer };
		UWidgetBlueprintLibrary::DrawLines(Context, Divider, LineColor, true, 1.f);
	}
	DrawArc(Context, Center, Inner, 0.f, 360.f, LineColor, 1.f);
	DrawArc(Context, Center, Outer, 0.f, 360.f, LineColor, 1.f);

	// 4. 선택 칸 바깥 흰 호
	if (SelectedIndex >= 0 && SelectedIndex < ULCOQuickSlotComponent::NumWheelEntries)
	{
		const float CenterDeg = ULCOQuickSlotComponent::GetWheelEntryAngle(SelectedIndex);
		DrawArc(Context, Center, Outer - HighlightThickness * 0.5f, CenterDeg - HalfWedge, CenterDeg + HalfWedge, HighlightColor, HighlightThickness);
	}

	// 5. 바깥 눈금 띠 (원판에서 떨어져 둘러쌈. 칸 경계마다 긴 눈금)
	const float TickInner = Outer + TickGap * Scale;
	const int32 NumTicks = FMath::Max(1, FMath::RoundToInt(360.f / TickStepDeg));
	for (int32 t = 0; t < NumTicks; ++t)
	{
		const FVector2D Dir = DirOf(360.f * t / NumTicks);
		TArray<FVector2D> Tick = { Center + Dir * TickInner, Center + Dir * (TickInner + TickLength * Scale) };
		UWidgetBlueprintLibrary::DrawLines(Context, Tick, TickColor, true, 1.f);
	}

	// 칸 경계마다 긴 눈금
	for (int32 i = 0; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		const FVector2D Dir = DirOf(ULCOQuickSlotComponent::GetWheelEntryAngle(i) + HalfWedge);
		TArray<FVector2D> Tick = { Center + Dir * TickInner, Center + Dir * (TickInner + MajorTickLength * Scale) };
		UWidgetBlueprintLibrary::DrawLines(Context, Tick, MajorTickColor, true, 1.f);
	}

	// 6. 카메라 아이콘 둘레 원 + 촬영 대기 호
	{
		const FVector2D CameraPos = Center + DirOf(ULCOQuickSlotComponent::GetWheelEntryAngle(ULCOQuickSlotComponent::WheelCameraIndex)) * EntryR;
		const float CircleR = IconCircleRadius * Scale;
		DrawArc(Context, CameraPos, CircleR, 0.f, 360.f, bCameraActive ? ActiveIconCircleColor : IconCircleColor, 1.f);

		const float Cooldown = GetCameraCooldownRatio();
		if (Cooldown > 0.f)
		{
			DrawArc(Context, CameraPos, CircleR, 0.f, 360.f * Cooldown, CooldownColor, 2.f);
		}
	}

	// 7. 빈 소비 칸 점선 원
	for (int32 i = ULCOQuickSlotComponent::WheelConsumableStart; i < ULCOQuickSlotComponent::NumWheelEntries; ++i)
	{
		if (HasItem.IsValidIndex(i) && HasItem[i])
		{
			continue;
		}

		const FVector2D Pos = Center + DirOf(ULCOQuickSlotComponent::GetWheelEntryAngle(i)) * EntryR;
		const float R = EmptyCircleRadius * Scale;
		constexpr int32 NumDashes = 10;
		for (int32 d = 0; d < NumDashes; ++d)
		{
			const float Start = 360.f * d / NumDashes;
			DrawArc(Context, Pos, R, Start, Start + 360.f / NumDashes * 0.55f, EmptyCircleColor, 1.f);
		}
	}

	return FMath::Max(MaxLayer, Context.MaxLayer);
}
