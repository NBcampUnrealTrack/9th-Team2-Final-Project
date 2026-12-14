
#include "LCOCameraCaptureComponent.h"
#include "LCOCameraCapturePointComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCONotebookTypes.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "UI/LCOSenseUISubsystem.h"
#include "Engine/LocalPlayer.h"


ULCOCameraCaptureComponent::ULCOCameraCaptureComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    CaptureTraceChannel = ECC_GameTraceChannel1; // PhotoCapture 채널 (DefaultEngine.ini)

    // 촬영 실패 독백 기본값 (BP에서 바꿀 수 있음)
    // 대상 없음 / 이미 찍음은 카메라 UI(LCOCameraUIWidget)가 이미 띄우므로 넣지 않음
    FailMonologueKeys.Add(ELCOCameraCaptureResult::TooClose, TEXT("PHOTO_FAIL_TOO_CLOSE"));
    FailMonologueKeys.Add(ELCOCameraCaptureResult::TooFar, TEXT("PHOTO_FAIL_TOO_FAR"));
    FailMonologueKeys.Add(ELCOCameraCaptureResult::QuestOrderLocked, TEXT("PHOTO_FAIL_OUTDOOR_FIRST"));
}

// 플레이어가 바라보는 방향에서 촬영 가능한 대상을 찾는다. (기존 동작: 지점별 최대 거리 안에 있을 때만)
ULCOCameraCapturePointComponent*
ULCOCameraCaptureComponent::FindCaptureTarget() const
{
    float Distance = 0.0f;
    ULCOCameraCapturePointComponent* CapturePoint = TraceCaptureTarget(Distance);
    return (CapturePoint && IsCaptureDirectionValid(CapturePoint)
        && Distance <= GetMaxDistanceFor(CapturePoint)) ? CapturePoint : nullptr;
}

bool ULCOCameraCaptureComponent::GetCaptureViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
    const APawn* OwnerPawn = Cast<APawn>(GetOwner());
    const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
    if (!PC) return false;
    PC->GetPlayerViewPoint(OutLocation, OutRotation);
    return true;
}

bool ULCOCameraCaptureComponent::IsCaptureDirectionValid(const ULCOCameraCapturePointComponent* CapturePoint) const
{
    if (!CapturePoint) return false;
    if (!CapturePoint->bRequireViewDirection) return true;
    FVector ViewLocation;
    FRotator ViewRotation;
    return GetCaptureViewPoint(ViewLocation, ViewRotation)
        && CapturePoint->IsViewDirectionValid(ViewRotation.Vector());
}

ULCOCameraCapturePointComponent*
ULCOCameraCaptureComponent::TraceCaptureTarget(float& OutDistance) const
{
    OutDistance = 0.0f;

    // 컴포넌트를 소유한 액터를 가져온다.
    // 일반적으로 플레이어 캐릭터가 소유자다.
    AActor* Owner = GetOwner();

    // 소유자가 없으면 대상을 탐색할 수 없다.
    if (!Owner)
    {
        return nullptr;
    }

    // 소유자의 플레이어 컨트롤러를 가져온다.
    const APawn* OwnerPawn = Cast<APawn>(Owner);

    const APlayerController* PC =
        OwnerPawn
            ? Cast<APlayerController>(OwnerPawn->GetController())
            : nullptr;

    // 컨트롤러가 없으면 탐색을 중단한다.
    if (!PC)
    {
        return nullptr;
    }

    // Line Trace를 실행할 월드 객체를 가져온다.
    UWorld* World = GetWorld();

    if (!World)
    {
        return nullptr;
    }

    // 현재 화면의 카메라 위치와 방향을 가져온다.
    FVector ViewLocation;
    FRotator ViewRotation;

    if (!GetCaptureViewPoint(ViewLocation, ViewRotation)) return nullptr;

    // 카메라와 캐릭터 사이의 거리를 계산한다. (3인칭이면 카메라가 캐릭터 뒤에 있음)
    const float CameraToPawn =
        FVector::Dist(
            ViewLocation,
            OwnerPawn->GetPawnViewLocation()
        );

    // 현재 화면의 카메라 위치에서 탐색을 시작한다.
    const FVector Start = ViewLocation;

    // 지점별 촬영 거리가 기본값보다 길 수 있으므로 MaxTraceDistance까지 탐색한다.
    const FVector End =
        Start + ViewRotation.Vector()
            * (CameraToPawn + FMath::Max(CaptureDistance, MaxTraceDistance));

    // Line Trace가 플레이어 자신을 감지하지 않도록 제외한다.
    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(Owner);

    // 기존 메시형 촬영 지점을 먼저 찾고, 이 결과를 촬영 박스의 가림 판정에도 재사용한다.
    FHitResult VisibilityHit;
    const bool bVisibilityHit = World->LineTraceSingleByChannel(
        VisibilityHit,
        Start,
        End,
        ECC_Visibility,
        QueryParams
    );

    if (bVisibilityHit && VisibilityHit.GetActor())
    {
        if (ULCOCameraCapturePointComponent* CapturePoint =
            VisibilityHit.GetActor()->FindComponentByClass<ULCOCameraCapturePointComponent>())
        {
            OutDistance = FMath::Max(0.0f, VisibilityHit.Distance - CameraToPawn);
            return CapturePoint;
        }
    }

    // 메시형 지점이 없으면 촬영 전용 채널로 촬영 박스를 찾는다.
    FHitResult CaptureHit;
    const bool bCaptureHit = World->LineTraceSingleByChannel(
        CaptureHit,
        Start,
        End,
        CaptureTraceChannel,
        QueryParams
    );

    if (!bCaptureHit || !CaptureHit.GetActor())
    {
        return nullptr;
    }

    ULCOCameraCapturePointComponent* CapturePoint =
        CaptureHit.GetActor()->FindComponentByClass<ULCOCameraCapturePointComponent>();
    if (!CapturePoint)
    {
        return nullptr;
    }

    // 박스 안(충돌 거리 0)이면 허용한다. 밖에서는 박스보다 5cm 이상 앞선 장애물만 가림으로 본다.
    constexpr float OcclusionTolerance = 5.0f;
    if (CaptureHit.Distance > 0.0f && bVisibilityHit &&
        VisibilityHit.Distance + OcclusionTolerance < CaptureHit.Distance)
    {
        return nullptr;
    }

    // 기존 거리 판정을 위해 카메라와 캐릭터 사이의 거리를 뺀다.
    OutDistance = FMath::Max(0.0f, CaptureHit.Distance - CameraToPawn);
    return CapturePoint;
}

