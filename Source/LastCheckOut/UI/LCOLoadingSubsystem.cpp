#include "UI/LCOLoadingSubsystem.h"

#include "UI/LCOLoadingOverlayWidget.h"
#include "UI/LCOLoadingSettings.h"
#include "UI/SLCOLoadingScreen.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "CoreGlobals.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "MoviePlayer.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "IAssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLCOLoading, Log, All);

namespace
{
constexpr int32 LoadingZOrder = MAX_int32;

// Consume hardware/UI events only in this game's window. Do not change input mode,
// focus, cursor policy or controller ignore-input counters owned by other UI systems.
class FLCOLoadingInputProcessor final : public IInputProcessor
{
public:
	explicit FLCOLoadingInputProcessor(UGameViewportClient* InViewport) : Viewport(InViewport) {}
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent&) override { return Blocks(App); }
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent&) override { return Blocks(App); }
	virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent&) override { return Blocks(App); }
	virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent&, const FPointerEvent*) override { return Blocks(App); }
	virtual bool HandleMotionDetectedEvent(FSlateApplication& App, const FMotionEvent&) override { return Blocks(App); }
	virtual const TCHAR* GetDebugName() const override { return TEXT("LCOLoading"); }

private:
	bool Blocks(FSlateApplication& App) const
	{
		const UGameViewportClient* Client = Viewport.Get();
		return Client && Client->GetWindow().IsValid() && Client->GetWindow() == App.GetActiveTopLevelWindow();
	}
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
}

void ULCOLoadingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadingBGM = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/BGM/BGM_Loading_Ambience_Loop.BGM_Loading_Ambience_Loop")));
	// Context-aware variant fires before PreLoadMap, where MoviePlayer may begin playback.
	FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &ThisClass::HandlePreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);
	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	LoadingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickLoading));
}

void ULCOLoadingSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(LoadingTicker);
	ClearFadingScreens();
	FCoreUObjectDelegates::PreLoadMapWithContext.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FinishLoading(false, TEXT("Subsystem shutdown"));
	StopLoadingBGMImmediately();
	Super::Deinitialize();
}

void ULCOLoadingSubsystem::RequestLevelTravel(FName LevelName)
{
	if (!LevelName.IsNone())
	{
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::OpenLevel(World, LevelName);
		}
	}
}

void ULCOLoadingSubsystem::HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName)
{
	check(IsInGameThread());
	// Global map delegates can also belong to another PIE game instance.
	if (!GetGameInstance() || WorldContext.OwningGameInstance != GetGameInstance() || IsRunningDedicatedServer())
	{
		return;
	}
	const double TravelStartTime = FPlatformTime::Seconds();
	if (bLoading)
	{
		UE_LOG(LogLCOLoading, Warning, TEXT("Superseding unfinished loading with %s"), *MapName);
	}
	// 로딩이 이어서 또 일어나면(연속 이동, 사라지는 중 재이동) 팁과 화면 시작 시각을 그대로 이어 씀
	// → 팁이 바뀌거나 글자가 다시 나타나며 튀지 않게
	const bool bContinueScreen = bLoading || !FadingScreens.IsEmpty();
	ReleasePlayerInput();
	RemoveScreens();
	ClearFadingScreens();
	ActiveWorld.Reset();
	bLoading = true;
	bLastLoadingFailed = false;
	ZeroShaderFrames = 0;
	LastCheckedFrame = MAX_uint64;
	RemainingShaders = 0;
	LoadingStartTime = TravelStartTime;
	PreparationStartTime = LoadingStartTime;
	RequiredLoadingCompletedTime = -1.0;
	if (!bContinueScreen || ActiveTipText.IsEmpty())
	{
		ActiveTipText = SelectLoadingTipText();
		ScreenStartTime = TravelStartTime;
	}

	// This guard exists underneath MoviePlayer before LoadMap can present a new world.
	// PostLoadMap adds the UMG replacement FIRST, then removes this guard.
	if (!InstallTravelGuard())
	{
		bLastLoadingFailed = true;
		UE_LOG(LogLCOLoading, Error, TEXT("No viewport for travel guard (%s); seamless coverage cannot be guaranteed"), *MapName);
	}
	BlockPlayerInput(GetWorld());
	ShowLoadingScreen(ActiveTipText);
	StartLoadingBGM();
	UE_LOG(LogLCOLoading, Log, TEXT("Loading started: %s"), *MapName);
}

