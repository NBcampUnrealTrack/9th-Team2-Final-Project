#include "Core/LCOGameSettingsSubsystem.h"
#include "Core/LCONavigationConfig.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "LastCheckOut.h"
#include "Core/LCOGameSettingsSaveGame.h"
#include "Player/LCOPlayerCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "GameplayTagContainer.h"
#include "HAL/IConsoleManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "GameFramework/GameModeBase.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/TextureLODSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DefaultValueHelper.h"
#include "Engine/TextureCube.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "RHIGlobals.h"
#include "Misc/ScopeExit.h"
#include "RHI.h"

namespace
{
	constexpr int32 CurrentGraphicsPresetVersion = 1;
	const TCHAR* GetGraphicsPresetName(int32 Preset);
	void SetPresetCVar(const TCHAR* Name, float Value);
	void SetPresetCVar(const TCHAR* Name, int32 Value);
	// 키 설정은 첫 번째 칸(First Slot)만 사용
	constexpr EPlayerMappableKeySlot KeyMappingSlot = EPlayerMappableKeySlot::First;

	// 설정창에 표시할 순서 (IA / IMC의 Player Mappable Key Settings Name)
	const TArray<FName>& GetRemappableKeyNames()
	{
		static const TArray<FName> Names =
		{
			TEXT("Move_Forward"),
			TEXT("Move_Backward"),
			TEXT("Move_Left"),
			TEXT("Move_Right"),
			TEXT("Sprint"),
			TEXT("Crouch"),
			TEXT("Interact"),
			TEXT("Cancel"),
			TEXT("Sense"),
			TEXT("Capture"),
			TEXT("Inventory"),
			TEXT("Notebook"),
			TEXT("QuickSlot")
		};
		return Names;
	}
}

const FString ULCOGameSettingsSubsystem::SettingsSlotName(TEXT("LCO_Settings"));

void ULCOGameSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LoadSettings();
	InitializeGraphicsPresets();
	CaptureStartupRestartGraphics();
	ApplyBrightness();
	ApplyMotionBlur();

	// 저장된 그래픽 품질 프리셋 적용 (그룹 + 세부 CVar)
	RestoreGraphicsPresetOnStartup();

	// 게임 시작 시 적용된 그래픽 값 = 확정 값 (확인 창 되돌리기 기준)
	CaptureConfirmedGraphics();

	// 맵마다 새로 생기는 PlayerCameraManager에 카메라 흔들림 설정 적용
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ThisClass::HandleGameModePostLogin);
}

void ULCOGameSettingsSubsystem::Deinitialize()
{
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	PostLoginHandle.Reset();

	Super::Deinitialize();
}

void ULCOGameSettingsSubsystem::HandleGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// 다른 게임 인스턴스(PIE 여러 창 등)의 로그인은 무시
	if (!NewPlayer || !NewPlayer->IsLocalController() || NewPlayer->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// The local player is now available, including when starting directly in the main menu.
	FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
	ApplyCameraShakeSetting(NewPlayer);

	// 이후 캐릭터가 바뀔 때(리스폰 등)도 헤드밥 규칙 적용
	NewPlayer->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
}

void ULCOGameSettingsSubsystem::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (APlayerController* PC = NewPawn ? Cast<APlayerController>(NewPawn->GetController()) : nullptr)
	{
		ApplyCameraShakeSetting(PC);
	}
}

void ULCOGameSettingsSubsystem::ApplyHeadBobSetting(ALCOPlayerCharacter* Player, bool bShakeEnabled) const
{
	if (!Player)
	{
		return;
	}

	// 다른 캐릭터(맵 이동·리스폰으로 새로 생김)면 기억한 값은 버리고 새 캐릭터 기준으로
	if (HeadBobOverrideCharacter.Get() != Player)
	{
		HeadBobOverrideCharacter = Player;
		bHeadBobOverridden = false;
	}

	const bool bBefore = Player->IsHeadBobEnabled();
	if (!bShakeEnabled)
	{
		// 처음 끌 때만 원래 값(캐릭터 BP 설정)을 기억
		if (!bHeadBobOverridden)
		{
			bSavedHeadBobEnabled = bBefore;
			bHeadBobOverridden = true;
		}
		Player->SetHeadBobEnabled(false);
	}
	else if (bHeadBobOverridden)
	{
		// 무조건 켜지 않고 기억한 원래 값으로 복원
		Player->SetHeadBobEnabled(bSavedHeadBobEnabled);
		bHeadBobOverridden = false;
	}

	// Log Test (화면 흔들림 확인용)
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] HeadBob: Player=%s Shake=%s Before=%s After=%s SavedOriginal=%s"),
		*GetNameSafe(Player), bShakeEnabled ? TEXT("on") : TEXT("off"),
		bBefore ? TEXT("true") : TEXT("false"), Player->IsHeadBobEnabled() ? TEXT("true") : TEXT("false"),
		bSavedHeadBobEnabled ? TEXT("true") : TEXT("false"));
}

// 그래픽

UGameUserSettings* ULCOGameSettingsSubsystem::GetEngineSettings()
{
	return GEngine ? GEngine->GetGameUserSettings() : nullptr;
}

EWindowMode::Type ULCOGameSettingsSubsystem::GetWindowMode() const
{
	const UGameUserSettings* EngineSettings = GetEngineSettings();
	return EngineSettings ? EngineSettings->GetFullscreenMode() : EWindowMode::Windowed;
}

void ULCOGameSettingsSubsystem::SetWindowMode(EWindowMode::Type Mode)
{
	if (UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		EngineSettings->SetFullscreenMode(Mode);
	}
}

TArray<FIntPoint> ULCOGameSettingsSubsystem::GetSupportedResolutions() const
{
	TArray<FIntPoint> Resolutions;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	return Resolutions;
}

FIntPoint ULCOGameSettingsSubsystem::GetResolution() const
{
	const UGameUserSettings* EngineSettings = GetEngineSettings();
	return EngineSettings ? EngineSettings->GetScreenResolution() : FIntPoint::ZeroValue;
}

void ULCOGameSettingsSubsystem::SetResolution(FIntPoint Resolution)
{
	if (UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		EngineSettings->SetScreenResolution(Resolution);
	}
}

void ULCOGameSettingsSubsystem::SetGraphicsPreset(int32 Preset)
{
	PendingGraphicsPreset = FMath::Clamp(Preset, 0, NumGraphicsPresets - 1);
	ApplyPresetToEngineSettings(PendingGraphicsPreset);
}

int32 ULCOGameSettingsSubsystem::GetMaxTextureSizeForPreset(int32 Preset) const
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	return Data ? Data->MaxTextureSize : 0;
}

bool ULCOGameSettingsSubsystem::IsVSyncEnabled() const
{
	const UGameUserSettings* EngineSettings = GetEngineSettings();
	return EngineSettings ? EngineSettings->IsVSyncEnabled() : false;
}

void ULCOGameSettingsSubsystem::SetVSyncEnabled(bool bEnable)
{
	if (UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		EngineSettings->SetVSyncEnabled(bEnable);
	}
}

float ULCOGameSettingsSubsystem::GetFrameRateLimit() const
{
	const UGameUserSettings* EngineSettings = GetEngineSettings();
	return EngineSettings ? EngineSettings->GetFrameRateLimit() : 0.f;
}

void ULCOGameSettingsSubsystem::SetFrameRateLimit(float Limit)
{
	if (UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		EngineSettings->SetFrameRateLimit(FMath::Max(Limit, 0.f));
	}
}

