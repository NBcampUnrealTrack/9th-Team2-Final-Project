#include "UI/LCOMonologueWidget.h"

#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/LocalPlayer.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCONotebookWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBoxSlot.h"
#include "Components/VerticalBoxSlot.h"

// 혼잣말은 타이핑 없이 표시되므로 줄마다 가운데 정렬(자막식)로 둔다.
static void LCOCenterMonologueText(UTextBlock* TextBlock)
{
	if (!TextBlock)
	{
		return;
	}

	TextBlock->SetJustification(ETextJustify::Center);

	UPanelSlot* Slot = TextBlock->Slot;
	if (UBorderSlot* BorderSlot = Cast<UBorderSlot>(Slot))
	{
		BorderSlot->SetHorizontalAlignment(HAlign_Center);
	}
	else if (UVerticalBoxSlot* VBoxSlot = Cast<UVerticalBoxSlot>(Slot))
	{
		VBoxSlot->SetHorizontalAlignment(HAlign_Center);
	}
	else if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(Slot))
	{
		HBoxSlot->SetHorizontalAlignment(HAlign_Center);
	}
	else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slot))
	{
		OverlaySlot->SetHorizontalAlignment(HAlign_Center);
	}
	else if (USizeBoxSlot* SizeBoxSlot = Cast<USizeBoxSlot>(Slot))
	{
		SizeBoxSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void ULCOMonologueWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	LCOCenterMonologueText(Txt_Monologue);

	// 화면을 덮어도 클릭 / 입력을 막지 않음
	SetVisibility(ESlateVisibility::HitTestInvisible);
	HideImmediately();
}

void ULCOMonologueWidget::EnqueueMonologue(const FText& Text, float Duration)
{
	if (Text.IsEmpty())
	{
		return;
	}

	FLCOMonologueRequest Request;
	Request.Text = Text;
	Request.Duration = Duration;
	Queue.Add(Request);

	while (Queue.Num() > MaxQueueSize)
	{
		Queue.RemoveAt(0);
	}

	// 앞 독백은 끝까지 보여 주고 차례로 (대화창이 열려 있으면 닫힌 뒤에)
	if (Phase == EPhase::Idle && !IsDialogueOpen())
	{
		StartNext();
	}
}

void ULCOMonologueWidget::ShowImmediately(const FText& Text, float Duration)
{
	if (Text.IsEmpty())
	{
		return;
	}

	Queue.Reset();

	// 표시 중이던 독백은 페이드 아웃 없이 바로 끊음
	if (Phase != EPhase::Idle)
	{
		HideImmediately();
		OnMonologueHidden();
	}

	FLCOMonologueRequest Request;
	Request.Text = Text;
	Request.Duration = Duration;
	Queue.Add(Request);

	// 투명도 0에서 페이드 인 시작 (대화창이 열려 있으면 닫힌 뒤에)
	if (!IsDialogueOpen())
	{
		StartNext();
	}
}

void ULCOMonologueWidget::ClearAll()
{
	Queue.Reset();
	HideImmediately();
}

bool ULCOMonologueWidget::IsShowingOrQueued(const FText& Text) const
{
	const FString Str = Text.ToString();
	if (Phase != EPhase::Idle && Phase != EPhase::FadeOut && Current.Text.ToString() == Str)
	{
		return true;
	}
	return Queue.ContainsByPredicate([&Str](const FLCOMonologueRequest& R) { return R.Text.ToString() == Str; });
}

void ULCOMonologueWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 대화창이 열리면 보이던 독백은 대기열 맨 앞으로 돌려놓고 숨김 → 대화창이 닫히면 다시 표시
	if (IsDialogueOpen())
	{
		if (Phase != EPhase::Idle)
		{
			Queue.Insert(Current, 0);
			HideImmediately();
			OnMonologueHidden();
		}
		return;
	}

	if (Phase == EPhase::Idle)
	{
		StartNext();
		return;
	}

	UpdateNotebookAvoidance(InDeltaTime);

	PhaseTime += InDeltaTime;

	switch (Phase)
	{
	case EPhase::FadeIn:
		SetFadeOpacity(FadeInTime > 0.0f ? FMath::Clamp(PhaseTime / FadeInTime, 0.0f, 1.0f) : 1.0f);
		if (PhaseTime >= FadeInTime)
		{
			Phase = EPhase::Hold;
			PhaseTime = 0.0f;
			SetFadeOpacity(1.0f);
		}
		break;

	case EPhase::Hold:
		if (PhaseTime >= HoldDuration)
		{
			Phase = EPhase::FadeOut;
			PhaseTime = 0.0f;
		}
		break;

	case EPhase::FadeOut:
		SetFadeOpacity(FadeOutTime > 0.0f ? 1.0f - FMath::Clamp(PhaseTime / FadeOutTime, 0.0f, 1.0f) : 0.0f);
		if (PhaseTime >= FadeOutTime)
		{
			HideImmediately();
			OnMonologueHidden();
			StartNext();
		}
		break;

	default:
		break;
	}
}