bool ULCOLoadingSubsystem::InstallTravelGuard()
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport || !Viewport->GetGameViewportWidget().IsValid())
	{
		return false;
	}
	ScreenViewport = Viewport;
	TravelGuard = SNew(SLCOLoadingScreen).TipText(ActiveTipText).StartTime(ScreenStartTime);
	Viewport->AddViewportWidgetContent(TravelGuard.ToSharedRef(), LoadingZOrder);
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FLCOLoadingInputProcessor>(Viewport);
		if (!FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0))
		{
			bLastLoadingFailed = true;
			UE_LOG(LogLCOLoading, Error, TEXT("Could not register loading UI input blocker"));
		}
	}
	return TravelGuard->GetParentWidget().IsValid();
}

void ULCOLoadingSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	check(IsInGameThread());
	if (!bLoading)
	{
		return;
	}
	if (!LoadedWorld)
	{
		FinishLoading(false, TEXT("LoadMap returned no world"));
		return;
	}
	if (LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	ActiveWorld = LoadedWorld;
	PreparationStartTime = FPlatformTime::Seconds();
	RequiredLoadingCompletedTime = -1.0;
	ZeroShaderFrames = 0;
	BlockPlayerInput(LoadedWorld);
	if (!InstallOverlay(LoadedWorld))
	{
		bLastLoadingFailed = true;
		UE_LOG(LogLCOLoading, Error, TEXT("UMG handoff unavailable; retaining travel guard and retrying"));
	}
}

bool ULCOLoadingSubsystem::InstallOverlay(UWorld* World)
{
	// A replacement/retry must establish fresh readiness before starting its hold.
	RequiredLoadingCompletedTime = -1.0;
	ZeroShaderFrames = 0;
	LastCheckedFrame = MAX_uint64;
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!World || !Viewport || !Viewport->GetGameViewportWidget().IsValid())
	{
		return false;
	}
	// A replaced viewport needs a new input preprocessor as well.
	if (ScreenViewport.Get() != Viewport)
	{
		RemoveScreens();
		if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		}
		InputProcessor.Reset();
		InstallTravelGuard();
	}
	OverlayWidget = CreateWidget<ULCOLoadingOverlayWidget>(GetGameInstance(), ULCOLoadingOverlayWidget::StaticClass());
	if (!OverlayWidget)
	{
		return false;
	}
	OverlayWidget->InitializeLoadingScreen(ActiveTipText, ScreenStartTime);
	OverlayContent = OverlayWidget->TakeWidget();
	// Direct mounting intentionally uses the SAME pixel layout as MoviePlayer (no UMG DPI transform).
	Viewport->AddViewportWidgetContent(OverlayContent.ToSharedRef(), LoadingZOrder);
	ScreenViewport = Viewport;
	if (!OverlayContent->GetParentWidget().IsValid())
	{
		OverlayContent.Reset();
		OverlayWidget = nullptr;
		return false; // Keep the travel guard if the viewport did not accept the UMG host.
	}
	if (TravelGuard.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(TravelGuard.ToSharedRef());
		TravelGuard.Reset();
	}
	return true;
}

int32 ULCOLoadingSubsystem::GetRemainingShaders() const
{
	check(IsInGameThread());
#if WITH_EDITOR
	// Use the SAME interface and finalization-aware count as DrawMapWarnings.
	// The concrete FShaderCompilingManager override is private; do not call it directly.
	for (IAssetCompilingManager* Manager : FAssetCompilingManager::Get().GetRegisteredManagers())
	{
		if (Manager->GetAssetTypeName() == FShaderCompilingManager::GetStaticAssetTypeName())
		{
			return Manager->GetNumRemainingAssets();
		}
	}
#endif
	// Cooked games / absent compilers have no editor shader compilation to await.
	// This is not a PSO, texture streaming or level streaming readiness claim.
	return 0;
}