float ULCOCameraCaptureComponent::GetMaxDistanceFor(const ULCOCameraCapturePointComponent* CapturePoint) const
{
    return (CapturePoint && CapturePoint->MaxCaptureDistance > 0.0f) ? CapturePoint->MaxCaptureDistance : CaptureDistance;
}

ELCOCameraCaptureResult ULCOCameraCaptureComponent::CheckBeforeCapture(
    ULCOCameraCapturePointComponent* CapturePoint, float Distance) const
{
    if (!CapturePoint || !IsCaptureDirectionValid(CapturePoint))
    {
        return ELCOCameraCaptureResult::NoTarget;
    }

    // 서브퀘스트 스팟: 수락 전에는 없는 것처럼, 야외를 다 찍기 전에는 본관 스팟 막기
    const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this);
    const ELCOPhotoSpotState SpotState =
        PhotoQuest ? PhotoQuest->GetSpotState(CapturePoint->CaptureID) : ELCOPhotoSpotState::NotQuestSpot;
    const bool bQuestSpot = SpotState != ELCOPhotoSpotState::NotQuestSpot;

    if (SpotState == ELCOPhotoSpotState::NotAccepted || SpotState == ELCOPhotoSpotState::Finished)
    {
        return ELCOCameraCaptureResult::NoTarget;
    }

    // 이미 찍은 곳 (거리와 상관없이 먼저 알려줌)
    const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    const ULCONotebookSubsystem* NotebookSubsystem =
        GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
    if (CapturePoint->bHasBeenCaptured ||
        (NotebookSubsystem && NotebookSubsystem->HasEntry(CapturePoint->CaptureID)))
    {
        return Distance <= GetMaxDistanceFor(CapturePoint) || bQuestSpot
            ? ELCOCameraCaptureResult::AlreadyCaptured
            : ELCOCameraCaptureResult::NoTarget;
    }

    if (SpotState == ELCOPhotoSpotState::OutdoorFirst)
    {
        return ELCOCameraCaptureResult::QuestOrderLocked;
    }

    // 거리 판정. 일반 단서는 범위 밖이면 대상 없음 (안 찍은 단서 위치를 알려주지 않기 위해)
    if (Distance > GetMaxDistanceFor(CapturePoint))
    {
        return bQuestSpot ? ELCOCameraCaptureResult::TooFar : ELCOCameraCaptureResult::NoTarget;
    }
    if (CapturePoint->MinCaptureDistance > 0.0f && Distance < CapturePoint->MinCaptureDistance)
    {
        return ELCOCameraCaptureResult::TooClose;
    }

    return ELCOCameraCaptureResult::Success;
}