void ULCOGameSettingsSubsystem::ApplyGraphicsSettings()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] ApplyGraphicsSettings: GameUserSettings not found"));
		return;
	}

	// 적용 + GameUserSettings.ini 저장 (명령줄 옵션은 무시)
	RestoreCSMMaxCascadesOverride();
	EngineSettings->ApplySettings(false);
	EngineSettings->ConfirmVideoMode();
	ApplyPresetCVars(PendingGraphicsPreset);
	ApplySuperLowestMotionBlur();
	CaptureConfirmedGraphics();
	bWaitingGraphicsConfirm = false;
	bGraphicsConfirmChangedMotionBlur = false;

	// 품질 프리셋 확정 + 저장
	ConfirmedGraphicsPreset = PendingGraphicsPreset;
	if (Settings)
	{
		Settings->GraphicsPreset = ConfirmedGraphicsPreset;
		SaveSettings();
	}
	SaveRestartGraphicsSettings(ConfirmedGraphicsPreset);

	// Log Test
	const FIntPoint Resolution = EngineSettings->GetScreenResolution();
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ApplyGraphicsSettings: %dx%d, Mode = %d, Preset = %d"),
		Resolution.X, Resolution.Y, static_cast<int32>(EngineSettings->GetFullscreenMode()), ConfirmedGraphicsPreset);
	LogAppliedGraphics(TEXT("ApplyGraphicsSettings"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::RevertGraphicsSettings()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings)
	{
		return;
	}

	// 아직 적용하지 않은 변경을 버리고 ini에 저장된 값으로 되돌림
	EngineSettings->LoadSettings(true);
	PendingGraphicsPreset = ConfirmedGraphicsPreset;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] RevertGraphicsSettings"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ApplyGraphicsSettingsForConfirm()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] ApplyGraphicsSettingsForConfirm: GameUserSettings not found"));
		return;
	}

	// 화면에만 적용 (ApplySettings와 달리 GameUserSettings.ini에 저장하지 않음)
	bMotionBlurBeforeGraphicsConfirm = IsMotionBlurEnabled();
	bGraphicsConfirmChangedMotionBlur = PendingGraphicsPreset == 0 && bMotionBlurBeforeGraphicsConfirm;
	EngineSettings->ApplyResolutionSettings(false);
	RestoreCSMMaxCascadesOverride();
	EngineSettings->ApplyNonResolutionSettings();
	ApplyPresetCVars(PendingGraphicsPreset);
	ApplySuperLowestMotionBlur();
	bWaitingGraphicsConfirm = true;

	// Log Test
	const FIntPoint Resolution = EngineSettings->GetScreenResolution();
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ApplyGraphicsSettingsForConfirm: %dx%d, Mode = %d, Preset = %d (waiting confirm)"),
		Resolution.X, Resolution.Y, static_cast<int32>(EngineSettings->GetFullscreenMode()), PendingGraphicsPreset);
	LogAppliedGraphics(TEXT("ApplyGraphicsSettingsForConfirm"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ConfirmGraphicsSettings()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings || !bWaitingGraphicsConfirm)
	{
		return;
	}

	// 지금 화면 값을 확정 + 저장
	EngineSettings->ConfirmVideoMode();
	EngineSettings->SaveSettings();
	CaptureConfirmedGraphics();
	bWaitingGraphicsConfirm = false;
	bGraphicsConfirmChangedMotionBlur = false;

	// 품질 프리셋 확정 + 저장
	ConfirmedGraphicsPreset = PendingGraphicsPreset;
	if (Settings)
	{
		Settings->GraphicsPreset = ConfirmedGraphicsPreset;
		SaveSettings();
	}
	SaveRestartGraphicsSettings(ConfirmedGraphicsPreset);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ConfirmGraphicsSettings: %dx%d, Mode = %d, Preset = %d (saved)"),
		ConfirmedResolution.X, ConfirmedResolution.Y, static_cast<int32>(ConfirmedWindowMode), ConfirmedGraphicsPreset);

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::RevertAppliedGraphicsSettings()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings || !bWaitingGraphicsConfirm)
	{
		return;
	}

	// 직전 확정 값으로 되돌려 다시 적용 + 저장
	EngineSettings->SetFullscreenMode(ConfirmedWindowMode);
	EngineSettings->SetScreenResolution(ConfirmedResolution);
	PendingGraphicsPreset = ConfirmedGraphicsPreset;
	ApplyPresetToEngineSettings(ConfirmedGraphicsPreset);
	EngineSettings->SetVSyncEnabled(bConfirmedVSync);
	EngineSettings->SetFrameRateLimit(ConfirmedFrameRateLimit);
	RestoreCSMMaxCascadesOverride();
	EngineSettings->ApplySettings(false);
	EngineSettings->ConfirmVideoMode();
	ApplyPresetCVars(ConfirmedGraphicsPreset);
	if (Settings && bGraphicsConfirmChangedMotionBlur)
	{
		Settings->bMotionBlur = bMotionBlurBeforeGraphicsConfirm;
		ApplyMotionBlur();
		SaveSettings();
	}
	bGraphicsConfirmChangedMotionBlur = false;
	bWaitingGraphicsConfirm = false;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] RevertAppliedGraphicsSettings: back to %dx%d, Mode = %d, Preset = %d"),
		ConfirmedResolution.X, ConfirmedResolution.Y, static_cast<int32>(ConfirmedWindowMode), ConfirmedGraphicsPreset);
	LogAppliedGraphics(TEXT("RevertAppliedGraphicsSettings"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::CaptureConfirmedGraphics()
{
	if (const UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		ConfirmedWindowMode = EngineSettings->GetFullscreenMode();
		ConfirmedResolution = EngineSettings->GetScreenResolution();
		bConfirmedVSync = EngineSettings->IsVSyncEnabled();
		ConfirmedFrameRateLimit = EngineSettings->GetFrameRateLimit();
	}
}

// ---------- 그래픽 품질 프리셋 ----------

namespace
{
	const TCHAR* GraphicsPresetNames[] = { TEXT("SuperLowest"), TEXT("Lowest"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };

	const TCHAR* GetGraphicsPresetName(int32 Preset)
	{
		return (Preset >= 0 && Preset < static_cast<int32>(UE_ARRAY_COUNT(GraphicsPresetNames))) ? GraphicsPresetNames[Preset] : TEXT("Invalid");
	}

	// 그룹이 설정한 값을 같은 우선순위(Scalability)로 덮어씀 → 낮은 우선순위 경고 없이 마지막에 쓴 값이 유지됨
	void SetPresetCVar(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByScalability);
		}
		else
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] CVar not found: %s"), Name);
		}
	}

	void SetPresetCVar(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByScalability);
		}
		else
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] CVar not found: %s"), Name);
		}
	}

	FString GetCVarString(const TCHAR* Name)
	{
		const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name);
		return CVar ? CVar->GetString() : FString(TEXT("(none)"));
	}

	FLCOGraphicsPreset MakePreset(float ScreenPercentage, int32 ViewDistance, int32 AntiAliasing, int32 Shadow, int32 GI, int32 Reflection,
		int32 PostProcess, int32 Effects, int32 Foliage, int32 Shading, float StreamingBoost, int32 PoolSize, int32 Anisotropy,
		float FoliageDensity, float GrassDensity, float ViewDistanceScale, int32 MaxTextureSize)
	{
		FLCOGraphicsPreset Preset;
		Preset.ScreenPercentage = ScreenPercentage;
		Preset.ViewDistanceQuality = ViewDistance;
		Preset.AntiAliasingQuality = AntiAliasing;
		Preset.ShadowQuality = Shadow;
		Preset.GlobalIlluminationQuality = GI;
		Preset.ReflectionQuality = Reflection;
		Preset.PostProcessQuality = PostProcess;
		Preset.TextureQuality = 3;
		Preset.EffectsQuality = Effects;
		Preset.FoliageQuality = Foliage;
		Preset.ShadingQuality = Shading;
		Preset.StreamingBoost = StreamingBoost;
		Preset.StreamingPoolSize = PoolSize;
		Preset.MaxAnisotropy = Anisotropy;
		Preset.FoliageDensityScale = FoliageDensity;
		Preset.GrassDensityScale = GrassDensity;
		Preset.ViewDistanceScale = ViewDistanceScale;
		Preset.MaxTextureSize = MaxTextureSize;
		return Preset;
	}
}

void ULCOGameSettingsSubsystem::InitializeGraphicsPresets()
{
	// 창밖 풍경 / 아이콘 그룹은 일반 텍스처 상한 대상에서 분리한다. ini에 중복 지정돼도 전용 상한만 사용한다.
	TextureSizeLimitGroups.RemoveAll([this](const FString& Group)
	{
		const FName GroupName(*Group);
		return GroupName == WindowViewTextureGroup || GroupName == IconTextureGroup;
	});

	// 동적 해상도 범위가 ini에 없으면 프리셋 번호별 기본값 (0 저사양 모드 = 끔 / 1~2 매우 낮음·낮음 = 65~90 / 3~5 = 70~100)
	ON_SCOPE_EXIT
	{
		for (int32 Index = 0; Index < GraphicsPresets.Num(); ++Index)
		{
			FLCOGraphicsPreset& Preset = GraphicsPresets[Index];
			if (Preset.DynamicResMinPercentage > 0.f || Index == 0)
			{
				continue;
			}
			Preset.DynamicResMinPercentage = Index <= 2 ? 65.f : 70.f;
			Preset.DynamicResMaxPercentage = Index <= 2 ? 90.f : 100.f;
		}
		// 루멘 씬 갱신 분산: 매우 낮음(1) / 낮음(2)만 (보통 이상, 저사양 모드는 그대로)
		for (int32 Index = 1; Index <= 2 && Index < GraphicsPresets.Num(); ++Index)
		{
			FLCOGraphicsPreset& Preset = GraphicsPresets[Index];
			if (Preset.LumenDirectLightingUpdateFactor > 0 || Preset.LumenRadiosityUpdateFactor > 0 || Preset.LumenCardCaptureRefreshFraction > 0.f)
			{
				continue;
			}
			Preset.LumenDirectLightingUpdateFactor = Index == 1 ? 64 : 32;
			Preset.LumenRadiosityUpdateFactor = Index == 1 ? 128 : 64;
			Preset.LumenCardCaptureRefreshFraction = Index == 1 ? 0.03f : 0.05f;
		}
	};

	if (GraphicsPresets.Num() == NumGraphicsPresets)
	{
		return;
	}

	UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] GraphicsPresets in DefaultGame.ini = %d (need %d). Using code defaults"),
		GraphicsPresets.Num(), NumGraphicsPresets);

	// 해상도% / 시야 / AA / 그림자 / GI / 반사 / 후처리 / 효과 / 식생 / 셰이딩 / 스트리밍 Boost / 풀(MB) / 비등방 / 식생 밀도 / 풀 밀도 / 시야 거리 / 텍스처 상한
	GraphicsPresets.Reset();
	GraphicsPresets.Add(MakePreset(70.f,  1, 2, 1, 1, 1, 0, 0, 1, 2, 0.7f, 500,  2, 0.3f,  0.3f,  0.5f, 1024));	// 최저
	GraphicsPresets.Add(MakePreset(90.f,  1, 2, 1, 1, 1, 1, 1, 1, 2, 1.f,  600,  4, 0.5f,  0.5f,  0.7f, 1024));	// 낮음
	GraphicsPresets.Add(MakePreset(100.f, 2, 2, 1, 1, 1, 2, 2, 2, 2, 1.f,  800,  4, 0.7f,  0.7f,  0.8f, 2048));	// 중간
	GraphicsPresets.Add(MakePreset(100.f, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1.f,  1000, 8, 0.85f, 0.85f, 0.9f, 2048));	// 높음
	GraphicsPresets.Add(MakePreset(100.f, 3, 3, 2, 3, 3, 3, 3, 3, 3, 1.f,  -1,   8, 1.f,   1.f,   1.f,  0));		// 최고
	for (FLCOGraphicsPreset& Preset : GraphicsPresets)
	{
		Preset.WindowViewMaxSize = 2048;
	}
	GraphicsPresets[0].WindowViewMaxSize = 1024;
	GraphicsPresets[0].IconMaxSize = 1024;
	GraphicsPresets[0].VirtualTexturePoolSizeScale = 0.5f;
	GraphicsPresets[0].DistanceFieldAtlasMaxSizeZ = 8;
	FLCOGraphicsPreset SuperLowest = GraphicsPresets[0];
	SuperLowest.ScreenPercentage = 60.f;
	SuperLowest.GlobalIlluminationQuality = 0;
	SuperLowest.ReflectionQuality = 1;
	SuperLowest.PostProcessQuality = 0;
	SuperLowest.EffectsQuality = 0;
	SuperLowest.MaxTextureSize = 512;
	SuperLowest.AntiAliasingMethod = 1;
	SuperLowest.UpscaleQuality = 3;
	SuperLowest.bNanite = false;
	SuperLowest.NaniteStreamingPoolSizeMB = 128;
	SuperLowest.SkylightIntensityMultiplier = 0.3f;
	SuperLowest.WindowViewMaxSize = 512;
	SuperLowest.IconMaxSize = 512;
	SuperLowest.VSMLocalLodBias = 2;
	SuperLowest.SkeletalMeshLODBias = 1;
	SuperLowest.bHairStrands = false;
	SuperLowest.bPointLightShadows = false;
	SuperLowest.bVirtualShadowMaps = false;
	SuperLowest.CSMMaxCascades = 3;
	SuperLowest.bRayTracing = false;
	GraphicsPresets.Insert(SuperLowest, 0);
}

