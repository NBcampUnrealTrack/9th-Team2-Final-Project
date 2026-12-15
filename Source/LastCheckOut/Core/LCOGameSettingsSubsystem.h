#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "LCOGameSettingsSubsystem.generated.h"

class ALCOPlayerCharacter;
class AGameModeBase;
class APawn;
class APlayerController;
class ULCOGameSettingsSaveGame;
class UInputMappingContext;
class UEnhancedInputUserSettings;
class UTextureCube;

// 설정 값이 바뀌었을 때 (설정창 표시 갱신용)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOSettingsChanged);

// 키가 바뀌었을 때 (SwappedMappingName: 서로 교체된 액션, 교체가 없으면 None / 기본값 복원은 둘 다 None)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOKeyMappingChanged, FName, MappingName, FName, SwappedMappingName);

// 패드 버튼 표시 방식 (버튼 위치는 같고 이름 / 그림만 다름)
UENUM(BlueprintType)
enum class ELCOGamepadStyle : uint8
{
	Xbox,
	PlayStation,
	Nintendo
};

// 키 변경 결과
UENUM(BlueprintType)
enum class ELCOKeyRemapResult : uint8
{
	Success,	// 변경됨
	Swapped,	// 변경됨 + 같은 키를 쓰던 액션과 서로 교체
	Unchanged,	// 이미 같은 키
	Blocked,	// 지정할 수 없는 키 (ESC, O, Windows 키, 게임패드 / 마우스 이동 등)
	Failed		// 키 설정을 쓸 수 없음 (Enable User Settings 꺼짐, 없는 액션 등)
};

// 설정창 조작 탭에 표시할 키 1개
USTRUCT(BlueprintType)
struct FLCOKeyMappingInfo
{
	GENERATED_BODY()

	// IA / IMC의 Player Mappable Key Settings Name (예: Sprint, Move_Forward)
	UPROPERTY(BlueprintReadOnly, Category = "LCO|Settings|Key")
	FName MappingName;

	// IA / IMC의 DisplayName (UI.csv에 글자 키가 없을 때 사용)
	UPROPERTY(BlueprintReadOnly, Category = "LCO|Settings|Key")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "LCO|Settings|Key")
	FKey CurrentKey;

	UPROPERTY(BlueprintReadOnly, Category = "LCO|Settings|Key")
	FKey DefaultKey;

	bool bEditable = true;
};

// 그래픽 품질 프리셋 1단계 설정값 (DefaultGame.ini의 [/Script/LastCheckOut.LCOGameSettingsSubsystem] GraphicsPresets에서 조정)
// - 품질 숫자는 UE5 Scalability 그룹 기준 (0 Low / 1 Medium / 2 High / 3 Epic)
// - 그룹을 적용한 뒤 아래 CVar를 덮어씀. 프리셋마다 모든 값을 지정하므로 이전 프리셋 값이 남지 않음
USTRUCT(BlueprintType)
struct FLCOGraphicsPreset
{
	GENERATED_BODY()

	// 내부 렌더링 해상도 % (r.ScreenPercentage)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float ScreenPercentage = 100.f;

	// Scalability 그룹 (sg.*)

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 ViewDistanceQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 AntiAliasingQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 ShadowQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 GlobalIlluminationQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 ReflectionQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 PostProcessQuality = 2;

	// 낮추면 엔진이 r.Streaming.MipBias를 올려 텍스처가 흐려지므로 기본 3 고정 (해상도 제한은 MaxTextureSize로 별도 관리)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 TextureQuality = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 EffectsQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 FoliageQuality = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 ShadingQuality = 2;

	// 세부 CVar

	// r.Streaming.Boost
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float StreamingBoost = 1.f;

	// r.Streaming.PoolSize (MB, -1 = 엔진 기본)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 StreamingPoolSize = -1;

	// r.VT.PoolSizeScale (런타임에 즉시 적용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float VirtualTexturePoolSizeScale = 1.f;

	// r.HairStrands.Strands (런타임에 즉시 적용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	bool bHairStrands = true;