void ULCOCameraCaptureComponent::ShowFailMonologue(ELCOCameraCaptureResult Result) const
{
    if (const FName* Key = FailMonologueKeys.Find(Result))
    {
        ULCOMonologueSubsystem::ShowMonologueByKey(this, *Key);
    }
}

ELCOCameraCaptureResult
ULCOCameraCaptureComponent::ValidateCapturePoint(
    const ULCOCameraCapturePointComponent* CapturePoint,
    const FLCONotebookEntry*& OutRow,
    bool bLogWarnings) const
{
    OutRow = nullptr;

    // 1. 촬영 대상 확인
    if (!CapturePoint || !IsCaptureDirectionValid(CapturePoint))
    {
        return ELCOCameraCaptureResult::NoTarget;
    }

    // 2. 수첩 Subsystem 가져오기
    const UWorld* World = GetWorld();
    const UGameInstance* GameInstance =
        World ? World->GetGameInstance() : nullptr;
    const ULCONotebookSubsystem* NotebookSubsystem =
        GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;

    if (!NotebookSubsystem)
    {
        return ELCOCameraCaptureResult::SystemError;
    }

    // 3. 이미 촬영했거나 수첩에 등록된 대상인지 확인
    if (CapturePoint->bHasBeenCaptured ||
        NotebookSubsystem->HasEntry(CapturePoint->CaptureID))
    {
        return ELCOCameraCaptureResult::AlreadyCaptured;
    }

    // 4. 촬영 가능 상태 확인
    if (!CapturePoint->CanCapture())
    {
        return ELCOCameraCaptureResult::InvalidData;
    }

    // 5. 수첩 DataTable 확인
    if (!NotebookTable)
    {
        if (bLogWarnings)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Camera] NotebookTable이 설정되지 않았습니다."));
        }
        return ELCOCameraCaptureResult::SystemError;
    }

    // 6. 촬영 ID 확인
    const FName EntryID = CapturePoint->CaptureID;
    if (EntryID.IsNone())
    {
        if (bLogWarnings)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Camera] CaptureID가 설정되지 않았습니다."));
        }
        return ELCOCameraCaptureResult::InvalidData;
    }

    // 7. 촬영 ID에 해당하는 수첩 데이터 검색
    const FLCONotebookEntry* NotebookRow =
        NotebookTable->FindRow<FLCONotebookEntry>(EntryID, TEXT("CameraCapture"), bLogWarnings);
    if (!NotebookRow)
    {
        if (bLogWarnings)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Camera] 수첩 데이터를 찾을 수 없습니다: %s"), *EntryID.ToString());
        }
        return ELCOCameraCaptureResult::InvalidData;
    }

    // 8. 대체 이미지 확인 (실사진을 찍으면 그걸 쓰고, 행의 Image는 실사진이 없을 때 대체용)
    //    실사진을 끈 경우에만 필수
    if (!NotebookRow->Image)
    {
        if (!bCaptureRealPhoto)
        {
            if (bLogWarnings)
            {
                UE_LOG(LogTemp, Warning, TEXT("[Camera] 사진 이미지가 설정되지 않았습니다: %s"), *EntryID.ToString());
            }
            return ELCOCameraCaptureResult::InvalidData;
        }

        if (bLogWarnings)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Camera] 대체 이미지가 없습니다 (실사진 저장 실패 시 빈 사진): %s"), *EntryID.ToString());
        }
    }

    // 9. 수첩 행의 EntryID가 촬영 ID와 다르면 등록 후 찾을 수 없으므로 거부
    if (!NotebookRow->EntryID.IsNone() && NotebookRow->EntryID != EntryID)
    {
        if (bLogWarnings)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Camera] EntryID가 일치하지 않습니다: %s"), *EntryID.ToString());
        }
        return ELCOCameraCaptureResult::InvalidData;
    }

    OutRow = NotebookRow;
    return ELCOCameraCaptureResult::Success;
}