const FLCOGraphicsPreset* ULCOGameSettingsSubsystem::GetPresetData(int32 Preset) const
{
	return GraphicsPresets.IsValidIndex(Preset) ? &GraphicsPresets[Preset] : nullptr;
}

void ULCOGameSettingsSubsystem::RestoreGraphicsPresetOnStartup()
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	if (!EngineSettings || !Settings)
	{
		return;
	}

	int32 Preset = Settings->GraphicsPreset;
	if (Preset < 0 || Preset >= NumGraphicsPresets)
	{
		if (bSettingsFileLoaded)
		{
			// 기존 사용자: 엔진 전체 품질 0~3 → 낮음~최고 (사용자 지정 -1이면 기본값)
			const int32 OldLevel = EngineSettings->GetOverallScalabilityLevel();
			Preset = OldLevel >= 0 ? FMath::Clamp(OldLevel + 2, 2, NumGraphicsPresets - 1) : DefaultGraphicsPreset;

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Graphics preset migrated: OldQuality = %d -> Preset = %d (%s)"),
				OldLevel, Preset, GetGraphicsPresetName(Preset));
		}
		else
		{
			// 첫 실행에만 하드웨어 지원 여부로 기본 프리셋을 선택한다.
			Preset = GRHISupportsRayTracing ? DefaultGraphicsPreset : 0;
			// 첫 실행 기본 프레임 제한 60 (동적 해상도 목표)
			EngineSettings->SetFrameRateLimit(DefaultFrameRateLimit);

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Graphics preset default: %d (%s)"), Preset, GetGraphicsPresetName(Preset));
		}

		Settings->GraphicsPreset = Preset;
		SaveSettings();
	}

	PendingGraphicsPreset = Preset;
	ConfirmedGraphicsPreset = Preset;

	// GameInstance 초기화 중 월드 로드 전에 적용한다. 런타임 프리셋 변경에는 적용하지 않는다.
	ApplyDistanceFieldAtlasSizeOnStartup(Preset);

	// 엔진 설정 버전 검사를 먼저 끝냄 (버전이 다르면 그룹을 전부 기본값으로 초기화하므로 프리셋보다 먼저)
	EngineSettings->ValidateSettings();

	// 그룹 + 해상도 적용 후 세부 CVar 덮어쓰기
	ApplyPresetToEngineSettings(Preset);
	RestoreCSMMaxCascadesOverride();
	EngineSettings->ApplyNonResolutionSettings();
	EngineSettings->SaveSettings();
	ApplyPresetCVars(Preset);
	ApplyTextureSizeLimit(Preset);
	ApplyWindowViewCubeSizeLimit(Preset);
	SaveRestartGraphicsSettings(Preset);
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Startup restart settings: TextureLimit=%d, WindowViewLimit=%d, IconLimit=%d, Nanite=%d, NanitePool=%d MB, Editor=%s"),
		StartupTextureSizeLimit, StartupWindowViewSizeLimit, StartupIconSizeLimit, StartupNanite, StartupNanitePoolSizeMB, GIsEditor ? TEXT("true (restart settings skipped)") : TEXT("false"));

	LogAppliedGraphics(TEXT("Startup"));
}

void ULCOGameSettingsSubsystem::ApplyPresetToEngineSettings(int32 Preset) const
{
	UGameUserSettings* EngineSettings = GetEngineSettings();
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (!EngineSettings || !Data)
	{
		return;
	}

	EngineSettings->SetViewDistanceQuality(Data->ViewDistanceQuality);
	EngineSettings->SetAntiAliasingQuality(Data->AntiAliasingQuality);
	EngineSettings->SetShadowQuality(Data->ShadowQuality);
	EngineSettings->SetGlobalIlluminationQuality(Data->GlobalIlluminationQuality);
	EngineSettings->SetReflectionQuality(Data->ReflectionQuality);
	EngineSettings->SetPostProcessingQuality(Data->PostProcessQuality);
	EngineSettings->SetTextureQuality(Data->TextureQuality);
	EngineSettings->SetVisualEffectQuality(Data->EffectsQuality);
	EngineSettings->SetFoliageQuality(Data->FoliageQuality);
	EngineSettings->SetShadingQuality(Data->ShadingQuality);
	EngineSettings->SetResolutionScaleValueEx(Data->ScreenPercentage);
}

void ULCOGameSettingsSubsystem::ApplyPresetCVars(int32 Preset) const
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (!Data)
	{
		return;
	}

	SetPresetCVar(TEXT("r.ScreenPercentage"), Data->ScreenPercentage);
	SetPresetCVar(TEXT("r.Streaming.Boost"), Data->StreamingBoost);
	SetPresetCVar(TEXT("r.Streaming.PoolSize"), Data->StreamingPoolSize);
	SetPresetCVar(TEXT("r.VT.PoolSizeScale"), Data->VirtualTexturePoolSizeScale);
	SetPresetCVar(TEXT("r.HairStrands.Strands"), Data->bHairStrands ? 1 : 0);
	SetPresetCVar(TEXT("r.AllowPointLightCubemapShadows"), Data->bPointLightShadows ? 1 : 0);
	AppliedGraphicsPreset = Preset;
	ApplyDynamicResolution(Preset);
	// DefaultEngine.ini의 프로젝트 설정 우선순위가 있어도 선택한 프리셋을 반영한다.
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
	{
		CVar->SetWithCurrentPriority(Data->bVirtualShadowMaps ? 1 : 0);
	}
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable")))
	{
		CVar->SetWithCurrentPriority(Data->bRayTracing ? 1 : 0);
	}
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MegaLights.EnableForProject")))
	{
		if (!Data->bRayTracing)
		{
			// 반복 적용 시에도 비활성화하기 전의 프로젝트 값을 유지한다.
			if (!MegaLightsBeforeRayTracingOverride.IsSet()) MegaLightsBeforeRayTracingOverride = CVar->GetInt();
			CVar->SetWithCurrentPriority(0);
		}
		else if (MegaLightsBeforeRayTracingOverride.IsSet())
		{
			CVar->SetWithCurrentPriority(MegaLightsBeforeRayTracingOverride.GetValue());
			MegaLightsBeforeRayTracingOverride.Reset();
		}
	}
	// 모든 호출 경로에서 엔진의 스케일러빌리티 적용 이후에 덮어쓴다.
	// 0인 프리셋으로 전환 / 취소하면 직전에 적용된 스케일러빌리티 값을 유지한다.
	if (Data->CSMMaxCascades > 0)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.CSM.MaxCascades")))
		{
			if (!CSMMaxCascadesBeforeOverride.IsSet()) CSMMaxCascadesBeforeOverride = CVar->GetInt();
			CVar->SetWithCurrentPriority(Data->CSMMaxCascades);
		}
	}
	// 루멘 씬 갱신 분산 (CSM과 같은 방식: 0이면 스케일러빌리티 값 유지, 다른 프리셋으로 바꾸면 복구)
	if (Data->LumenDirectLightingUpdateFactor > 0)
	{
		ApplyLumenOverride(TEXT("r.LumenScene.DirectLighting.UpdateFactor"), FString::FromInt(Data->LumenDirectLightingUpdateFactor));
	}
	if (Data->LumenRadiosityUpdateFactor > 0)
	{
		ApplyLumenOverride(TEXT("r.LumenScene.Radiosity.UpdateFactor"), FString::FromInt(Data->LumenRadiosityUpdateFactor));
	}
	if (Data->LumenCardCaptureRefreshFraction > 0.f)
	{
		ApplyLumenOverride(TEXT("r.LumenScene.SurfaceCache.CardCaptureRefreshFraction"), FString::SanitizeFloat(Data->LumenCardCaptureRefreshFraction));
	}
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings]   lumen: DirectLighting.UpdateFactor = %s, Radiosity.UpdateFactor = %s, CardCaptureRefreshFraction = %s"),
		*GetCVarString(TEXT("r.LumenScene.DirectLighting.UpdateFactor")), *GetCVarString(TEXT("r.LumenScene.Radiosity.UpdateFactor")),
		*GetCVarString(TEXT("r.LumenScene.SurfaceCache.CardCaptureRefreshFraction")));
	SetPresetCVar(TEXT("r.MaxAnisotropy"), Data->MaxAnisotropy);
	SetPresetCVar(TEXT("foliage.DensityScale"), Data->FoliageDensityScale);
	SetPresetCVar(TEXT("grass.DensityScale"), Data->GrassDensityScale);
	SetPresetCVar(TEXT("r.ViewDistanceScale"), Data->ViewDistanceScale);
	SetPresetCVar(TEXT("r.SkylightIntensityMultiplier"), Data->SkylightIntensityMultiplier);
	// 프로젝트 / SystemSettings 우선순위가 있어도 선택한 프리셋의 값을 즉시 반영한다.
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		CVar->SetWithCurrentPriority(Data->AntiAliasingMethod);
	}
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Upscale.Quality")))
	{
		CVar->SetWithCurrentPriority(Data->UpscaleQuality);
	}
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.ResolutionLodBiasLocal")))
	{
		CVar->SetWithCurrentPriority(Data->VSMLocalLodBias);
	}
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SkeletalMeshLODBias")))
	{
		CVar->SetWithCurrentPriority(Data->SkeletalMeshLODBias);
	}
	if (!GIsEditor)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite")))
		{
			CVar->SetWithCurrentPriority(Data->bNanite ? 1 : 0);
		}
	}
}

void ULCOGameSettingsSubsystem::ApplyLumenOverride(const TCHAR* Name, const FString& Value) const
{
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name);
	if (!CVar)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] CVar not found: %s"), Name);
		return;
	}
	if (!LumenBeforeOverride.Contains(Name))
	{
		LumenBeforeOverride.Add(Name, CVar->GetString());
	}
	CVar->SetWithCurrentPriority(*Value);
}