bool ULCOLoadingSubsystem::TickLoading(float /*DeltaTime*/)
{
	check(IsInGameThread());
	if (!bLoading)
	{
		return true;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now - PreparationStartTime >= PreparationTimeoutSeconds)
	{
		UE_LOG(LogLCOLoading, Error, TEXT("LOADING TIMEOUT after %.0fs; remaining shaders=%d. Releasing cover/input as FAILURE, not ready."),
			PreparationTimeoutSeconds, RemainingShaders);
		FinishLoading(false, TEXT("Preparation timeout (fail-open)"));
		return true;
	}
	UWorld* World = ActiveWorld.Get();
	if (!World)
	{
		return true;
	}
	const bool bViewportChanged = ScreenViewport.Get() != GetGameInstance()->GetGameViewportClient();
	if (!OverlayContent.IsValid() || !OverlayContent->GetParentWidget().IsValid() || bViewportChanged)
	{
		// Detect external viewport clearing; this cannot retroactively guarantee no exposed frame.
		if (OverlayContent.IsValid())
		{
			bLastLoadingFailed = true;
			UE_LOG(LogLCOLoading, Error, TEXT("Loading cover detached externally; coverage was interrupted"));
			RemoveScreens();
		}
		InstallOverlay(World);
		return true;
	}
	BlockPlayerInput(World); // Also covers local controllers added after PostLoadMap.
	if (GetMoviePlayer()->IsMovieCurrentlyPlaying() || LastCheckedFrame == GFrameCounter)
	{
		return true;
	}
	LastCheckedFrame = GFrameCounter;
	const int32 NewRemainingShaders = GetRemainingShaders();
	if (NewRemainingShaders != RemainingShaders)
	{
		UE_LOG(LogLCOLoading, Verbose, TEXT("Shader preparation remaining: %d"), NewRemainingShaders);
	}
	RemainingShaders = NewRemainingShaders;
	if (RemainingShaders > 0)
	{
		if (RequiredLoadingCompletedTime >= 0.0)
		{
			UE_LOG(LogLCOLoading, Verbose, TEXT("New shader work invalidated readiness; restarting completion hold after preparation"));
		}
		RequiredLoadingCompletedTime = -1.0;
		ZeroShaderFrames = 0;
		return true;
	}

	// Count distinct normal engine frames. The post-completion hold replaces the old
	// extra two-frame render grace; world/render/async processing stays live throughout.
	ZeroShaderFrames = FMath::Min(ZeroShaderFrames + 1, RequiredZeroFrames);
	if (ZeroShaderFrames >= RequiredZeroFrames && RequiredLoadingCompletedTime < 0.0)
	{
		RequiredLoadingCompletedTime = Now;
		UE_LOG(LogLCOLoading, Verbose, TEXT("Required preparation complete at %.3fs; holding cover for at least %.1fs"),
			Now - LoadingStartTime, PostCompletionHoldSeconds);
	}
	if (RequiredLoadingCompletedTime >= 0.0)
	{
		// One total minimum, not separate MoviePlayer and UMG minimum durations.
		const double RevealTime = FMath::Max(LoadingStartTime + MinimumLoadingScreenTime,
			RequiredLoadingCompletedTime + PostCompletionHoldSeconds);
		if (Now >= RevealTime)
		{
			FinishLoading(!bLastLoadingFailed, TEXT("Total minimum and post-completion hold satisfied"));
		}
	}
	return true;
}

void ULCOLoadingSubsystem::BlockPlayerInput(UWorld* World)
{
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		const bool bAlreadyBlocked = InputBlockers.ContainsByPredicate([PC](const UInputComponent* Component)
		{
			return IsValid(Component) && Component->GetOwner() == PC;
		});
		if (!bAlreadyBlocked)
		{
			UInputComponent* Blocker = NewObject<UInputComponent>(PC);
			Blocker->Priority = MAX_int32;
			Blocker->bBlockInput = true;
			Blocker->RegisterComponent();
			PC->PushInputComponent(Blocker);
			InputBlockers.Add(Blocker);
			if (PC->PlayerInput)
			{
				PC->PlayerInput->FlushPressedKeys();
			}
		}
	}
}

void ULCOLoadingSubsystem::ReleasePlayerInput()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	for (UInputComponent* Blocker : InputBlockers)
	{
		if (IsValid(Blocker))
		{
			if (APlayerController* PC = Cast<APlayerController>(Blocker->GetOwner()))
			{
				PC->PopInputComponent(Blocker);
				if (PC->PlayerInput)
				{
					PC->PlayerInput->FlushPressedKeys();
				}
			}
			Blocker->DestroyComponent();
		}
	}
	InputBlockers.Reset();
}

void ULCOLoadingSubsystem::RemoveScreens()
{
	if (UGameViewportClient* Viewport = ScreenViewport.Get())
	{
		if (OverlayContent.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(OverlayContent.ToSharedRef());
		}
		if (TravelGuard.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(TravelGuard.ToSharedRef());
		}
	}
	OverlayContent.Reset();
	OverlayWidget = nullptr;
	TravelGuard.Reset();
	ScreenViewport.Reset();
}