void ULCOMonologueWidget::StartNext()
{
	if (Queue.Num() == 0)
	{
		return;
	}

	Current = Queue[0];
	Queue.RemoveAt(0);

	if (Txt_Monologue)
	{
		Txt_Monologue->SetText(Current.Text);
	}

	UWidget* Target = MonologuePanel ? MonologuePanel.Get() : static_cast<UWidget*>(Txt_Monologue.Get());
	if (Target)
	{
		Target->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	// 수첩이 열려 있는지 먼저 보고 위치를 맞춘 뒤 나타남 (보이는 중에 툭 내려가지 않게)
	NotebookCheckCooldown = 0.0f;
	UpdateNotebookAvoidance(0.0f, true);

	HoldDuration = CalcDuration(Current);
	Phase = EPhase::FadeIn;
	PhaseTime = 0.0f;
	SetFadeOpacity(0.0f);

	OnMonologueShown(Current.Text);
}

void ULCOMonologueWidget::HideImmediately()
{
	Phase = EPhase::Idle;
	PhaseTime = 0.0f;
	SetFadeOpacity(0.0f);

	UWidget* Target = MonologuePanel ? MonologuePanel.Get() : static_cast<UWidget*>(Txt_Monologue.Get());
	if (Target)
	{
		Target->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULCOMonologueWidget::SetFadeOpacity(float Opacity)
{
	UWidget* Target = MonologuePanel ? MonologuePanel.Get() : static_cast<UWidget*>(Txt_Monologue.Get());
	if (Target)
	{
		// 부드럽게: 나타날 때는 아래에서 떠오르고, 사라질 때는 살짝 위로 흘러가며 흐려짐
		const float Eased = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Opacity, 0.0f, 1.0f));
		Target->SetRenderOpacity(Eased);
		const float Direction = (Phase == EPhase::FadeOut) ? -0.5f : 1.0f;
		Target->SetRenderTranslation(FVector2D(0.0f, (1.0f - Eased) * FadeDriftDistance * Direction));
	}
}

void ULCOMonologueWidget::UpdateNotebookAvoidance(float DeltaTime, bool bSnap)
{
	UCanvasPanelSlot* PanelSlot = MonologuePanel ? Cast<UCanvasPanelSlot>(MonologuePanel->Slot) : nullptr;
	if (!PanelSlot)
	{
		return;
	}
	if (!bHasDefaultOffsetY)
	{
		DefaultOffsetY = PanelSlot->GetPosition().Y;
		CurrentOffsetY = DefaultOffsetY;
		bHasDefaultOffsetY = true;
	}

	NotebookCheckCooldown -= DeltaTime;
	if (bSnap || NotebookCheckCooldown <= 0.0f)
	{
		NotebookCheckCooldown = 0.2f;
		bAvoidingNotebook = ULCONotebookWidget::IsAnyNotebookOpen(this);
	}

	const float TargetY = bAvoidingNotebook ? NotebookOpenOffsetY : DefaultOffsetY;
	CurrentOffsetY = bSnap ? TargetY : FMath::FInterpTo(CurrentOffsetY, TargetY, DeltaTime, 8.0f);

	FVector2D Position = PanelSlot->GetPosition();
	if (!FMath::IsNearlyEqual(Position.Y, CurrentOffsetY, 0.05f))
	{
		Position.Y = CurrentOffsetY;
		PanelSlot->SetPosition(Position);
	}
}

bool ULCOMonologueWidget::IsDialogueOpen() const
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	return Dialogue && Dialogue->IsDialogueActive();
}

float ULCOMonologueWidget::CalcDuration(const FLCOMonologueRequest& Request) const
{
	if (Request.Duration > 0.0f)
	{
		return Request.Duration;
	}

	const float Auto = BaseDuration + Request.Text.ToString().Len() * PerCharacterDuration;
	return FMath::Clamp(Auto, MinDuration, FMath::Max(MinDuration, MaxDuration));
}