void ULCOGameSettingsSubsystem::RestoreCSMMaxCascadesOverride() const
{
	// 루멘 덮어쓰기도 같은 시점에 복구 (스케일러빌리티 재적용 전)
	for (const TPair<FString, FString>& Entry : LumenBeforeOverride)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(*Entry.Key))
		{
			CVar->SetWithCurrentPriority(*Entry.Value);
		}
	}
	LumenBeforeOverride.Reset();

	if (!CSMMaxCascadesBeforeOverride.IsSet()) return;
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.CSM.MaxCascades")))
	{
		CVar->SetWithCurrentPriority(CSMMaxCascadesBeforeOverride.GetValue());
	}
	CSMMaxCascadesBeforeOverride.Reset();
}

void ULCOGameSettingsSubsystem::ApplyTextureSizeLimit(int32 Preset)
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (GIsEditor || !Data)
	{
		return;
	}

	UDeviceProfile* Profile = UDeviceProfileManager::Get().GetActiveProfile();
	UTextureLODSettings* LODSettings = Profile ? Profile->GetTextureLODSettings() : nullptr;
	if (!LODSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] TextureSizeLimit: active device profile not found"));
		return;
	}
	StartupTextureSizeLimit = bApplyTextureSizeLimit ? FMath::Max(0, Data->MaxTextureSize) : 0;
	StartupWindowViewSizeLimit = FMath::Max(0, Data->WindowViewMaxSize);
	StartupIconSizeLimit = FMath::Max(0, Data->IconMaxSize);
	for (int32 Index = 0; Index < TEXTUREGROUP_MAX; ++Index)
	{
		const TextureGroup GroupID = static_cast<TextureGroup>(Index);
		const FString Name = StaticEnum<TextureGroup>()->GetNameStringByValue(Index);
		const FName GroupName(*Name);
		const bool bWindowViewGroup = GroupName == WindowViewTextureGroup;
		const bool bIconGroup = GroupName == IconTextureGroup;
		// 전용 그룹은 일반 예외 목록과 무관하게 각각의 전용 상한만 적용한다.
		// 다른 그룹의 UI / 중요 텍스처 예외는 그대로 유지한다.
		if (!bWindowViewGroup && !bIconGroup && (!TextureSizeLimitGroups.Contains(Name) || TextureSizeLimitExemptGroups.Contains(Name))) continue;
		const int32 SizeLimit = bWindowViewGroup ? StartupWindowViewSizeLimit
			: bIconGroup ? StartupIconSizeLimit : StartupTextureSizeLimit;
		FTextureLODGroup& Group = LODSettings->GetTextureLODGroup(GroupID);
		StartupBaseTextureGroupSizes.Add(FName(*Name), Group.MaxLODSize);
		if (SizeLimit > 0)
		{
			Group.MaxLODSize = FMath::Min(Group.MaxLODSize, SizeLimit);
			// SetupGroup를 다시 부르면 메모리 버킷 / 품질 설정이 상한을 덮어쓰므로 파생 값만 갱신한다.
			Group.MaxLODMipCount = FMath::CeilLogTwo(Group.MaxLODSize);
		}
		StartupAppliedTextureGroupSizes.Add(FName(*Name), Group.MaxLODSize);
		UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Startup TextureSizeLimit: Profile=%s, Group=%s, MaxLODSize=%d (base=%d)"),
			*Profile->GetName(), *Name, Group.MaxLODSize, StartupBaseTextureGroupSizes.FindChecked(FName(*Name)));
	}
}

void ULCOGameSettingsSubsystem::ApplyWindowViewCubeSizeLimit(int32 Preset)
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (GIsEditor || !Data || Data->WindowViewMaxSize <= 0) return;

	LoadedWindowViewCube = WindowViewCubeTexture.LoadSynchronous();
	UTextureCube* Cube = LoadedWindowViewCube;
	if (!Cube || FName(*StaticEnum<TextureGroup>()->GetNameStringByValue(Cube->LODGroup)) != WindowViewTextureGroup)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] WindowView cube missing or in an unexpected texture group: %s"),
			*WindowViewCubeTexture.ToSoftObjectPath().ToString());
		return;
	}

	FTexturePlatformData* PlatformData = Cube->GetPlatformData();
	if (!PlatformData || PlatformData->Mips.IsEmpty()) return;

	// UE 5.8 FTextureCubeResource는 LODBias / MaxLODSize를 사용하지 않고
	// PlatformData의 크기와 전체 밉으로 RHI 리소스를 생성한다.
	const int32 FirstMipTailIndex = PlatformData->Mips.Num() - FMath::Max(1, PlatformData->GetNumMipsInTail());
	int32 FirstMip = 0;
	while (FirstMip < FirstMipTailIndex
		&& (PlatformData->Mips[FirstMip].SizeX > Data->WindowViewMaxSize
			|| PlatformData->Mips[FirstMip].SizeY > Data->WindowViewMaxSize))
	{
		++FirstMip;
	}
	if (PlatformData->Mips[FirstMip].SizeX > Data->WindowViewMaxSize
		|| PlatformData->Mips[FirstMip].SizeY > Data->WindowViewMaxSize)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] WindowView cube has no usable mip within limit %d: %s"),
			Data->WindowViewMaxSize, *Cube->GetPathName());
		return;
	}
	if (FirstMip == 0) return;

	const int32 OriginalSize = PlatformData->SizeX;
	// InitRHI가 참조하는 PlatformData를 바꾸기 전에 이전 리소스 해제를 완료한다.
	Cube->ReleaseResource();
	FlushRenderingCommands();
	PlatformData->SizeX = PlatformData->Mips[FirstMip].SizeX;
	PlatformData->SizeY = PlatformData->Mips[FirstMip].SizeY;
	PlatformData->Mips.RemoveAt(0, FirstMip);
	Cube->UpdateResource();
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Startup WindowView cube: %s, %d -> %d, dropped %d mips"),
		*Cube->GetPathName(), OriginalSize, PlatformData->SizeX, FirstMip);
}

void ULCOGameSettingsSubsystem::ApplyDistanceFieldAtlasSizeOnStartup(int32 Preset)
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (GIsEditor || !Data) return;

	IConsoleVariable* AtlasSize = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DistanceFields.BrickAtlasMaxSizeZ"));
	if (!AtlasSize)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] CVar not found: r.DistanceFields.BrickAtlasMaxSizeZ"));
		return;
	}

	DefaultDistanceFieldAtlasMaxSizeZ = AtlasSize->GetInt();
	if (Data->DistanceFieldAtlasMaxSizeZ > 0)
	{
		AtlasSize->SetWithCurrentPriority(Data->DistanceFieldAtlasMaxSizeZ);
	}
	StartupDistanceFieldAtlasMaxSizeZ = AtlasSize->GetInt();
	bStartupDistanceFieldAtlasCaptured = true;
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Startup DistanceFieldAtlasMaxSizeZ=%d (base=%d)"),
		StartupDistanceFieldAtlasMaxSizeZ, DefaultDistanceFieldAtlasMaxSizeZ);
}

void ULCOGameSettingsSubsystem::CaptureStartupRestartGraphics()
{
	if (GIsEditor) return;
	if (IConsoleVariable* Nanite = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite")))
	{
		StartupNanite = Nanite->GetInt();
	}
	if (IConsoleVariable* Pool = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite.Streaming.StreamingPoolSize")))
	{
		StartupNanitePoolSizeMB = Pool->GetInt();
		DefaultNanitePoolSizeMB = StartupNanitePoolSizeMB;
		int32 SavedPoolOverride = 0;
		// 사용자 오버라이드가 없으면 디바이스 프로파일 등을 포함한 시작 값을 기본값으로 유지한다.
		if (GConfig && GConfig->GetInt(TEXT("SystemSettings"), TEXT("r.Nanite.Streaming.StreamingPoolSize"), SavedPoolOverride, GEngineIni)
			&& !FDefaultValueHelper::ParseInt(Pool->GetDefaultValue(), DefaultNanitePoolSizeMB))
		{
			DefaultNanitePoolSizeMB = StartupNanitePoolSizeMB;
		}
	}
	bStartupRestartGraphicsCaptured = true;
}

bool ULCOGameSettingsSubsystem::RequiresGraphicsRestart() const
{
	const FLCOGraphicsPreset* Data = GetPresetData(PendingGraphicsPreset);
	if (GIsEditor || !bStartupRestartGraphicsCaptured || !Data) return false;
	const int32 DesiredAtlasSize = Data->DistanceFieldAtlasMaxSizeZ > 0
		? Data->DistanceFieldAtlasMaxSizeZ : DefaultDistanceFieldAtlasMaxSizeZ;
	if (bStartupDistanceFieldAtlasCaptured && StartupDistanceFieldAtlasMaxSizeZ != DesiredAtlasSize) return true;
	const int32 DesiredPool = Data->NaniteStreamingPoolSizeMB > 0 ? Data->NaniteStreamingPoolSizeMB : DefaultNanitePoolSizeMB;
	if (StartupNanite != (Data->bNanite ? 1 : 0) || StartupNanitePoolSizeMB != DesiredPool) return true;
	const int32 DesiredLimit = bApplyTextureSizeLimit ? FMath::Max(0, Data->MaxTextureSize) : 0;
	for (const auto& Pair : StartupBaseTextureGroupSizes)
	{
		const int32 GroupLimit = Pair.Key == WindowViewTextureGroup ? FMath::Max(0, Data->WindowViewMaxSize)
			: Pair.Key == IconTextureGroup ? FMath::Max(0, Data->IconMaxSize) : DesiredLimit;
		const int32 DesiredSize = GroupLimit > 0 ? FMath::Min(Pair.Value, GroupLimit) : Pair.Value;
		if (StartupAppliedTextureGroupSizes.FindRef(Pair.Key) != DesiredSize) return true;
	}
	return false;
}

void ULCOGameSettingsSubsystem::SaveRestartGraphicsSettings(int32 Preset) const
{
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (GIsEditor || !GConfig || !Data) return;
	const TCHAR* Section = TEXT("SystemSettings");
	// UE의 Engine.ini 저장 허용 목록에 추가해야 패키징 게임에서도 이 섹션이 기록된다.
	GConfig->AddUniqueToSection(TEXT("SectionsToSave"), FName(TEXT("Section")), FString(Section), GEngineIni);
	if (Data->bNanite) GConfig->RemoveKey(Section, TEXT("r.Nanite"), GEngineIni);
	else GConfig->SetInt(Section, TEXT("r.Nanite"), 0, GEngineIni);
	if (Data->NaniteStreamingPoolSizeMB > 0)
	{
		GConfig->SetInt(Section, TEXT("r.Nanite.Streaming.StreamingPoolSize"), Data->NaniteStreamingPoolSizeMB, GEngineIni);
	}
	else GConfig->RemoveKey(Section, TEXT("r.Nanite.Streaming.StreamingPoolSize"), GEngineIni);
	if (!GConfig->Flush(false, GEngineIni))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] Failed to save restart graphics settings: %s"), *GEngineIni);
	}
}