ELCOCameraCaptureResult
ULCOCameraCaptureComponent::ProcessCapture(
    ULCOCameraCapturePointComponent* CapturePoint)
{
    // 1. 판정 (IsAimingAtCapturedTarget과 같은 기준)
    const FLCONotebookEntry* NotebookRow = nullptr;
    const ELCOCameraCaptureResult ValidationResult =
        ValidateCapturePoint(CapturePoint, NotebookRow, /*bLogWarnings*/ true);

    if (ValidationResult != ELCOCameraCaptureResult::Success || !NotebookRow)
    {
        return ValidationResult;
    }

    UWorld* World = GetWorld();
    UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
    ULCONotebookSubsystem* NotebookSubsystem =
        GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;

    if (!NotebookSubsystem)
    {
        return ELCOCameraCaptureResult::SystemError;
    }

    const FName EntryID = CapturePoint->CaptureID;

    // 2. 수첩에 등록 (판정에서 미등록 대상만 통과하므로 항상 신규)
    if (!NotebookSubsystem->AddEntryFromTable(NotebookTable, EntryID))
    {
        UE_LOG(LogTemp, Warning, TEXT("[Camera] 수첩 등록에 실패했습니다: %s"), *EntryID.ToString());
        return ELCOCameraCaptureResult::SystemError;
    }

    // 3. 촬영 완료 상태 기록
    CapturePoint->MarkCaptured();

    // 4. UI에 사진 정보 전달 (Notebook.csv 번역이 있으면 현재 언어로)
    FText PhotoTitle = NotebookRow->Title;
    FText PhotoDescription = NotebookRow->Description;
    if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
    {
        PhotoTitle = Localization->GetNotebookEntryTitle(EntryID, PhotoTitle);
        PhotoDescription = Localization->GetNotebookEntryDescription(EntryID, PhotoDescription);
    }

    // 실사진이 완성되면(다음 그리기) 방송. 실사진이 없으면 DT 이미지
    TakePhotoAndBroadcast(EntryID, NotebookRow->Image.Get(), PhotoTitle, PhotoDescription);

    // 5. 서브퀘스트 진행도 (퀘스트 스팟이 아니면 무시)
    if (ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this))
    {
        PhotoQuest->HandleSpotCaptured(EntryID);
    }

    // 6. 촬영 성공
    return ELCOCameraCaptureResult::Success;
}

bool ULCOCameraCaptureComponent::CaptureEntryDirect(FName EntryID)
{
    TGuardValue<bool> CaptureGuard(bProcessingCapture, true);
    UWorld* World = GetWorld();
    UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
    ULCONotebookSubsystem* NotebookSubsystem =
        GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;

    const FLCONotebookEntry* NotebookRow = NotebookTable
        ? NotebookTable->FindRow<FLCONotebookEntry>(EntryID, TEXT("CaptureEntryDirect"))
        : nullptr;

    if (!NotebookSubsystem || !NotebookRow || NotebookSubsystem->HasEntry(EntryID))
    {
        // Log Test
        UE_LOG(LogTemp, Warning, TEXT("[Camera] CaptureEntryDirect failed: %s"), *EntryID.ToString());
        return false;
    }

    if (!NotebookSubsystem->AddEntryFromTable(NotebookTable, EntryID))
    {
        // Log Test
        UE_LOG(LogTemp, Warning, TEXT("[Camera] CaptureEntryDirect failed: %s"), *EntryID.ToString());
        return false;
    }

    FText PhotoTitle = NotebookRow->Title;
    FText PhotoDescription = NotebookRow->Description;
    if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
    {
        PhotoTitle = Localization->GetNotebookEntryTitle(EntryID, PhotoTitle);
        PhotoDescription = Localization->GetNotebookEntryDescription(EntryID, PhotoDescription);
    }

    // 연출용 자동 촬영도 지금 화면을 사진으로
    TakePhotoAndBroadcast(EntryID, NotebookRow->Image.Get(), PhotoTitle, PhotoDescription);

    if (ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this))
    {
        PhotoQuest->HandleSpotCaptured(EntryID);
    }

    // Log Test
    UE_LOG(LogTemp, Log, TEXT("[Camera] CaptureEntryDirect %s"), *EntryID.ToString());
    return true;
}

bool ULCOCameraCaptureComponent::IsAimingAtCapturedTarget() const
{
    const FLCONotebookEntry* NotebookRow = nullptr;
    return ValidateCapturePoint(FindCaptureTarget(), NotebookRow, /*bLogWarnings*/ false)
        == ELCOCameraCaptureResult::AlreadyCaptured;
}

ELCOCameraAimState ULCOCameraCaptureComponent::GetAimState() const
{
    float Distance = 0.0f;
    ULCOCameraCapturePointComponent* CapturePoint = TraceCaptureTarget(Distance);
    if (!CapturePoint)
    {
        return ELCOCameraAimState::None;
    }

    // Capture()와 같은 판정 (서브퀘스트 조건 / 이미 찍음 / 거리 → 수첩 데이터)
    const ELCOCameraCaptureResult PreResult = CheckBeforeCapture(CapturePoint, Distance);
    if (PreResult == ELCOCameraCaptureResult::AlreadyCaptured)
    {
        return ELCOCameraAimState::Captured;
    }
    if (PreResult != ELCOCameraCaptureResult::Success)
    {
        return ELCOCameraAimState::None;
    }

    const FLCONotebookEntry* NotebookRow = nullptr;
    return ValidateCapturePoint(CapturePoint, NotebookRow, /*bLogWarnings*/ false) == ELCOCameraCaptureResult::Success
        ? ELCOCameraAimState::Capturable
        : ELCOCameraAimState::None;
}

