#include "LCOCameraCapturePointComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Components/ArrowComponent.h"
#include "UObject/UnrealType.h"
#endif
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UI/LCOTutorialSubsystem.h"

ULCOCameraCapturePointComponent::ULCOCameraCapturePointComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool ULCOCameraCapturePointComponent::IsViewDirectionValid(const FVector& CameraForward) const
{
	if (!bRequireViewDirection) return true;
	const AActor* Owner = GetOwner();
	const USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	if (!Root) return true;

	FVector RequiredForward = Root->GetForwardVector();
	FVector ViewForward = CameraForward;
	RequiredForward.Z = 0.0;
	ViewForward.Z = 0.0;
	if (!RequiredForward.Normalize() || !ViewForward.Normalize()) return true;

	const double MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxViewAngle, 1.f, 180.f)));
	return FVector::DotProduct(ViewForward, RequiredForward) >= MinDot;
}

#if WITH_EDITOR
void ULCOCameraCapturePointComponent::OnRegister()
{
	Super::OnRegister();
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || IsTemplate() || Owner->IsTemplate() || !World || World->IsGameWorld()
		|| !Owner->GetRootComponent()) return;

	if (!IsValid(DirectionArrow))
	{
		DirectionArrow = NewObject<UArrowComponent>(Owner, NAME_None, RF_Transient | RF_TextExportTransient);
		DirectionArrow->SetupAttachment(Owner->GetRootComponent());
		DirectionArrow->SetRelativeRotation(FRotator::ZeroRotator);
		DirectionArrow->SetUsingAbsoluteScale(true);
		DirectionArrow->bIsEditorOnly = true;
		DirectionArrow->SetHiddenInGame(true);
		DirectionArrow->ArrowColor = FColor(255, 140, 0);
		DirectionArrow->ArrowSize = 2.5f;
		DirectionArrow->ArrowLength = 150.f;
		DirectionArrow->SetVisibility(bRequireViewDirection);
		DirectionArrow->RegisterComponent();
	}
	DirectionArrow->SetVisibility(bRequireViewDirection);
}

void ULCOCameraCapturePointComponent::OnUnregister()
{
	if (IsValid(DirectionArrow)) DirectionArrow->DestroyComponent();
	DirectionArrow = nullptr;
	Super::OnUnregister();
}

void ULCOCameraCapturePointComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	// Super may reconstruct this component; update the current arrow before that happens.
	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(ThisClass, bRequireViewDirection)
		&& IsValid(DirectionArrow))
	{
		DirectionArrow->SetVisibility(bRequireViewDirection);
	}
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

// 현재 대상이 촬영 가능한 상태인지 확인한다.
bool ULCOCameraCapturePointComponent::CanCapture() const
{
	// 이미 촬영한 대상은 다시 촬영할 수 없다.
	// (사진이 있는지는 LCOCameraCaptureComponent가 수첩 DataTable 행으로 확인)
	if (bHasBeenCaptured) return false;

	// 숨겨진 액터에 붙은 지점은 찍을 수 없다. 예: 물속에 잠긴 분수대 벨보이
	// (촬영 박스 액터 자체는 게임에서 숨겨져 있을 수 있으므로 부모만 검사)
	const AActor* Owner = GetOwner();
	for (const AActor* It = Owner ? Owner->GetAttachParentActor() : nullptr; It; It = It->GetAttachParentActor())
	{
		if (It->IsHidden()) return false;
	}
	return true;
}

// 촬영이 성공했을 때 대상의 촬영 완료 상태를 변경한다.
void ULCOCameraCapturePointComponent::MarkCaptured()
{
	// 이후 같은 대상을 다시 촬영해 사진을 중복 획득하는 것을 방지한다.
	bHasBeenCaptured = true;
}