void ULCOGameSettingsSubsystem::ApplySuperLowestMotionBlur()
{
	if (PendingGraphicsPreset == 0 && Settings)
	{
		Settings->bMotionBlur = false;
		ApplyMotionBlur();
	}
}

void ULCOGameSettingsSubsystem::LogAppliedGraphics(const TCHAR* Context) const
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] %s: Preset = %d (%s)"), Context, PendingGraphicsPreset, GetGraphicsPresetName(PendingGraphicsPreset));
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings]   sg: ViewDistance = %s, AA = %s, Shadow = %s, GI = %s, Reflection = %s, PostProcess = %s, Texture = %s, Effects = %s, Foliage = %s, Shading = %s"),
		*GetCVarString(TEXT("sg.ViewDistanceQuality")), *GetCVarString(TEXT("sg.AntiAliasingQuality")), *GetCVarString(TEXT("sg.ShadowQuality")),
		*GetCVarString(TEXT("sg.GlobalIlluminationQuality")), *GetCVarString(TEXT("sg.ReflectionQuality")), *GetCVarString(TEXT("sg.PostProcessQuality")),
		*GetCVarString(TEXT("sg.TextureQuality")), *GetCVarString(TEXT("sg.EffectsQuality")), *GetCVarString(TEXT("sg.FoliageQuality")),
		*GetCVarString(TEXT("sg.ShadingQuality")));
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings]   cvar: ScreenPercentage = %s, Streaming.Boost = %s, Streaming.PoolSize = %s, MaxAnisotropy = %s, foliage.DensityScale = %s, grass.DensityScale = %s, ViewDistanceScale = %s, AllowPointLightCubemapShadows = %s"),
		*GetCVarString(TEXT("r.ScreenPercentage")), *GetCVarString(TEXT("r.Streaming.Boost")), *GetCVarString(TEXT("r.Streaming.PoolSize")),
		*GetCVarString(TEXT("r.MaxAnisotropy")), *GetCVarString(TEXT("foliage.DensityScale")), *GetCVarString(TEXT("grass.DensityScale")),
		*GetCVarString(TEXT("r.ViewDistanceScale")), *GetCVarString(TEXT("r.AllowPointLightCubemapShadows")));
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings]   render: Lumen.DiffuseIndirect.Allow = %s, Lumen.Reflections.Allow = %s, Shadow.Virtual.Enable = %s, AntiAliasingMethod = %s, MipBias = %s"),
		*GetCVarString(TEXT("r.Lumen.DiffuseIndirect.Allow")), *GetCVarString(TEXT("r.Lumen.Reflections.Allow")), *GetCVarString(TEXT("r.Shadow.Virtual.Enable")),
		*GetCVarString(TEXT("r.AntiAliasingMethod")), *GetCVarString(TEXT("r.Streaming.MipBias")));
}

// ---------- 밝기 ----------

float ULCOGameSettingsSubsystem::GetBrightness() const
{
	return Settings ? Settings->Brightness : 2.2f;
}

void ULCOGameSettingsSubsystem::SetBrightness(float Value)
{
	if (!Settings)
	{
		return;
	}

	Settings->Brightness = FMath::Clamp(Value, MinBrightness, MaxBrightness);
	ApplyBrightness();
	SaveSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetBrightness: %.2f"), Settings->Brightness);

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ApplyBrightness() const
{
	if (GEngine && Settings)
	{
		GEngine->DisplayGamma = Settings->Brightness;
	}
}

// ---------- 동적 해상도 ----------

bool ULCOGameSettingsSubsystem::IsDynamicResolutionEnabled() const
{
	return Settings ? Settings->bDynamicResolution : true;
}

void ULCOGameSettingsSubsystem::SetDynamicResolutionEnabled(bool bEnable)
{
	if (!Settings)
	{
		return;
	}

	Settings->bDynamicResolution = bEnable;
	ApplyDynamicResolution(AppliedGraphicsPreset);
	SaveSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetDynamicResolution: %s"), bEnable ? TEXT("true") : TEXT("false"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ApplyDynamicResolution(int32 Preset) const
{
	// - 프레임 제한이 있으면: 그 제한을 목표 프레임 시간으로 DRS (최소 ~ 최대 %)
	// - 프레임 제한이 없으면: 모니터 주사율을 목표로 DRS (주사율은 적용할 때 한 번만 조회)
	// - 토글 끔 / 저사양 모드: DRS 끄고 프리셋 해상도(ScreenPercentage)로 고정 (예전 방식)
	const FLCOGraphicsPreset* Data = GetPresetData(Preset);
	if (!Data)
	{
		return;
	}
	const bool bAllowed = IsDynamicResolutionEnabled() && Data->DynamicResMinPercentage > 0.f;
	const float FrameLimit = GetFrameRateLimit();
	const float TargetFrameRate = FrameLimit > 0.f ? FrameLimit : GetMonitorRefreshRate();
	const bool bDynamic = bAllowed;
	const float MaxPercentage = FMath::Max(Data->DynamicResMaxPercentage, Data->DynamicResMinPercentage);
	if (bDynamic)
	{
		SetPresetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), Data->DynamicResMinPercentage);
		SetPresetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), MaxPercentage);
		SetPresetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), 1000.f / TargetFrameRate);
	}
	SetPresetCVar(TEXT("r.DynamicRes.OperationMode"), bDynamic ? 2 : 0);
	SetPresetCVar(TEXT("r.ScreenPercentage"), Data->ScreenPercentage);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] DynamicResolution: %s (Preset=%d, FrameLimit=%.0f, Target=%.0f fps, Range=%.0f~%.0f%%)"),
		bDynamic ? TEXT("on") : TEXT("off"), Preset, FrameLimit, TargetFrameRate, Data->DynamicResMinPercentage, MaxPercentage);
}

float ULCOGameSettingsSubsystem::GetMonitorRefreshRate()
{
	// 현재 창 해상도와 같은 해상도 중 가장 높은 주사율 (못 찾으면 60)
	FScreenResolutionArray Resolutions;
	if (!RHIGetAvailableResolutions(Resolutions, false))
	{
		return 60.f;
	}
	FIntPoint Current(0, 0);
	if (GEngine && GEngine->GameUserSettings)
	{
		Current = GEngine->GameUserSettings->GetScreenResolution();
	}
	uint32 Best = 0;
	uint32 BestAny = 0;
	for (const FScreenResolutionRHI& Resolution : Resolutions)
	{
		BestAny = FMath::Max(BestAny, Resolution.RefreshRate);
		if (static_cast<int32>(Resolution.Width) == Current.X && static_cast<int32>(Resolution.Height) == Current.Y)
		{
			Best = FMath::Max(Best, Resolution.RefreshRate);
		}
	}
	const uint32 Rate = Best > 0 ? Best : BestAny;
	return Rate >= 30 ? static_cast<float>(Rate) : 60.f;
}

// ---------- 모션 블러 ----------

bool ULCOGameSettingsSubsystem::IsMotionBlurEnabled() const
{
	return Settings ? Settings->bMotionBlur : true;
}

