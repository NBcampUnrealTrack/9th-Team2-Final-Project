#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "RenderCommandFence.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCOLoadingSubsystem.generated.h"

class IInputProcessor;
class SWidget;
class SLCOLoadingScreen;
class FLCOLoadingRenderTracker;
class UAudioComponent;
class USoundBase;
class UGameViewportClient;
class UInputComponent;
class ULCOLoadingOverlayWidget;
struct FWorldContext;
struct FLCOPreloadState;
struct FLCOLoadingScreenState;

// Broadcast when input is released and the cover begins fading. Readiness timeouts log and pass.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOLoadingFinished, bool, bSuccess);

UCLASS()
class LASTCHECKOUT_API ULCOLoadingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "LCO|Loading")
	void RequestLevelTravel(FName LevelName);

	UFUNCTION(BlueprintCallable, Category = "LCO|Loading")
	void BeginTravel(TSoftObjectPtr<UWorld> Level, const FString& Options = TEXT(""));

	// Read-only hook for UI and future gameplay clocks (e.g. buff duration). Does not pause the world.
	UFUNCTION(BlueprintPure, Category = "LCO|Loading")
	bool IsLoading() const { return bLoading; }

	// Includes the fading viewport cover and MoviePlayer, which can outlive IsLoading().
	UFUNCTION(BlueprintPure, Category = "LCO|Loading")
	bool IsLoadingScreenVisible() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Loading")
	bool DidLastLoadingFail() const { return bLastLoadingFailed; }

	// Fired when preparation ends and player input is released (arrival events, intro dialogue, etc.).
	UPROPERTY(BlueprintAssignable, Category = "LCO|Loading")
	FOnLCOLoadingFinished OnLoadingFinished;

private:
	void BeginTravelInternal(TSoftObjectPtr<UWorld> Level, FName LevelName, const FString& Options);
	void HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	bool TickLoading(float DeltaTime);
	struct FCameraSnapshot
	{
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FString ViewTargetPath;
		bool bValid = false;
	};
	bool CaptureCamera(UWorld* World, FCameraSnapshot& OutSnapshot) const;
	void CompareCameras(const FCameraSnapshot& Before, const FCameraSnapshot& After, const TCHAR* Phase) const;
	void TickRevealCameraMonitor(double Now);
	void StartPreload();
	bool TickPreload(double Now);
	void HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaTime);
	bool CheckPreparation(UWorld* World, double Now, int32 RenderedFrames);
	bool CheckPreparationDeadline(double Now);
	void EnsureWorldRendering(UWorld* World);
	bool InstallTravelGuard();
	bool InstallOverlay(UWorld* World);
	void BlockPlayerInput(UWorld* World);
	void ReleasePlayerInput();
	void RemoveScreens();
	// 로딩이 끝나면 화면을 바로 지우지 않고 서서히 투명하게 한 뒤 지움 (끊기는 느낌 방지)
	void BeginFadeOutScreens();
	bool TickFadeOut(float DeltaTime);
	void ClearFadingScreens();
	void FinishLoading(bool bSuccess, const TCHAR* Reason);
	int32 GetRemainingShaders() const;

	FText SelectLoadingTipText();
	void ConfigureLoadingTips();
	void RefreshLoadingTipTexts();
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);
	void ShowLoadingScreen(const FText& TipText);

	// 로딩 배경음 (SC_BGM, 반복은 에셋에서 켬). 페이드는 전부 코드에서 처리
	// - 로딩 시작 0.5초 페이드인, 정상 완료 1초 페이드아웃, 실패로 바로 닫힐 때 0.3초
	// - 맵 이동 중에도 이어지도록 Persist로 재생, 연속 이동이면 새로 틀지 않고 그대로 이어 감
	void StartLoadingBGM();
	void LogLoadingBGMState(const TCHAR* Phase) const;
	void FadeOutLoadingBGM(float FadeOutSeconds);
	void StopLoadingBGMImmediately();
	
	static constexpr float LoadingBGMFadeOutSeconds = 1.0f;
	static constexpr float LoadingBGMFailFadeOutSeconds = 0.3f;
	
	TSoftObjectPtr<USoundBase> LoadingBGM;

	// 지금 로딩에 쓰는 소리
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoadingBGMComponent;

	double LoadingBGMFadeReadyTime = 0.0;
	bool bLoadingBGMFadingOut = false;
	bool bMissingLoadingBGMWarningLogged = false;

	static constexpr double MinimumLoadingScreenTime = 3.0;

	UPROPERTY(Transient)
	TObjectPtr<ULCOLoadingOverlayWidget> OverlayWidget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputComponent>> InputBlockers;

	UPROPERTY(Transient)
	FText ActiveTipText;

	TArray<FName> ActiveTipKeys;
	int32 ActiveTipStartIndex = 0;

	TWeakObjectPtr<UWorld> ActiveWorld;
	TWeakObjectPtr<UGameViewportClient> ScreenViewport;
	TSharedPtr<SLCOLoadingScreen> TravelGuard;
	TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe> ActiveScreenState;
	TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe> FadingScreenState;
	TSharedPtr<SWidget> OverlayContent;
	TSharedPtr<IInputProcessor> InputProcessor;
	FTSTicker::FDelegateHandle LoadingTicker;
	FTSTicker::FDelegateHandle FadeTicker;
	TArray<TSharedPtr<SWidget>> FadingScreens;
	TWeakObjectPtr<UGameViewportClient> FadingViewport;
	double FadeStartTime = 0.0;
	double LoadingStartTime = 0.0;
	// 로딩 화면 연출 기준 시각 (연속 로딩이면 처음 값을 이어 씀)
	double ScreenStartTime = 0.0;
	double PreparationStartTime = 0.0;
	double OpenLevelIssuedTime = 0.0;
	bool bFirstRenderLogged = false;
	bool bHasLoadedInitialWorld = false;
	TSharedPtr<FLCOPreloadState> PreloadState;
	TSharedPtr<FLCOPreloadState> FadingPreloadState;
	TSet<FName> FailedPreloadPackages; // Session cache; deliberately survives map travel.
	// Monotonic timestamp after all required readiness checks; negative means not ready.
	double RequiredLoadingCompletedTime = -1.0;
	uint64 LastCheckedFrame = MAX_uint64;
	int32 RenderedFramesAtReady = 0;
	bool bRevealStreamFlushed = false;
	int32 RenderedFramesAtRevealFlush = 0;
	double RevealFlushCompletedTime = 0.0;
	FCameraSnapshot CoveredCamera;
	FCameraSnapshot LastRevealCamera;
	TWeakObjectPtr<UWorld> RevealMonitorWorld;
	double RevealMonitorStartTime = 0.0;
	double RevealMonitorEndTime = 0.0;
	TSharedPtr<FLCOLoadingRenderTracker, ESPMode::ThreadSafe> RenderTracker;
	int32 RemainingShaders = 0;
	struct FPreparationCheck
	{
		bool bReportedComplete = false;
		int32 StableFrames = 0;
		int32 LastSampledFrame = -1;
		bool bTimedOut = false;
	};
	FPreparationCheck ShaderCheck, LevelCheck, ResourceCheck, PSOCheck;
	TSoftObjectPtr<UWorld> PendingLevel;
	FString PendingOptions;
	FName PendingLevelName;
	FRenderCommandFence TravelPresentationFence;
	bool bPresentationFenceStarted = false;
	bool bTravelPending = false;
	bool bManualMovie = false;
	bool bTravelRequested = false;
	bool bMinimalPreparation = false;
	bool bLoading = false;
	bool bLastLoadingFailed = false;
};