void ULCOLoadingSubsystem::BeginFadeOutScreens()
{
	UGameViewportClient* Viewport = ScreenViewport.Get();
	if (!Viewport)
	{
		RemoveScreens();
		return;
	}

	ClearFadingScreens();

	// 지금 화면들을 페이드 목록으로 넘기고 로딩 상태는 바로 정리 (게임 입력은 바로 풀림)
	if (OverlayContent.IsValid())
	{
		FadingScreens.Add(OverlayContent);
	}
	if (TravelGuard.IsValid())
	{
		FadingScreens.Add(TravelGuard);
	}
	FadingViewport = Viewport;
	OverlayContent.Reset();
	OverlayWidget = nullptr;
	TravelGuard.Reset();
	ScreenViewport.Reset();

	if (FadingScreens.IsEmpty())
	{
		return;
	}

	// 사라지는 동안 클릭이 막히지 않게
	for (const TSharedPtr<SWidget>& Screen : FadingScreens)
	{
		Screen->SetVisibility(EVisibility::HitTestInvisible);
	}

	FadeStartTime = FPlatformTime::Seconds();
	SLCOLoadingScreen::FadeOutStartTime() = FadeStartTime;
	FadeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickFadeOut));
}

bool ULCOLoadingSubsystem::TickFadeOut(float /*DeltaTime*/)
{
	// 실제 투명도는 SLCOLoadingScreen이 FadeOutStartTime 기준으로 직접 계산 (글자 먼저, 배경 나중)
	const double Elapsed = FPlatformTime::Seconds() - FadeStartTime;
	if (Elapsed < SLCOLoadingScreen::TotalFadeSeconds)
	{
		return true;
	}

	// 다 사라짐 → 뷰포트에서 제거 (티커는 false 반환으로 스스로 해제)
	FadeTicker.Reset();
	ClearFadingScreens();
	return false;
}

void ULCOLoadingSubsystem::ClearFadingScreens()
{
	if (FadeTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FadeTicker);
		FadeTicker.Reset();
	}

	if (UGameViewportClient* Viewport = FadingViewport.Get())
	{
		for (const TSharedPtr<SWidget>& Screen : FadingScreens)
		{
			if (Screen.IsValid())
			{
				Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
			}
		}
	}
	FadingScreens.Reset();
	FadingViewport.Reset();
	SLCOLoadingScreen::FadeOutStartTime() = -1.0;
}

void ULCOLoadingSubsystem::FinishLoading(bool bSuccess, const TCHAR* Reason)
{
	const bool bWasLoading = bLoading;
	if (bLoading)
	{
		bLastLoadingFailed = !bSuccess;
		if (bSuccess)
		{
			UE_LOG(LogLCOLoading, Log, TEXT("Loading READY: %s"), Reason);
		}
		else
		{
			UE_LOG(LogLCOLoading, Warning, TEXT("Loading FAILED/ABORTED: %s"), Reason);
		}
	}
	bLoading = false;
	// 정상 완료면 서서히 사라지게, 실패 / 종료면 바로 지움
	if (bWasLoading && bSuccess)
	{
		BeginFadeOutScreens();
		FadeOutLoadingBGM(LoadingBGMFadeOutSeconds);
	}
	else
	{
		RemoveScreens();
		// 화면은 바로 지워도 소리는 툭 끊기지 않게 짧게 줄임
		FadeOutLoadingBGM(LoadingBGMFailFadeOutSeconds);
	}
	ReleasePlayerInput();
	ActiveWorld.Reset();
	ZeroShaderFrames = 0;
	RemainingShaders = 0;
	LastCheckedFrame = MAX_uint64;
	LoadingStartTime = 0.0;
	PreparationStartTime = 0.0;
	RequiredLoadingCompletedTime = -1.0;

	if (bWasLoading)
	{
		OnLoadingFinished.Broadcast(bSuccess);
	}
}

void ULCOLoadingSubsystem::HandleWorldCleanup(UWorld* World, bool /*bSessionEnded*/, bool /*bCleanupResources*/)
{
	if (World && World == ActiveWorld.Get())
	{
		FinishLoading(false, TEXT("Prepared world destroyed"));
	}
}