void ULCOGameSettingsSubsystem::SetMotionBlurEnabled(bool bEnable)
{
	if (!Settings)
	{
		return;
	}

	Settings->bMotionBlur = bEnable;
	ApplyMotionBlur();
	SaveSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetMotionBlur: %s"), bEnable ? TEXT("true") : TEXT("false"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ApplyMotionBlur() const
{
	// -1 = 포스트 프로세스 값 사용 / 0 = 끔
	if (IConsoleVariable* MotionBlurAmount = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlur.Amount")))
	{
		MotionBlurAmount->Set(IsMotionBlurEnabled() ? -1.f : 0.f, ECVF_SetByGameSetting);
	}
}

// ---------- 게임플레이 ----------

float ULCOGameSettingsSubsystem::GetLookSensitivity() const
{
	return Settings ? Settings->LookSensitivity : 1.f;
}

void ULCOGameSettingsSubsystem::SetLookSensitivity(float Value)
{
	if (!Settings)
	{
		return;
	}

	Settings->LookSensitivity = FMath::Clamp(Value, MinLookSensitivity, MaxLookSensitivity);
	SaveSettings();

	// 지금 플레이 중이면 바로 적용
	if (ALCOPlayerCharacter* Player = GetCurrentPlayer())
	{
		Player->SetLookSensitivity(Settings->LookSensitivity);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetLookSensitivity: %.2f"), Settings->LookSensitivity);

	OnSettingsChanged.Broadcast();
}

bool ULCOGameSettingsSubsystem::IsInvertLookY() const
{
	return Settings ? Settings->bInvertLookY : false;
}

void ULCOGameSettingsSubsystem::SetInvertLookY(bool bInvert)
{
	if (!Settings)
	{
		return;
	}

	Settings->bInvertLookY = bInvert;
	SaveSettings();

	// 지금 플레이 중이면 바로 적용
	if (ALCOPlayerCharacter* Player = GetCurrentPlayer())
	{
		Player->SetInvertLookY(Settings->bInvertLookY);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetInvertLookY: %s"), bInvert ? TEXT("true") : TEXT("false"));

	OnSettingsChanged.Broadcast();
}

bool ULCOGameSettingsSubsystem::IsGameplayUIHidden() const
{
	return Settings && Settings->bHideGameplayUI;
}

void ULCOGameSettingsSubsystem::SetGameplayUIHidden(bool bHide)
{
	if (Settings && Settings->bHideGameplayUI != bHide)
	{
		Settings->bHideGameplayUI = bHide;
		SaveSettings();
		OnSettingsChanged.Broadcast();
	}
}

bool ULCOGameSettingsSubsystem::UsesGamepadControlHints() const
{
	return Settings && Settings->bUseGamepadControlHints;
}

bool ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(const UObject* WorldContextObject)
{
	const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContextObject);
	const ULCOGameSettingsSubsystem* Settings = GI ? GI->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
	return Settings && Settings->UsesGamepadControlHints();
}

void ULCOGameSettingsSubsystem::SetUseGamepadControlHints(bool bUseGamepad)
{
	if (!Settings || Settings->bUseGamepadControlHints == bUseGamepad) return;
	Settings->bUseGamepadControlHints = bUseGamepad;
	SaveSettings();
	OnSettingsChanged.Broadcast();
	OnControlHintModeChanged.Broadcast();
}

bool ULCOGameSettingsSubsystem::IsCameraShakeEnabled() const
{
	return Settings ? Settings->bCameraShakeEnabled : true;
}

void ULCOGameSettingsSubsystem::SetCameraShakeEnabled(bool bEnable)
{
	if (!Settings)
	{
		return;
	}

	Settings->bCameraShakeEnabled = bEnable;
	SaveSettings();

	// 지금 플레이 중이면 바로 적용
	ApplyCameraShakeSetting();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] SetCameraShakeEnabled: %s"), bEnable ? TEXT("true") : TEXT("false"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ApplyCameraShakeSetting(APlayerController* PlayerController) const
{
	const bool bEnable = IsCameraShakeEnabled();

	auto ApplyTo = [this, bEnable](const APlayerController* PC)
	{
		if (!PC)
		{
			return;
		}

		// 헤드밥 (캐릭터가 아직 없으면 빙의 때 다시 적용됨)
		ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(PC->GetPawn());
		if (!Player)
		{
			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] HeadBob: no LCOPlayerCharacter (Pawn=%s)"), *GetNameSafe(PC->GetPawn()));
		}
		ApplyHeadBobSetting(Player, bEnable);

		APlayerCameraManager* CameraManager = PC->PlayerCameraManager.Get();
		if (!CameraManager)
		{
			return;
		}

		// 엔진 기본 처리기 (APlayerCameraManager::DefaultModifiers에 기본으로 들어 있음)
		UCameraModifier* ShakeModifier = CameraManager->FindCameraModifierByClass(UCameraModifier_CameraShake::StaticClass());
		if (!ShakeModifier)
		{
			return;
		}

		if (bEnable)
		{
			ShakeModifier->EnableModifier();
		}
		else
		{
			// 바로 끔 (진행 중인 흔들림도 즉시 화면에서 사라짐. 다시 켜면 남은 흔들림은 이어서 보임)
			ShakeModifier->DisableModifier(/*bImmediate=*/true);
		}
	};

	if (PlayerController)
	{
		ApplyTo(PlayerController);
		return;
	}

	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		for (const ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
		{
			ApplyTo(LocalPlayer ? LocalPlayer->GetPlayerController(GameInstance->GetWorld()) : nullptr);
		}
	}
}

void ULCOGameSettingsSubsystem::ApplyGameplaySettingsToPlayer(ALCOPlayerCharacter* Player) const
{
	if (!Player || !Settings)
	{
		return;
	}

	Player->SetLookSensitivity(Settings->LookSensitivity);
	Player->SetInvertLookY(Settings->bInvertLookY);
	ApplyCameraShakeSetting(Cast<APlayerController>(Player->GetController()));

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ApplyGameplaySettingsToPlayer: Sensitivity = %.2f, InvertY = %s"),
		Settings->LookSensitivity, Settings->bInvertLookY ? TEXT("true") : TEXT("false"));
}

// ---------- 공통 ----------

void ULCOGameSettingsSubsystem::ResetToDefaults()
{
	ResetGameplayToDefaults();
	ResetGraphicsToDefaults();
	ApplyGraphicsSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ResetToDefaults"));
}

void ULCOGameSettingsSubsystem::ResetGameplayToDefaults()
{
	if (!Settings)
	{
		return;
	}

	const ULCOGameSettingsSaveGame* Defaults = GetDefault<ULCOGameSettingsSaveGame>();
	Settings->LookSensitivity = Defaults->LookSensitivity;
	Settings->bInvertLookY = Defaults->bInvertLookY;
	Settings->bCameraShakeEnabled = Defaults->bCameraShakeEnabled;
	Settings->bHideGameplayUI = Defaults->bHideGameplayUI;
	const bool bHintModeChanged = Settings->bUseGamepadControlHints != Defaults->bUseGamepadControlHints;
	Settings->bUseGamepadControlHints = Defaults->bUseGamepadControlHints;
	SaveSettings();
	if (bHintModeChanged) OnControlHintModeChanged.Broadcast();

	if (ALCOPlayerCharacter* Player = GetCurrentPlayer())
	{
		ApplyGameplaySettingsToPlayer(Player);
	}
	else
	{
		ApplyCameraShakeSetting();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ResetGameplayToDefaults"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::ResetGraphicsToDefaults()
{
	if (!Settings)
	{
		return;
	}

	// 밝기 / 모션 블러: 즉시 적용 + 저장
	const ULCOGameSettingsSaveGame* Defaults = GetDefault<ULCOGameSettingsSaveGame>();
	Settings->Brightness = Defaults->Brightness;
	Settings->bMotionBlur = Defaults->bMotionBlur;
	Settings->bDynamicResolution = Defaults->bDynamicResolution;
	ApplyBrightness();
	ApplyMotionBlur();
	SaveSettings();

	// 화면 모드 / 해상도 / 품질 / 수직 동기화 / 프레임 제한: 값만 바꾸고 Apply 대기
	if (UGameUserSettings* EngineSettings = GetEngineSettings())
	{
		EngineSettings->SetFullscreenMode(EngineSettings->GetDefaultWindowMode());
		EngineSettings->SetScreenResolution(EngineSettings->GetDesktopResolution());
		SetGraphicsPreset(DefaultGraphicsPreset);
		EngineSettings->SetVSyncEnabled(false);
		EngineSettings->SetFrameRateLimit(DefaultFrameRateLimit);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ResetGraphicsToDefaults"));

	OnSettingsChanged.Broadcast();
}

void ULCOGameSettingsSubsystem::LoadSettings()
{
	if (UGameplayStatics::DoesSaveGameExist(SettingsSlotName, SettingsUserIndex))
	{
		Settings = Cast<ULCOGameSettingsSaveGame>(UGameplayStatics::LoadGameFromSlot(SettingsSlotName, SettingsUserIndex));
	}
	bSettingsFileLoaded = Settings != nullptr;

	// 파일이 없거나 읽기 실패 → 기본값으로 새로 만듦
	if (!Settings)
	{
		Settings = Cast<ULCOGameSettingsSaveGame>(UGameplayStatics::CreateSaveGameObject(ULCOGameSettingsSaveGame::StaticClass()));
	}
	if (Settings && Settings->GraphicsPresetVersion < CurrentGraphicsPresetVersion)
	{
		if (bSettingsFileLoaded && Settings->GraphicsPreset >= 0 && Settings->GraphicsPreset < 5)
		{
			++Settings->GraphicsPreset;
		}
		Settings->GraphicsPresetVersion = CurrentGraphicsPresetVersion;
		SaveSettings();
	}

	// Log Test
	if (Settings)
	{
		UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] Load: Sensitivity = %.2f, InvertY = %s, CameraShake = %s, Brightness = %.2f"),
			Settings->LookSensitivity, Settings->bInvertLookY ? TEXT("true") : TEXT("false"),
			Settings->bCameraShakeEnabled ? TEXT("true") : TEXT("false"), Settings->Brightness);
	}
	FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
	CurrentGamepadStyle = GetGamepadStyle();
}

void ULCOGameSettingsSubsystem::SaveSettings() const
{
	if (Settings)
	{
		// 설정은 크기가 작아 즉시 저장
		UGameplayStatics::SaveGameToSlot(Settings, SettingsSlotName, SettingsUserIndex);
	}
}

ALCOPlayerCharacter* ULCOGameSettingsSubsystem::GetCurrentPlayer() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const APlayerController* PlayerController = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
	return PlayerController ? Cast<ALCOPlayerCharacter>(PlayerController->GetPawn()) : nullptr;
}

// 키 설정

UEnhancedInputUserSettings* ULCOGameSettingsSubsystem::GetInputUserSettings() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return InputSubsystem ? InputSubsystem->GetUserSettings() : nullptr;
}

bool ULCOGameSettingsSubsystem::RegisterKeyMappingContext(UInputMappingContext* MappingContext)
{
	UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	if (!InputSettings || !MappingContext)
	{
		return false;
	}

	if (InputSettings->IsMappingContextRegistered(MappingContext))
	{
		FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
		return true;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] RegisterKeyMappingContext: %s"), *MappingContext->GetName());
	const bool bRegistered = InputSettings->RegisterInputMappingContext(MappingContext);
	if (bRegistered) FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
	return bRegistered;
}

FKey ULCOGameSettingsSubsystem::GetBoundKey(FName MappingName, FKey Fallback) const
{
	if (MappingName == TEXT("ToggleView")) return Fallback;
	if (const UEnhancedInputUserSettings* InputUserSettings = GetInputUserSettings())
	{
		if (const FPlayerKeyMapping* Mapping = InputUserSettings->FindCurrentMappingForSlot(MappingName, EPlayerMappableKeySlot::First))
		{
			if (Mapping->GetCurrentKey().IsValid()) return Mapping->GetCurrentKey();
		}
	}
	return Fallback;
}

bool ULCOGameSettingsSubsystem::IsConfirmKey(const FKey& Key) const
{
	return Key == GetBoundKey(TEXT("Interact"), EKeys::F) || Key == EKeys::LeftMouseButton || Key == GetGamepadKey(TEXT("Interact")) || Key == GetGamepadKey(TEXT("PadConfirm"));
}

bool ULCOGameSettingsSubsystem::IsCancelKey(const FKey& Key) const
{
	return Key == GetBoundKey(TEXT("Cancel"), EKeys::RightMouseButton) || Key == EKeys::Gamepad_FaceButton_Right;
}

FKey ULCOGameSettingsSubsystem::GetBoundKeyForWorld(const UObject* WorldContextObject, FName MappingName, FKey Fallback)
{
	const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContextObject);
	const ULCOGameSettingsSubsystem* GameSettingsSubsystem = GI ? GI->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
	return GameSettingsSubsystem ? GameSettingsSubsystem->GetBoundKey(MappingName, Fallback) : Fallback;
}