	// r.Shadow.Virtual.Enable
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	bool bVirtualShadowMaps = true;

	// r.Shadow.CSM.MaxCascades (0 = 스케일러빌리티 값 유지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 CSMMaxCascades = 0;

	// 루멘 씬 갱신 분산 (0 = 스케일러빌리티 값 유지). 클수록 / 작을수록 가벼움 대신 조명 변화 반영이 느려짐
	// ini에 없으면 InitializeGraphicsPresets에서 매우 낮음 / 낮음만 기본값을 채움 (보통 이상은 그대로)
	// r.LumenScene.DirectLighting.UpdateFactor (클수록 가벼움)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 LumenDirectLightingUpdateFactor = 0;

	// r.LumenScene.Radiosity.UpdateFactor (클수록 가벼움)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 LumenRadiosityUpdateFactor = 0;

	// r.LumenScene.SurfaceCache.CardCaptureRefreshFraction (작을수록 가벼움)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float LumenCardCaptureRefreshFraction = 0.f;

	// r.RayTracing.Enable
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	bool bRayTracing = true;

	// r.AllowPointLightCubemapShadows (런타임에 즉시 적용). false면 포인트 라이트 큐브맵 그림자를 끔
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	bool bPointLightShadows = true;

	// r.MaxAnisotropy
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 MaxAnisotropy = 8;

	// foliage.DensityScale
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float FoliageDensityScale = 1.f;

	// grass.DensityScale
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float GrassDensityScale = 1.f;

	// r.ViewDistanceScale
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float ViewDistanceScale = 1.f;

	// 동적 해상도(DRS) 범위 % (r.DynamicRes.Min / MaxScreenPercentage). 최소 0 = 이 프리셋은 DRS 안 씀 (저사양 모드)
	// ini에 없으면 InitializeGraphicsPresets에서 프리셋 번호별 기본값을 채움
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float DynamicResMinPercentage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float DynamicResMaxPercentage = 0.f;

	// r.SkylightIntensityMultiplier
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	float SkylightIntensityMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 AntiAliasingMethod = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 UpscaleQuality = 3;

	// r.Shadow.Virtual.ResolutionLodBiasLocal
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 VSMLocalLodBias = 0;

	// r.SkeletalMeshLODBias
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 SkeletalMeshLODBias = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	bool bNanite = true;

	// 0 = 엔진 기본값. 패키징 게임의 다음 실행부터 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 NaniteStreamingPoolSizeMB = 0;

	// 일반 환경 텍스처 최대 해상도 (0 = 제한 없음). 패키징 게임 시작 시 한 번 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 MaxTextureSize = 0;

	// 창밖 풍경 큐브맵 전용 상한 (0 = 제한 없음). 패키징 게임 시작 시 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 WindowViewMaxSize = 0;

	// 아이콘 전용 상한 (0 = 제한 없음). 패키징 게임 시작 시 적용된다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 IconMaxSize = 0;

	// r.DistanceFields.BrickAtlasMaxSizeZ (0 = 변경 안 함). 패키징 게임 시작 시에만 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Settings|Graphics")
	int32 DistanceFieldAtlasMaxSizeZ = 0;
};