FText ULCOLoadingSubsystem::SelectLoadingTipText() const
{
	static const FName TipKeys[] =
	{
		TEXT("LOADING_TIP_001"),
		TEXT("LOADING_TIP_002"),
		TEXT("LOADING_TIP_003"),
		TEXT("LOADING_TIP_004")
	};

	const FName SelectedTipKey = TipKeys[FMath::RandRange(0, UE_ARRAY_COUNT(TipKeys) - 1)];
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;

	return LocalizationSubsystem
		? LocalizationSubsystem->GetUIText(SelectedTipKey)
		: FText::FromName(SelectedTipKey);
}

void ULCOLoadingSubsystem::StartLoadingBGM()
{
	// 연속 이동: 아직 재생 중(줄어드는 중 아님)이면 새로 틀지 않고 그대로 이어 감 → 두 겹 / 처음부터 다시 시작 없음
	if (LoadingBGMComponent && LoadingBGMComponent->IsPlaying() && !bLoadingBGMFadingOut)
	{
		return;
	}

	// 줄어드는 중에 다음 로딩이 시작됨: 이전 소리는 남은 페이드아웃대로 줄어들게 두고(교차) 새로 시작
	if (LoadingBGMComponent)
	{
		if (bLoadingBGMFadingOut && LoadingBGMComponent->IsPlaying())
		{
			if (FadingLoadingBGMComponent && FadingLoadingBGMComponent != LoadingBGMComponent)
			{
				FadingLoadingBGMComponent->Stop();
			}
			FadingLoadingBGMComponent = LoadingBGMComponent;
		}
		else
		{
			LoadingBGMComponent->Stop();
		}
		LoadingBGMComponent = nullptr;
	}
	bLoadingBGMFadingOut = false;

	if (LoadingBGM.IsNull())
	{
		return;
	}

	USoundBase* Sound = LoadingBGM.LoadSynchronous();
	UWorld* World = GetWorld();
	if (!Sound || !World)
	{
		if (!Sound && !bMissingLoadingBGMWarningLogged)
		{
			UE_LOG(LogLCOLoading, Warning, TEXT("Loading BGM not found: %s"), *LoadingBGM.ToString());
			bMissingLoadingBGMWarningLogged = true;
		}
		return;
	}

	// Persist: 이전 맵이 정리될 때 같이 멈추지 않음. 자동 삭제는 끄고 이 서브시스템이 참조를 들고 있음
	// CreateSound2D가 즉시 재생될 수 있으므로 0에서 시작하고 FadeIn으로 올린다.
	LoadingBGMComponent = UGameplayStatics::CreateSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
	if (!LoadingBGMComponent)
	{
		return;
	}
	LoadingBGMComponent->bIsUISound = true;
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	LoadingBGMComponent->FadeIn(Settings->LoadingBGMFadeInSeconds, Settings->LoadingBGMVolume);
}

void ULCOLoadingSubsystem::FadeOutLoadingBGM(float FadeOutSeconds)
{
	if (!LoadingBGMComponent || bLoadingBGMFadingOut)
	{
		return;
	}

	bLoadingBGMFadingOut = true;
	if (LoadingBGMComponent->IsPlaying())
	{
		// 지금 볼륨(페이드인 중이면 그 값)에서 0까지 줄인 뒤 멈춤
		LoadingBGMComponent->FadeOut(FadeOutSeconds, 0.f);
	}
}

void ULCOLoadingSubsystem::StopLoadingBGMImmediately()
{
	if (LoadingBGMComponent)
	{
		LoadingBGMComponent->Stop();
		LoadingBGMComponent = nullptr;
	}
	if (FadingLoadingBGMComponent)
	{
		FadingLoadingBGMComponent->Stop();
		FadingLoadingBGMComponent = nullptr;
	}
	bLoadingBGMFadingOut = false;
}

void ULCOLoadingSubsystem::ShowLoadingScreen(const FText& TipText)
{
	FLoadingScreenAttributes Attributes;
	// UMG owns the single end-to-end minimum and readiness hold. MoviePlayer only
	// covers blocking map loading and must not impose a separate three-second wait.
	Attributes.MinimumLoadingScreenDisplayTime = 0.0f;
	Attributes.bAutoCompleteWhenLoadingCompletes = true;
	Attributes.bWaitForManualStop = false;
	Attributes.bMoviesAreSkippable = false;
	Attributes.WidgetLoadingScreen = SNew(SLCOLoadingScreen).TipText(TipText).StartTime(ScreenStartTime);
	GetMoviePlayer()->SetupLoadingScreen(Attributes);
}