FText ULCOGameSettingsSubsystem::GetKeyDisplayTextForWorld(const UObject* WorldContextObject, const FKey& Key)
{
	if (Key.IsGamepadKey()) return GetGamepadButtonLabel(Key);
	if (Key != EKeys::LeftMouseButton && Key != EKeys::RightMouseButton) return Key.GetDisplayName(false);
	const FName TextKey = Key == EKeys::LeftMouseButton ? TEXT("PHONE_TUT_KEY_LMB") : TEXT("PHONE_TUT_KEY_RMB");
	const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Localization)
	{
		const FText Text = Localization->GetUIText(TextKey);
		if (!Text.IsEmpty() && Text.ToString() != TextKey.ToString()) return Text;
	}
	return Key == EKeys::LeftMouseButton
		? NSLOCTEXT("LCOPhoneTutorial", "KeyLMB", "좌클릭")
		: NSLOCTEXT("LCOPhoneTutorial", "KeyRMB", "우클릭");
}

FText ULCOGameSettingsSubsystem::GetCancelKeyDisplayTextForWorld(const UObject* WorldContextObject)
{
	return GetKeyDisplayTextForWorld(WorldContextObject, GetBoundKeyForWorld(WorldContextObject, TEXT("Cancel"), EKeys::RightMouseButton));
}

bool ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(const UObject* WorldContextObject, const FKey& Key)
{
	return Key == GetBoundKeyForWorld(WorldContextObject, TEXT("Interact"), EKeys::F)
		|| Key == EKeys::LeftMouseButton || Key == GetGamepadKeyForWorld(WorldContextObject, TEXT("Interact"))
		|| Key == GetGamepadKeyForWorld(WorldContextObject, TEXT("PadConfirm"));
}

bool ULCOGameSettingsSubsystem::IsCancelKeyForWorld(const UObject* WorldContextObject, const FKey& Key)
{
	return Key == GetBoundKeyForWorld(WorldContextObject, TEXT("Cancel"), EKeys::RightMouseButton)
		|| Key == EKeys::Gamepad_FaceButton_Right;
}

bool ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(const UObject* WorldContextObject, const FKey& Key)
{
	return !Key.IsMouseButton() && (Key == GetBoundKeyForWorld(WorldContextObject, TEXT("Interact"), EKeys::F)
		|| Key == GetGamepadKeyForWorld(WorldContextObject, TEXT("Interact")));
}

namespace
{
	const TArray<TPair<FName, FKey>>& GetGamepadDefaults()
	{
		static const TArray<TPair<FName, FKey>> Defaults = {
			{ TEXT("Move"), EKeys::Gamepad_Left2D },
			{ TEXT("PadLook"), EKeys::Gamepad_Right2D },
			{ TEXT("Sprint"), EKeys::Gamepad_LeftThumbstick },
			{ TEXT("Crouch"), EKeys::Gamepad_RightThumbstick },
			{ TEXT("Interact"), EKeys::Gamepad_FaceButton_Bottom },
			{ TEXT("Sense"), EKeys::Gamepad_RightShoulder },
			{ TEXT("Capture"), EKeys::Gamepad_RightTrigger },
			{ TEXT("Inventory"), EKeys::Gamepad_FaceButton_Top },
			{ TEXT("Notebook"), EKeys::Gamepad_Special_Left },
			{ TEXT("QuickSlot"), EKeys::Gamepad_LeftShoulder },
			{ TEXT("PadLight"), EKeys::Gamepad_DPad_Right },
			{ TEXT("PadPause"), EKeys::Gamepad_Special_Right },
			{ TEXT("PadConfirm"), EKeys::Gamepad_FaceButton_Bottom },
			{ TEXT("PadBack"), EKeys::Gamepad_FaceButton_Right },
		};
		return Defaults;
	}

	bool IsEditablePadAction(FName Action)
	{
		return Action != TEXT("Move") && Action != TEXT("PadLook") && Action != TEXT("PadConfirm") && Action != TEXT("PadBack");
	}
}

FKey ULCOGameSettingsSubsystem::GetGamepadKey(FName Action) const
{
	if (Settings && IsEditablePadAction(Action))
	{
		if (const FKey* SavedKey = Settings->GamepadBindings.Find(Action); SavedKey && CanBindGamepadKey(*SavedKey))
		{
			return *SavedKey;
		}
	}
	return GetGamepadKeyForWorld(nullptr, Action);
}

FKey ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(const UObject* WorldContextObject, FName Action)
{
	if (WorldContextObject)
	{
		if (const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContextObject))
		{
			if (const ULCOGameSettingsSubsystem* GameSettings = GI->GetSubsystem<ULCOGameSettingsSubsystem>())
			{
				return GameSettings->GetGamepadKey(Action);
			}
		}
	}
	for (const auto& Default : GetGamepadDefaults())
	{
		if (Default.Key == Action)
		{
			return Default.Value;
		}
	}
	return FKey();
}

FText ULCOGameSettingsSubsystem::GetGamepadButtonLabel(const FKey& Key)
{
	// 버튼 위치(FKey)는 같고 패드 종류에 따라 이름만 다름. 닌텐도는 아래 B / 오른쪽 A / 왼쪽 Y / 위 X
	const int32 S = static_cast<int32>(CurrentGamepadStyle);
	auto Pick = [S](const TCHAR* Xbox, const TCHAR* PlayStation, const TCHAR* Nintendo)
	{
		return FText::AsCultureInvariant(S == 1 ? PlayStation : (S == 2 ? Nintendo : Xbox));
	};
	if (Key == EKeys::Gamepad_Left2D) return Pick(TEXT("LS"), TEXT("L"), TEXT("L"));
	if (Key == EKeys::Gamepad_Right2D) return Pick(TEXT("RS"), TEXT("R"), TEXT("R"));
	if (Key == EKeys::Gamepad_FaceButton_Bottom) return Pick(TEXT("A"), TEXT("×"), TEXT("B"));
	if (Key == EKeys::Gamepad_FaceButton_Right) return Pick(TEXT("B"), TEXT("○"), TEXT("A"));
	if (Key == EKeys::Gamepad_FaceButton_Left) return Pick(TEXT("X"), TEXT("□"), TEXT("Y"));
	if (Key == EKeys::Gamepad_FaceButton_Top) return Pick(TEXT("Y"), TEXT("△"), TEXT("X"));
	if (Key == EKeys::Gamepad_LeftShoulder) return Pick(TEXT("LB"), TEXT("L1"), TEXT("L"));
	if (Key == EKeys::Gamepad_RightShoulder) return Pick(TEXT("RB"), TEXT("R1"), TEXT("R"));
	if (Key == EKeys::Gamepad_LeftTrigger) return Pick(TEXT("LT"), TEXT("L2"), TEXT("ZL"));
	if (Key == EKeys::Gamepad_RightTrigger) return Pick(TEXT("RT"), TEXT("R2"), TEXT("ZR"));
	if (Key == EKeys::Gamepad_LeftThumbstick) return Pick(TEXT("LS"), TEXT("L3"), TEXT("LS"));
	if (Key == EKeys::Gamepad_RightThumbstick) return Pick(TEXT("RS"), TEXT("R3"), TEXT("RS"));
	if (Key == EKeys::Gamepad_Special_Left) return Pick(TEXT("View"), TEXT("Create"), TEXT("−"));
	if (Key == EKeys::Gamepad_Special_Right) return Pick(TEXT("Menu"), TEXT("Options"), TEXT("+"));
	if (Key == EKeys::Gamepad_DPad_Up) return FText::FromString(TEXT("↑"));
	if (Key == EKeys::Gamepad_DPad_Down) return FText::FromString(TEXT("↓"));
	if (Key == EKeys::Gamepad_DPad_Left) return FText::FromString(TEXT("←"));
	if (Key == EKeys::Gamepad_DPad_Right) return FText::FromString(TEXT("→"));
	return Key.GetDisplayName(false);
}

ELCOGamepadStyle ULCOGameSettingsSubsystem::GetGamepadStyle() const
{
	return Settings ? static_cast<ELCOGamepadStyle>(FMath::Min<uint8>(Settings->GamepadStyle, 2)) : ELCOGamepadStyle::Xbox;
}

void ULCOGameSettingsSubsystem::SetGamepadStyle(ELCOGamepadStyle Style)
{
	CurrentGamepadStyle = Style;
	if (!Settings || Settings->GamepadStyle == static_cast<uint8>(Style)) return;
	Settings->GamepadStyle = static_cast<uint8>(Style);
	SaveSettings();
	OnSettingsChanged.Broadcast();
	OnControlHintModeChanged.Broadcast();
	OnGamepadBindingsChanged.Broadcast();
}

FText ULCOGameSettingsSubsystem::GetGamepadStyleName(ELCOGamepadStyle Style)
{
	switch (Style)
	{
	case ELCOGamepadStyle::PlayStation: return FText::AsCultureInvariant(TEXT("PlayStation"));
	case ELCOGamepadStyle::Nintendo: return FText::AsCultureInvariant(TEXT("Nintendo"));
	default: return FText::AsCultureInvariant(TEXT("Xbox"));
	}
}

bool ULCOGameSettingsSubsystem::CanBindGamepadKey(const FKey& Key)
{
	// 십자키 위는 지도 열기/닫기 고정 버튼 (ALCOPlayerController::InputKey)이라 다른 동작에 지정할 수 없음
	// 예전 저장에 십자키 위로 지정된 동작은 GetGamepadKey에서 기본 버튼으로 돌아감
	static const TSet<FKey> Buttons = {
		EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
		EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder,
		EKeys::Gamepad_LeftTrigger, EKeys::Gamepad_RightTrigger,
		EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
		EKeys::Gamepad_Special_Left, EKeys::Gamepad_Special_Right,
		EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right
	};
	return Buttons.Contains(Key);
}

TArray<FLCOKeyMappingInfo> ULCOGameSettingsSubsystem::GetGamepadMappings() const
{
	TArray<FLCOKeyMappingInfo> Result;
	for (const auto& Default : GetGamepadDefaults())
	{
		FLCOKeyMappingInfo& Entry = Result.AddDefaulted_GetRef();
		Entry.MappingName = Default.Key;
		Entry.CurrentKey = GetGamepadKey(Default.Key);
		Entry.DefaultKey = Default.Value;
		Entry.bEditable = IsEditablePadAction(Default.Key);
	}
	return Result;
}

FName ULCOGameSettingsSubsystem::FindGamepadActionForKey(const FKey& Key) const
{
	for (const auto& Default : GetGamepadDefaults())
	{
		if (IsEditablePadAction(Default.Key) && GetGamepadKey(Default.Key) == Key)
		{
			return Default.Key;
		}
	}
	return NAME_None;
}

