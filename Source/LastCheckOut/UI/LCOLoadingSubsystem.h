#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCOLoadingSubsystem.generated.h"

class IInputProcessor;
class SWidget;
class UAudioComponent;
class USoundBase;
class UGameViewportClient;
class UInputComponent;
class ULCOLoadingOverlayWidget;
struct FWorldContext;

// Broadcast after the loading screen is removed. bSuccess is false when loading failed or timed out (fail-open).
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

	// Read-only hook for UI and future gameplay clocks (e.g. buff duration). Does not pause the world.
	UFUNCTION(BlueprintPure, Category = "LCO|Loading")
	bool IsLoading() const { return bLoading; }

	UFUNCTION(BlueprintPure, Category = "LCO|Loading")
	bool DidLastLoadingFail() const { return bLastLoadingFailed; }

	// Fired after screens are removed and player input is released (arrival events, intro dialogue, etc.).
	UPROPERTY(BlueprintAssignable, Category = "LCO|Loading")
	FOnLCOLoadingFinished OnLoadingFinished;

private:
	void HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	bool TickLoading(float DeltaTime);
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

	FText SelectLoadingTipText() const;
	void ShowLoadingScreen(const FText& TipText);

	// 로딩 배경음 (SC_BGM, 반복은 에셋에서 켬). 페이드는 전부 코드에서 처리
	// - 로딩 시작 0.5초 페이드인, 정상 완료 1초 페이드아웃, 실패로 바로 닫힐 때 0.3초
	// - 맵 이동 중에도 이어지도록 Persist로 재생, 연속 이동이면 새로 틀지 않고 그대로 이어 감
	void StartLoadingBGM();
	void FadeOutLoadingBGM(float FadeOutSeconds);
	void StopLoadingBGMImmediately();

	static constexpr float LoadingBGMFadeInSeconds = 1.5f;   // 페이드 인 시간(초)
	static constexpr float LoadingBGMFadeOutSeconds = 1.0f;
	static constexpr float LoadingBGMFailFadeOutSeconds = 0.3f;
	static constexpr float LoadingBGMVolume = 0.2f;          // 최종 볼륨

	TSoftObjectPtr<USoundBase> LoadingBGM;

	// 지금 로딩에 쓰는 소리
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoadingBGMComponent;

	// 줄어드는 중에 다음 로딩이 시작되면 옮겨 두는 이전 소리 (스스로 멈출 때까지 참조 유지)
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FadingLoadingBGMComponent;

	bool bLoadingBGMFadingOut = false;
	bool bMissingLoadingBGMWarningLogged = false;

	static constexpr double MinimumLoadingScreenTime = 3.0;
	static constexpr double PostCompletionHoldSeconds = 0.5;
	static constexpr double PreparationTimeoutSeconds = 120.0;
	static constexpr int32 RequiredZeroFrames = 3;

	UPROPERTY(Transient)
	TObjectPtr<ULCOLoadingOverlayWidget> OverlayWidget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputComponent>> InputBlockers;

	UPROPERTY(Transient)
	FText ActiveTipText;

	TWeakObjectPtr<UWorld> ActiveWorld;
	TWeakObjectPtr<UGameViewportClient> ScreenViewport;
	TSharedPtr<SWidget> TravelGuard;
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
	// Monotonic timestamp after all required readiness checks; negative means not ready.
	double RequiredLoadingCompletedTime = -1.0;
	uint64 LastCheckedFrame = MAX_uint64;
	int32 ZeroShaderFrames = 0;
	int32 RemainingShaders = 0;
	bool bLoading = false;
	bool bLastLoadingFailed = false;
};
