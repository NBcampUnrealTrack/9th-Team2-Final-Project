#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Containers/Ticker.h"
#include "LCOInteractionPromptSubsystem.generated.h"

class APawn;
class AActor;
class APlayerController;
class ALCOPlayerCharacter;
class ULCOInteractComponent;
class ULCOInteractionWidget;
class ULCOLocalizationSubsystem;
class ULCOPlayerInteractionComponent;
class ULCOStaminaComponent;
class ULCOStaminaBarWidget;
class ULCOQuickKeyHintWidget;
class UProgressBar;
class UUserWidget;
class UWidget;
class UWorld;

UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOInteractionPromptSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	void NotifyBlockingWidgetVisibilityChanged(UUserWidget* Widget, bool bIsVisible);
	void RefreshInteractionPrompt();

	// 상호작용 문구를 숨겨야 하는 상태인지 (대화 / 인벤토리 등 BlockingWidget, 일시정지, 마우스 커서 표시)
	// 이정표 UI 등 다른 HUD가 같은 기준으로 숨김 처리할 때 사용
	bool IsHUDSuppressed() const { return IsInteractionPromptSuppressed(); }

	// 플레이어가 지금 직접 조작 중인지 (대화 / 인트로·컷신 / UI / 로딩 / 카메라 모드가 아니고 이동·시점 입력이 열려 있음)
	// bAllowCameraMode: 카메라 뷰파인더도 직접 조작으로 봄 (직감 사진 표시용)
	bool IsPlayerInDirectControl(bool bAllowCameraMode = false) const;

private:
	UFUNCTION()
	void HandleFocusChanged(ULCOInteractComponent* NewFocus);

	UFUNCTION()
	void HandleFocusedInteraction(ULCOInteractComponent* Component, AActor* Interactor);

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UFUNCTION()
	void HandleStaminaChanged(int32 CurrentStamina, int32 MaxStamina, float Percent);

	UFUNCTION()
	void HandleSprintStateChanged(bool bIsSprinting);

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	void TryCreateInteractionPrompt(APlayerController* PlayerController);
	void CleanupInteractionPrompt();
	ULCOInteractionWidget* FindExistingInteractionWidget(APlayerController* PlayerController) const;
	void BindToPlayerController(APlayerController* PlayerController);
	void UnbindFromPlayerController();
	void BindToPawn(APawn* Pawn);
	void UnbindFromInteractionComponent();
	void BindToStaminaOwner(ALCOPlayerCharacter* Character);
	void UnbindFromStaminaOwner();
	void BindToFocusedInteractComponent(ULCOInteractComponent* InteractComponent);
	void UnbindFromFocusedInteractComponent();
	void EnsureStaminaBarWidget();
	void RefreshStaminaBar();
	void UpdateStaminaBar(int32 CurrentStamina, int32 MaxStamina, float Percent);
	UProgressBar* FindExistingStaminaBar(APlayerController* PlayerController) const;
	FText GetPromptText(ULCOInteractComponent* FocusedComponent, AActor* Interactor) const;
	ULCOLocalizationSubsystem* GetLocalizationSubsystem() const;
	bool ShouldCreateInteractionPromptForWorld(const UWorld* World) const;
	bool IsInteractionPromptSuppressed() const;
	void TrackBlockingWidget(UUserWidget* Widget);
	void UntrackBlockingWidget(UUserWidget* Widget);
	void CompactBlockingWidgets();

	// HUD 안에 배치한 상호작용 문구 위젯 이름. 이름으로 못 찾으면 LCOInteractionWidget 클래스로 찾음
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Interaction")
	FName InteractionWidgetName = TEXT("WBP_InteractionPrompt");

	// 스태미나 바가 들어 있는 HUD 위젯 블루프린트 에셋 이름. 못 찾으면 플레이어의 모든 위젯에서 StaminaProgressBarName을 찾음
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Stamina")
	FName HudWidgetName = TEXT("WBP_HUD");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Stamina")
	FName StaminaProgressBarName = TEXT("ProgressBar_Stamina");

	// 화면 가운데 조준점 (HudWidgetName 안의 이 이름 위젯). 직접 조작할 때만 보임
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Crosshair")
	FName CrosshairWidgetName = TEXT("Img_Crosshair");

	UPROPERTY(Transient)
	TWeakObjectPtr<UWidget> CrosshairWidget;

	FTSTicker::FDelegateHandle CrosshairTickerHandle;
	float CrosshairSearchCooldown = 0.f;
	bool TickCrosshair(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<ULCOInteractionWidget> InteractionWidget;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> StaminaProgressBar;

	UPROPERTY(Transient)
	TObjectPtr<ULCOStaminaBarWidget> StaminaBarWidget;

	// 평소 왼쪽 아래 [I] 인벤토리 [M] 지도 안내 (조준점과 같은 기준으로 보임)
	UPROPERTY(Transient)
	TObjectPtr<ULCOQuickKeyHintWidget> QuickKeyHintWidget;
	void EnsureQuickKeyHintWidget();

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> BoundPlayerController;

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCOPlayerCharacter> BoundStaminaCharacter;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOStaminaComponent> BoundStaminaComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOPlayerInteractionComponent> BoundInteractionComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOInteractComponent> FocusedInteractionComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOInteractComponent> BoundFocusedInteractComponent;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UUserWidget>> BlockingWidgets;

	float LegacyStaminaSearchCooldown = 0.f;
	double LastStaminaDebugTime = 0.0;
	FString StaminaWidgetStatus = TEXT("NotCreated");
};