ELCOKeyRemapResult ULCOGameSettingsSubsystem::RemapGamepadKey(FName Action, const FKey& Key, bool bAllowSwap)
{
	if (!Settings || !IsEditablePadAction(Action) || !CanBindGamepadKey(Key))
	{
		return ELCOKeyRemapResult::Blocked;
	}
	const FKey PreviousKey = GetGamepadKey(Action);
	if (!PreviousKey.IsValid())
	{
		return ELCOKeyRemapResult::Failed;
	}
	if (PreviousKey == Key)
	{
		return ELCOKeyRemapResult::Unchanged;
	}
	const FName OtherAction = FindGamepadActionForKey(Key);
	if (!OtherAction.IsNone() && !bAllowSwap)
	{
		return ELCOKeyRemapResult::Blocked;
	}

	const TMap<FName, FKey> Before = Settings->GamepadBindings;
	if (!OtherAction.IsNone())
	{
		Settings->GamepadBindings.Add(OtherAction, PreviousKey);
	}
	Settings->GamepadBindings.Add(Action, Key);
	if (!UGameplayStatics::SaveGameToSlot(Settings, SettingsSlotName, SettingsUserIndex))
	{
		Settings->GamepadBindings = Before;
		return ELCOKeyRemapResult::Failed;
	}
	OnGamepadBindingsChanged.Broadcast();
	return OtherAction.IsNone() ? ELCOKeyRemapResult::Success : ELCOKeyRemapResult::Swapped;
}

void ULCOGameSettingsSubsystem::ResetGamepadKeys()
{
	if (!Settings || Settings->GamepadBindings.IsEmpty())
	{
		return;
	}
	TMap<FName, FKey> Before = MoveTemp(Settings->GamepadBindings);
	Settings->GamepadBindings.Reset();
	if (!UGameplayStatics::SaveGameToSlot(Settings, SettingsSlotName, SettingsUserIndex))
	{
		Settings->GamepadBindings = MoveTemp(Before);
		return;
	}
	OnGamepadBindingsChanged.Broadcast();
}

TArray<FLCOKeyMappingInfo> ULCOGameSettingsSubsystem::GetKeyMappings() const
{
	TArray<FLCOKeyMappingInfo> Result;

	const UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	if (!InputSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] GetKeyMappings: Input user settings not found (Enable User Settings?)"));
		return Result;
	}

	// 등록되지 않은 액션(아직 IMC에 없는 퀵슬롯 등)은 건너뜀
	for (const FName& MappingName : GetRemappableKeyNames())
	{
		if (const FPlayerKeyMapping* Mapping = InputSettings->FindCurrentMappingForSlot(MappingName, KeyMappingSlot))
		{
			FLCOKeyMappingInfo& Info = Result.AddDefaulted_GetRef();
			Info.MappingName = MappingName;
			Info.DisplayName = Mapping->GetDisplayName();
			Info.CurrentKey = Mapping->GetCurrentKey();
			Info.DefaultKey = Mapping->GetDefaultKey();
		}
	}

	return Result;
}

ELCOKeyRemapResult ULCOGameSettingsSubsystem::RemapKey(FName MappingName, FKey NewKey, FName& OutSwappedMappingName)
{
	// Ignore stale development-only rows from saved profiles or callers.
	if (!GetRemappableKeyNames().Contains(MappingName))
	{
		OutSwappedMappingName = NAME_None;
		return ELCOKeyRemapResult::Failed;
	}
	OutSwappedMappingName = NAME_None;

	UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	if (!InputSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] RemapKey: Input user settings not found (Enable User Settings?)"));
		return ELCOKeyRemapResult::Failed;
	}

	if (IsKeyBlocked(NewKey))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] RemapKey: %s -> %s blocked"), *MappingName.ToString(), *NewKey.ToString());
		return ELCOKeyRemapResult::Blocked;
	}

	const FPlayerKeyMapping* CurrentMapping = InputSettings->FindCurrentMappingForSlot(MappingName, KeyMappingSlot);
	if (!CurrentMapping)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] RemapKey: %s not found"), *MappingName.ToString());
		return ELCOKeyRemapResult::Failed;
	}

	const FKey OldKey = CurrentMapping->GetCurrentKey();
	if (OldKey == NewKey)
	{
		return ELCOKeyRemapResult::Unchanged;
	}

	// 같은 키를 쓰던 액션 찾기 → 그 액션은 이 액션의 원래 키로 교체
	for (const FName& OtherName : GetRemappableKeyNames())
	{
		if (OtherName == MappingName)
		{
			continue;
		}

		const FPlayerKeyMapping* OtherMapping = InputSettings->FindCurrentMappingForSlot(OtherName, KeyMappingSlot);
		if (OtherMapping && OtherMapping->GetCurrentKey() == NewKey)
		{
			OutSwappedMappingName = OtherName;
			break;
		}
	}

	FGameplayTagContainer FailureReason;

	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = KeyMappingSlot;
	Args.NewKey = NewKey;
	InputSettings->MapPlayerKey(Args, FailureReason);

	if (!FailureReason.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] RemapKey: %s -> %s failed (%s)"),
			*MappingName.ToString(), *NewKey.ToString(), *FailureReason.ToStringSimple());
		OutSwappedMappingName = NAME_None;
		return ELCOKeyRemapResult::Failed;
	}

	if (!OutSwappedMappingName.IsNone())
	{
		FMapPlayerKeyArgs SwapArgs;
		SwapArgs.MappingName = OutSwappedMappingName;
		SwapArgs.Slot = KeyMappingSlot;
		SwapArgs.NewKey = OldKey;
		InputSettings->MapPlayerKey(SwapArgs, FailureReason);
	}

	InputSettings->SaveSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] RemapKey: %s %s -> %s (Swapped = %s)"),
		*MappingName.ToString(), *OldKey.ToString(), *NewKey.ToString(), *OutSwappedMappingName.ToString());

	OnKeyMappingChanged.Broadcast(MappingName, OutSwappedMappingName);
	FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
	return OutSwappedMappingName.IsNone() ? ELCOKeyRemapResult::Success : ELCOKeyRemapResult::Swapped;
}

void ULCOGameSettingsSubsystem::ResetKeysToDefault()
{
	UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	if (!InputSettings)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] ResetKeysToDefault: Input user settings not found (Enable User Settings?)"));
		return;
	}

	FGameplayTagContainer FailureReason;
	InputSettings->ResetKeyProfileIdToDefault(InputSettings->GetActiveKeyProfileId(), FailureReason);
	InputSettings->SaveSettings();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ResetKeysToDefault"));

	OnKeyMappingChanged.Broadcast(NAME_None, NAME_None);
	FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
}

bool ULCOGameSettingsSubsystem::IsKeyBlocked(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return true;
	}

	// 게임패드 / 터치 / 마우스 이동 같은 축 입력은 지정 불가 (키보드 / 마우스 버튼만)
	if (Key.IsGamepadKey() || Key.IsTouch() || Key.IsAnalog())
	{
		return true;
	}

	// ESC / O: 옵션(일시정지) 고정 키, L: 대화 로그 고정 키, M: 지도 고정 키, Windows 키: 시스템 키
	return Key == EKeys::Escape || Key == EKeys::O || Key == EKeys::L || Key == EKeys::M || Key == EKeys::F10
		|| Key == EKeys::LeftCommand || Key == EKeys::RightCommand;
}

bool ULCOGameSettingsSubsystem::ResetBlockedKeyMappings()
{
	UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	if (!InputSettings)
	{
		return false;
	}

	const TArray<FName> MappingNames = GetRemappableKeyNames();
	TArray<FName> ChangedNames;
	FGameplayTagContainer FailureReason;

	// Name을 기본 키로 되돌림. 그 키를 다른 동작이 쓰고 있으면 그 동작도 기본 키로 (연쇄, 동작 수만큼만 반복)
	auto ResetToDefault = [&](FName StartName)
	{
		FName Name = StartName;
		for (int32 Guard = 0; Guard < MappingNames.Num() && !Name.IsNone(); ++Guard)
		{
			const FPlayerKeyMapping* Mapping = InputSettings->FindCurrentMappingForSlot(Name, KeyMappingSlot);
			if (!Mapping || Mapping->GetCurrentKey() == Mapping->GetDefaultKey() || IsKeyBlocked(Mapping->GetDefaultKey()))
			{
				return;
			}
			const FKey OldKey = Mapping->GetCurrentKey();
			const FKey DefaultKey = Mapping->GetDefaultKey();

			FName HolderName = NAME_None;
			for (const FName& OtherName : MappingNames)
			{
				const FPlayerKeyMapping* Other = OtherName != Name ? InputSettings->FindCurrentMappingForSlot(OtherName, KeyMappingSlot) : nullptr;
				if (Other && Other->GetCurrentKey() == DefaultKey)
				{
					HolderName = OtherName;
					break;
				}
			}

			FMapPlayerKeyArgs Args;
			Args.MappingName = Name;
			Args.Slot = KeyMappingSlot;
			Args.NewKey = DefaultKey;
			FailureReason.Reset();
			InputSettings->MapPlayerKey(Args, FailureReason);
			if (!FailureReason.IsEmpty())
			{
				UE_LOG(LogLCOCore, Warning, TEXT("[LCOGameSettings] ResetBlockedKeyMappings: %s -> %s failed (%s)"),
					*Name.ToString(), *DefaultKey.ToString(), *FailureReason.ToStringSimple());
				return;
			}
			UE_LOG(LogLCOCore, Log, TEXT("[LCOGameSettings] ResetBlockedKeyMappings: %s %s -> %s (default)"),
				*Name.ToString(), *OldKey.ToString(), *DefaultKey.ToString());
			ChangedNames.AddUnique(Name);
			Name = HolderName;
		}
	};

	for (const FName& Name : MappingNames)
	{
		const FPlayerKeyMapping* Mapping = InputSettings->FindCurrentMappingForSlot(Name, KeyMappingSlot);
		if (Mapping && IsKeyBlocked(Mapping->GetCurrentKey()) && !IsKeyBlocked(Mapping->GetDefaultKey()))
		{
			ResetToDefault(Name);
		}
	}

	if (ChangedNames.Num() == 0)
	{
		return false;
	}

	InputSettings->SaveSettings();
	for (const FName& Name : ChangedNames)
	{
		OnKeyMappingChanged.Broadcast(Name, NAME_None);
	}
	FLCONavigationConfig::SetInteractAcceptKey(GetBoundKey(TEXT("Interact"), EKeys::F));
	return true;
}