float ULCOCameraCaptureComponent::GetCooldownRemaining() const
{
    const UWorld* World = GetWorld();
    return World ? FMath::Max(0.0f, NextCaptureAllowedTime - World->GetTimeSeconds()) : 0.0f;
}


bool ULCOCameraCaptureComponent::Capture()
{
    TGuardValue<bool> CaptureGuard(bProcessingCapture, true);
    UWorld* World = GetWorld();

    if (!World)
    {
        OnCaptureFailed.Broadcast(
            ELCOCameraCaptureResult::SystemError
        );
        return false;
    }

    const float CurrentTime = World->GetTimeSeconds();

    // 쿨타임 중이면 촬영 불가
    if (CurrentTime < NextCaptureAllowedTime)
    {
        OnCaptureFailed.Broadcast(
            ELCOCameraCaptureResult::Cooldown
        );
        return false;
    }

    // 촬영 시도 즉시 짧은 대기 적용 (성공하면 아래에서 CaptureCooldown으로 늘림)
    NextCaptureAllowedTime = CurrentTime + FailCaptureCooldown;

    // 촬영 대상 탐색 (거리 판정은 CheckBeforeCapture에서)
    float Distance = 0.0f;
    ULCOCameraCapturePointComponent* CapturePoint =
        TraceCaptureTarget(Distance);

    // 서브퀘스트 조건 / 이미 찍음 / 거리
    ELCOCameraCaptureResult Result = CheckBeforeCapture(CapturePoint, Distance);

    // 실제 촬영 처리
    if (Result == ELCOCameraCaptureResult::Success)
    {
        Result = ProcessCapture(CapturePoint);
    }

    // Log Test
    UE_LOG(LogTemp, Log, TEXT("[Camera] Capture %s (Distance = %.0f, Result = %s)"),
        CapturePoint ? *CapturePoint->CaptureID.ToString() : TEXT("None"), Distance, *UEnum::GetValueAsString(Result));

    if (Result != ELCOCameraCaptureResult::Success)
    {
        OnCaptureFailed.Broadcast(Result);
        ShowFailMonologue(Result);
        return false;
    }

    NextCaptureAllowedTime = CurrentTime + CaptureCooldown;

    return true;
}

// ---------- 실사진 ----------

void ULCOCameraCaptureComponent::TakePhotoAndBroadcast(FName EntryID, UTexture2D* FallbackImage, const FText& Title, const FText& Description)
{
    ULCOPhotoSubsystem* PhotoSubsystem = bCaptureRealPhoto ? ULCOPhotoSubsystem::Get(this) : nullptr;
    if (!PhotoSubsystem)
    {
        OnPhotoCaptured.Broadcast(EntryID, FallbackImage, Title, Description);
        return;
    }

    // 직감 화면 효과(회색 시야 / 파동)는 사진에 안 남게 찍는 동안만 끔 (직감 사진 표시는 UI라 원래 안 찍힘)
    ULCOSenseUISubsystem* SenseUI = nullptr;
    if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
    {
        const APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
        SenseUI = ULocalPlayer::GetSubsystem<ULCOSenseUISubsystem>(PC ? PC->GetLocalPlayer() : nullptr);
    }
    if (SenseUI) SenseUI->SetPhotoCaptureSuppressed(true);
    TWeakObjectPtr<ULCOSenseUISubsystem> WeakSenseUI(SenseUI);

    // 스크린샷은 이번 프레임을 그릴 때 찍혀서 콜백으로 옴 (UI 제외라 플래시 / 뷰파인더는 안 찍힘)
    TWeakObjectPtr<ULCOCameraCaptureComponent> WeakThis(this);
    TWeakObjectPtr<UTexture2D> WeakFallback(FallbackImage);
    PhotoSubsystem->RequestScreenPhoto(EntryID, PhotoResolution,
        [WeakThis, WeakFallback, WeakSenseUI, EntryID, Title, Description](UTexture2D* Photo)
        {
            if (ULCOSenseUISubsystem* Sense = WeakSenseUI.Get()) Sense->SetPhotoCaptureSuppressed(false);
            if (ULCOCameraCaptureComponent* Self = WeakThis.Get())
            {
                Self->OnPhotoCaptured.Broadcast(EntryID, Photo ? Photo : WeakFallback.Get(), Title, Description);
            }
        });
}