// 그래픽 / 게임플레이 설정의 저장·불러오기·적용 담당 (GameInstance 단위라 맵을 이동해도 유지)
// - 설정창 위젯(LCOSettingsWidget)은 이 함수들만 호출
// - 그래픽(화면 모드 / 해상도 / 품질): 엔진 UGameUserSettings 사용 → Set 후 ApplyGraphicsSettings()로 적용 + GameUserSettings.ini 저장
// - 밝기 / 감도 / Y축 반전: Set 즉시 적용 + LCO_Settings 슬롯에 저장
// - 새 캐릭터 생성 시(새 게임 / 맵 이동 / 이어하기) LCOGameMode가 ApplyGameplaySettingsToPlayer() 호출
// - 사운드는 LCOAudioSettingsSubsystem 담당 (여기서 다루지 않음)
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOGameSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// 게임 시작 시 저장된 설정을 불러와 밝기 적용
	// (해상도 / 화면 모드 / 품질은 엔진이 시작할 때 GameUserSettings.ini 값을 자동 적용)
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// 그래픽 (Set 후 ApplyGraphicsSettings를 불러야 실제 적용)

	// 화면 모드: Fullscreen(전체 화면) / WindowedFullscreen(테두리 없는 창) / Windowed(창 모드)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	EWindowMode::Type GetWindowMode() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetWindowMode(EWindowMode::Type Mode);

	// 모니터가 지원하는 해상도 목록 (해상도 콤보박스 채우기용)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	TArray<FIntPoint> GetSupportedResolutions() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	FIntPoint GetResolution() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetResolution(FIntPoint Resolution);

	// 그래픽 품질 프리셋 0 슈퍼 최저 / 1 최저 / 2 낮음 / 3 중간 / 4 높음 / 5 최고
	// 그룹별 단계가 프리셋마다 달라서 엔진 GetOverallScalabilityLevel()은 -1일 수 있음 → 이 값으로 표시할 것
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	int32 GetGraphicsPreset() const { return PendingGraphicsPreset; }

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetGraphicsPreset(int32 Preset);

	// 이전 이름 (BP 호환용, 프리셋 번호와 같음)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	int32 GetOverallQuality() const { return GetGraphicsPreset(); }

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetOverallQuality(int32 Level) { SetGraphicsPreset(Level); }

	// 프리셋의 일반 환경 텍스처 최대 해상도 (0 = 제한 없음).
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	int32 GetMaxTextureSizeForPreset(int32 Preset) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	bool RequiresGraphicsRestart() const;

	// 수직 동기화
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	bool IsVSyncEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetVSyncEnabled(bool bEnable);

	// 프레임 제한 (0 = 무제한)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	float GetFrameRateLimit() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetFrameRateLimit(float Limit);

	// 화면 모드 / 해상도 / 품질 변경을 실제로 적용하고 GameUserSettings.ini에 저장
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void ApplyGraphicsSettings();

	// 아직 적용하지 않은 그래픽 변경을 취소하고 마지막 저장 값으로 되돌림 (확인창 취소 등)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void RevertGraphicsSettings();

	// 그래픽 확인 창
	// 1) ApplyGraphicsSettingsForConfirm: 화면에만 적용 (저장 안 함)
	// 2) 유지 → ConfirmGraphicsSettings: 저장 / 되돌리기 또는 시간 초과 → RevertAppliedGraphicsSettings: 직전 확정 값으로 복구

	// 화면 모드 / 해상도 / 품질을 화면에만 적용하고 확인 대기 (저장 안 함)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void ApplyGraphicsSettingsForConfirm();

	// 확인 대기 중인 그래픽 설정을 확정하고 저장 (유지 버튼)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void ConfirmGraphicsSettings();

	// 확인 대기 중인 그래픽 설정을 버리고 직전 확정 값으로 복구 (되돌리기 버튼 / 시간 초과 / 설정창 닫힘)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void RevertAppliedGraphicsSettings();

	// 확인 대기 중인지 (적용 후 유지 / 되돌리기 선택 전)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	bool IsWaitingGraphicsConfirm() const { return bWaitingGraphicsConfirm; }

	// 밝기 (즉시 적용 + 저장)

	// 엔진 감마 값. 기본 2.2, MinBrightness ~ MaxBrightness 범위로 제한
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	float GetBrightness() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetBrightness(float Value);

	// 모션 블러 (즉시 적용 + 저장)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	bool IsMotionBlurEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetMotionBlurEnabled(bool bEnable);

	// 동적 해상도 (즉시 적용 + 저장). 저사양 모드에서는 켜져 있어도 적용 안 됨
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Graphics")
	bool IsDynamicResolutionEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Graphics")
	void SetDynamicResolutionEnabled(bool bEnable);

	// 게임플레이 (즉시 적용 + 저장)

	// 마우스 감도. 1.0 기본, MinLookSensitivity ~ MaxLookSensitivity 범위로 제한
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Gameplay")
	float GetLookSensitivity() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Gameplay")
	void SetLookSensitivity(float Value);

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Gameplay")
	bool IsInvertLookY() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Gameplay")
	void SetInvertLookY(bool bInvert);

	// 화면(카메라) 흔들림. 끄면
	//  - PlayerCameraManager의 카메라 흔들림 처리기(UCameraModifier_CameraShake)를 꺼서 StartCameraShake로 시작한 모든 흔들림이 화면에 적용되지 않음
	//  - 캐릭터 헤드밥도 끔 (끄기 전 값을 기억했다가 다시 켤 때 그 값으로 복원 → 캐릭터 BP 설정 존중)
	// 흔들림을 만드는 쪽 코드는 그대로
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Gameplay")
	bool IsCameraShakeEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Gameplay")
	void SetCameraShakeEnabled(bool bEnable);

	bool IsGameplayUIHidden() const;
	bool UsesGamepadControlHints() const;
	void SetUseGamepadControlHints(bool bUseGamepad);
	static bool UsesGamepadControlHintsForWorld(const UObject* WorldContextObject);
	FSimpleMulticastDelegate OnControlHintModeChanged;
	void SetGameplayUIHidden(bool bHide);

	// 카메라 흔들림 설정을 플레이어 카메라·캐릭터 헤드밥에 적용 (nullptr이면 모든 로컬 플레이어)
	// 맵 이동·플레이어 생성·리스폰 때 자동 호출 (GameModePostLogin, 빙의 변경, ApplyGameplaySettingsToPlayer)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Gameplay")
	void ApplyCameraShakeSetting(APlayerController* PlayerController = nullptr) const;

	// 저장된 감도 / Y축 반전 / 카메라 흔들림을 캐릭터에 적용 (LCOGameMode가 새 캐릭터 생성 후 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Gameplay")
	void ApplyGameplaySettingsToPlayer(ALCOPlayerCharacter* Player) const;

	// 키 설정 (Enhanced Input User Settings 사용, 엔진이 플레이어별 저장 파일에 자동 저장·불러오기)

	// 메인 메뉴처럼 캐릭터가 없어 IMC가 등록되지 않은 곳에서도 키 목록을 보이도록 IMC 등록
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Key")
	bool RegisterKeyMappingContext(UInputMappingContext* MappingContext);

	// 바꿀 수 있는 키 목록 (설정창 표시 순서)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key")
	TArray<FLCOKeyMappingInfo> GetKeyMappings() const;
	TArray<FLCOKeyMappingInfo> GetGamepadMappings() const;
	FName FindGamepadActionForKey(const FKey& Key) const;
	FKey GetGamepadKey(FName Action) const;
	static FKey GetGamepadKeyForWorld(const UObject* WorldContextObject, FName Action);
	static FText GetGamepadButtonLabel(const FKey& Key);

	// 패드 버튼 표시 방식 (설정 → 조작 → 패드). 저장되고, 바꾸면 OnControlHintModeChanged
	ELCOGamepadStyle GetGamepadStyle() const;
	void SetGamepadStyle(ELCOGamepadStyle Style);
	static ELCOGamepadStyle GetCurrentGamepadStyle() { return CurrentGamepadStyle; }
	static FText GetGamepadStyleName(ELCOGamepadStyle Style);
	static inline ELCOGamepadStyle CurrentGamepadStyle = ELCOGamepadStyle::Xbox;
	static bool CanBindGamepadKey(const FKey& Key);
	ELCOKeyRemapResult RemapGamepadKey(FName Action, const FKey& Key, bool bAllowSwap);
	void ResetGamepadKeys();

	FSimpleMulticastDelegate OnGamepadBindingsChanged;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key")
	FKey GetBoundKey(FName MappingName, FKey Fallback) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key")
	bool IsConfirmKey(const FKey& Key) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key")
	bool IsCancelKey(const FKey& Key) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key", meta = (WorldContext = "WorldContextObject"))
	static FKey GetBoundKeyForWorld(const UObject* WorldContextObject, FName MappingName, FKey Fallback);

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key", meta = (WorldContext = "WorldContextObject"))
	static FText GetKeyDisplayTextForWorld(const UObject* WorldContextObject, const FKey& Key);

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key", meta = (WorldContext = "WorldContextObject"))
	static FText GetCancelKeyDisplayTextForWorld(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key", meta = (WorldContext = "WorldContextObject"))
	static bool IsConfirmKeyForWorld(const UObject* WorldContextObject, const FKey& Key);

	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key", meta = (WorldContext = "WorldContextObject"))
	static bool IsCancelKeyForWorld(const UObject* WorldContextObject, const FKey& Key);

	// Tutorial holds deliberately exclude left-click confirmation.
	static bool IsConfirmHoldKeyForWorld(const UObject* WorldContextObject, const FKey& Key);

	// 키 변경: 막을 키 검사 → 같은 키를 쓰던 액션이 있으면 서로 교체 → 저장
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Key")
	ELCOKeyRemapResult RemapKey(FName MappingName, FKey NewKey, FName& OutSwappedMappingName);

	// 모든 키를 IMC 기본 키로 되돌리고 저장
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings|Key")
	void ResetKeysToDefault();

	// 지정할 수 없는 키인지 (ESC / O / L / M / Windows 키 / 게임패드 / 마우스 이동 등 축 입력)
	UFUNCTION(BlueprintPure, Category = "LCO|Settings|Key")
	static bool IsKeyBlocked(const FKey& Key);

	// 저장된 키 설정에서 지정할 수 없는 키(예: 예전 저장에서 지정한 M)를 쓰는 동작을 기본 키로 되돌리고 저장
	// 기본 키를 다른 동작이 쓰고 있으면 그 동작도 자기 기본 키로 되돌림. 바뀐 게 있으면 true
	bool ResetBlockedKeyMappings();

	// 키가 바뀌었을 때 (설정창 조작 탭 갱신, 교체 안내 표시)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Settings|Key")
	FOnLCOKeyMappingChanged OnKeyMappingChanged;

	// 공통

	// 전체 기본값으로 되돌리고 저장·적용 (감도 1.0 / 반전 끔 / 밝기 2.2 / 모션 블러 켬 / 그래픽은 기본 화면 모드·데스크톱 해상도·중간 품질)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings")
	void ResetToDefaults();

	// 게임플레이 탭 기본값 (감도 / Y축 반전 / 카메라 흔들림)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings")
	void ResetGameplayToDefaults();

	// 그래픽 탭 기본값 (밝기 / 모션 블러는 즉시 적용, 화면 모드 / 해상도 / 품질 / 수직 동기화 / 프레임 제한은 Apply 대기)
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings")
	void ResetGraphicsToDefaults();

	// 설정 값이 바뀌었을 때 (설정창이 열려 있으면 표시 갱신)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Settings")
	FOnLCOSettingsChanged OnSettingsChanged;

	// 슬라이더 범위 (설정창 슬라이더 Min / Max와 맞출 것)
	static constexpr float MinLookSensitivity = 0.1f;
	static constexpr float MaxLookSensitivity = 5.f;
	static constexpr float MinBrightness = 1.5f;
	static constexpr float MaxBrightness = 3.f;

	// 그래픽 품질 프리셋 개수 / 기본값 (중간)
	static constexpr int32 NumGraphicsPresets = 6;
	static constexpr int32 DefaultGraphicsPreset = 3;
	// 첫 실행 / 기본값 초기화 시 프레임 제한
	static constexpr float DefaultFrameRateLimit = 60.f;

private:
	// 맵이 열리고 플레이어 컨트롤러(= 새 PlayerCameraManager)가 생길 때 카메라 흔들림 설정 적용
	void HandleGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	FDelegateHandle PostLoginHandle;

	// 캐릭터가 새로 빙의될 때 (맵 이동·리스폰) 같은 규칙으로 적용
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	// 헤드밥 끄기/복원 (캐릭터 공개 함수 IsHeadBobEnabled / SetHeadBobEnabled만 사용)
	void ApplyHeadBobSetting(ALCOPlayerCharacter* Player, bool bShakeEnabled) const;

	// 흔들림을 끌 때 기억한 캐릭터 원래 헤드밥 값 (캐릭터가 바뀌면 새로 기억)
	mutable TWeakObjectPtr<ALCOPlayerCharacter> HeadBobOverrideCharacter;
	mutable bool bSavedHeadBobEnabled = true;
	mutable bool bHeadBobOverridden = false;

	// LCO_Settings 슬롯에서 불러오기 (없으면 기본값으로 생성)
	void LoadSettings();

	// LCO_Settings 슬롯에 저장
	void SaveSettings() const;

	// 엔진 감마에 밝기 적용
	void ApplyBrightness() const;

	// 모션 블러 콘솔 변수 적용
	void ApplyMotionBlur() const;

	// 동적 해상도 콘솔 변수 적용 (프리셋 범위 + 프레임 제한 기준 목표 프레임 시간)
	void ApplyDynamicResolution(int32 Preset) const;

	// 모니터 주사율 (프레임 제한이 없을 때 동적 해상도 목표)
	static float GetMonitorRefreshRate();

	// 지금 조종 중인 캐릭터 (메인 메뉴 등 캐릭터가 없으면 nullptr)
	ALCOPlayerCharacter* GetCurrentPlayer() const;

	// 첫 번째 로컬 플레이어의 Enhanced Input 키 설정 (Enable User Settings가 꺼져 있으면 nullptr)
	UEnhancedInputUserSettings* GetInputUserSettings() const;

	// 엔진 그래픽 설정 객체
	static UGameUserSettings* GetEngineSettings();

	// 지금 화면에 적용된 그래픽 값을 "확정 값"으로 기억 (되돌리기 기준)
	void CaptureConfirmedGraphics();

	// 그래픽 품질 프리셋

	// ini에 프리셋이 6개가 아니면 코드 기본 표 사용
	void InitializeGraphicsPresets();

	// 게임 시작 시 저장된 프리셋 적용 (없으면 기존 품질에서 옮기거나 기본값)
	void RestoreGraphicsPresetOnStartup();

	const FLCOGraphicsPreset* GetPresetData(int32 Preset) const;

	// 프리셋의 그룹 / 해상도 값을 엔진 설정에 넣기만 함 (적용은 ApplySettings 계열)
	void ApplyPresetToEngineSettings(int32 Preset) const;

	// 그룹 적용 후 세부 CVar 덮어쓰기
	void ApplyPresetCVars(int32 Preset) const;
	void RestoreCSMMaxCascadesOverride() const;
	mutable TOptional<int32> CSMMaxCascadesBeforeOverride;
	// 루멘 덮어쓰기 전 값 (RestoreCSMMaxCascadesOverride에서 같이 복구)
	mutable TMap<FString, FString> LumenBeforeOverride;
	void ApplyLumenOverride(const TCHAR* Name, const FString& Value) const;
	mutable TOptional<int32> MegaLightsBeforeRayTracingOverride;

	// 패키징 게임 시작 시에만 활성 디바이스 프로파일에 텍스처 상한 적용.
	void ApplyTextureSizeLimit(int32 Preset);
	void ApplyWindowViewCubeSizeLimit(int32 Preset);
	void ApplyDistanceFieldAtlasSizeOnStartup(int32 Preset);
	void CaptureStartupRestartGraphics();
	void SaveRestartGraphicsSettings(int32 Preset) const;
	void ApplySuperLowestMotionBlur();

	// 실제 적용된 값 확인용 로그
	void LogAppliedGraphics(const TCHAR* Context) const;

	// 프리셋 표 (DefaultGame.ini에서 조정)
	UPROPERTY(Config)
	TArray<FLCOGraphicsPreset> GraphicsPresets;

	// 패키징 게임 시작 시 일반 텍스처 최대 해상도 제한 적용 여부.
	UPROPERTY(Config)
	bool bApplyTextureSizeLimit = true;

	TMap<FName, int32> StartupBaseTextureGroupSizes;
	TMap<FName, int32> StartupAppliedTextureGroupSizes;
	int32 StartupTextureSizeLimit = 0;
	int32 StartupWindowViewSizeLimit = 0;
	int32 StartupIconSizeLimit = 0;
	int32 StartupDistanceFieldAtlasMaxSizeZ = 0;
	int32 DefaultDistanceFieldAtlasMaxSizeZ = 0;
	bool bStartupDistanceFieldAtlasCaptured = false;
	int32 StartupNanite = 1;
	int32 StartupNanitePoolSizeMB = 0;
	int32 DefaultNanitePoolSizeMB = 0;
	bool bStartupRestartGraphicsCaptured = false;
	bool bMotionBlurBeforeGraphicsConfirm = true;
	bool bGraphicsConfirmChangedMotionBlur = false;

	// 제한 대상 텍스처 그룹 (TEXTUREGROUP_World 등)
	UPROPERTY(Config)
	TArray<FString> TextureSizeLimitGroups;

	// 일반 상한 / 일반 예외 목록과 별도로 전용 상한만 적용하는 그룹.
	UPROPERTY(Config)
	FName WindowViewTextureGroup = TEXT("TEXTUREGROUP_Skybox");

	// TextureCube는 그룹 LOD 상한을 무시하므로 시작 시 직접 밉을 제한한다.
	UPROPERTY(Config)
	TSoftObjectPtr<UTextureCube> WindowViewCubeTexture = TSoftObjectPtr<UTextureCube>(FSoftObjectPath(TEXT("/Game/HDRI/Outdoor_Tex_2K.Outdoor_Tex_2K")));

	// 맵 이동 / GC 후 원본 크기로 다시 로드되지 않도록 유지한다.
	UPROPERTY(Transient)
	TObjectPtr<UTextureCube> LoadedWindowViewCube;

	UPROPERTY(Config)
	FName IconTextureGroup = TEXT("TEXTUREGROUP_Project02");

	// 제한 예외 텍스처 그룹 (UI, 증거물 / 문서 / 로고 = TEXTUREGROUP_Project01 "LCO Important")
	UPROPERTY(Config)
	TArray<FString> TextureSizeLimitExemptGroups;

	// 설정창에서 고른 프리셋 (적용 전 포함)
	int32 PendingGraphicsPreset = DefaultGraphicsPreset;

	// 마지막으로 확정된 프리셋 (되돌리기 기준, 세이브에 저장)
	int32 ConfirmedGraphicsPreset = DefaultGraphicsPreset;

	// 지금 실제로 적용된 프리셋 (ApplyPresetCVars 기준, 동적 해상도 토글에 사용)
	mutable int32 AppliedGraphicsPreset = DefaultGraphicsPreset;

	// LCO_Settings 파일을 불러왔는지 (없으면 새 사용자)
	bool bSettingsFileLoaded = false;

	// 마지막으로 확정된 화면 모드 / 해상도 (확인 창에서 되돌릴 때 사용, 품질은 ConfirmedGraphicsPreset)
	EWindowMode::Type ConfirmedWindowMode = EWindowMode::Windowed;
	FIntPoint ConfirmedResolution = FIntPoint::ZeroValue;
	bool bConfirmedVSync = false;
	float ConfirmedFrameRateLimit = 0.f;

	// 적용 후 유지 / 되돌리기 선택을 기다리는 중
	bool bWaitingGraphicsConfirm = false;

	static const FString SettingsSlotName;
	static constexpr int32 SettingsUserIndex = 0;

	// 불러온 설정 (감도 / 반전 / 밝기 / 모션 블러)
	UPROPERTY()
	TObjectPtr<ULCOGameSettingsSaveGame> Settings;
};