// ---------- 카메라 튜토리얼 감지 볼륨 ----------
void ULCOCameraCapturePointComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!bTriggerCameraTutorial || !Owner || !Owner->GetRootComponent()) return;

	// 이미 본 튜토리얼이면 볼륨을 만들지 않음
	const UGameInstance* GameInstance = Owner->GetGameInstance();
	const ULCOTutorialSubsystem* Tutorial = GameInstance ? GameInstance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
	if (!Tutorial || Tutorial->HasShownTutorial(ULCOTutorialSubsystem::CameraTutorialId)) return;

	TutorialTrigger = NewObject<USphereComponent>(Owner, NAME_None, RF_Transient);
	TutorialTrigger->SetupAttachment(Owner->GetRootComponent());
	TutorialTrigger->SetUsingAbsoluteScale(true);	// 액터 스케일과 상관없이 반경 그대로
	TutorialTrigger->SetSphereRadius(TutorialTriggerRadius, false);
	TutorialTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TutorialTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	TutorialTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TutorialTrigger->SetGenerateOverlapEvents(true);
	TutorialTrigger->SetHiddenInGame(true);
	TutorialTrigger->CanCharacterStepUpOn = ECB_No;
	TutorialTrigger->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleTutorialTriggerOverlap);
	TutorialTrigger->RegisterComponent();
	TutorialTrigger->UpdateOverlaps();
}

void ULCOCameraCapturePointComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyTutorialTrigger();
	Super::EndPlay(EndPlayReason);
}

void ULCOCameraCapturePointComponent::HandleTutorialTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 플레이어가 조종하는 폰만, 아직 찍지 않은 지점만
	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn || !Pawn->IsPlayerControlled() || !CanCapture()) return;

	const UGameInstance* GameInstance = GetOwner() ? GetOwner()->GetGameInstance() : nullptr;
	if (ULCOTutorialSubsystem* Tutorial = GameInstance ? GameInstance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr)
	{
		Tutorial->RequestTutorial(ULCOTutorialSubsystem::CameraTutorialId);
	}

	// 겹침 이벤트 처리 중에는 컴포넌트를 지우지 않고 끄기만 함 (EndPlay에서 정리)
	if (TutorialTrigger)
	{
		TutorialTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TutorialTrigger->SetGenerateOverlapEvents(false);
	}
}

void ULCOCameraCapturePointComponent::DestroyTutorialTrigger()
{
	if (TutorialTrigger)
	{
		TutorialTrigger->OnComponentBeginOverlap.RemoveAll(this);
		TutorialTrigger->DestroyComponent();
		TutorialTrigger = nullptr;
	}
}

// ---------- 에디터 전용 배치 확인 (Map Check) ----------
// 레벨에 놓인 촬영 지점의 설정 누락을 Map Check(빌드 > Map Check) 메시지 로그에 경고로 표시한다.
// - 엔진이 레벨 액터의 등록된 컴포넌트에만 호출하므로 BP 기본값(템플릿)은 검사하지 않는다.
// - 런타임 촬영 동작(CanCapture 등)에는 영향 없음
#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"

#define LOCTEXT_NAMESPACE "LCOCameraCapturePoint"

void ULCOCameraCapturePointComponent::CheckForErrors()
{
	Super::CheckForErrors();

	const AActor* Owner = GetOwner();
	const FText ActorName = FText::FromString(Owner ? Owner->GetActorNameOrLabel() : GetName());

	auto AddWarning = [this, Owner](const FText& Message)
	{
		FMessageLog("MapCheck").Warning()
			->AddToken(FUObjectToken::Create(Owner ? static_cast<const UObject*>(Owner) : this))
			->AddToken(FTextToken::Create(Message));
	};

	if (CaptureID.IsNone())
	{
		AddWarning(FText::Format(
			LOCTEXT("MapCheck_CaptureIDEmpty", "{0} : 촬영 지점의 CaptureID가 비어 있습니다 (촬영해도 수첩에 등록되지 않음)"),
			ActorName));
	}
}

#undef LOCTEXT_NAMESPACE
#endif