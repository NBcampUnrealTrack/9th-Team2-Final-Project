#pragma once

#include "CoreMinimal.h"
#include "AudioDeviceHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCOAudioSettingsSubsystem.generated.h"

class USoundClass;
class USoundMix;
class FAudioDevice;

UENUM(BlueprintType)
enum class ELCOAudioVolumeChannel : uint8
{
	Master,
	BGM,
	SFX,
	Voice
};

UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOAudioSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	ULCOAudioSettingsSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "LCO|Audio")
	void SetVolume(ELCOAudioVolumeChannel Channel, float Volume, bool bSaveImmediately = true);

	UFUNCTION(BlueprintPure, Category = "LCO|Audio")
	float GetVolume(ELCOAudioVolumeChannel Channel) const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Audio")
	void ApplyAudioSettings();

	UFUNCTION(BlueprintCallable, Category = "LCO|Audio")
	void SaveAudioSettings();

	// 모든 음량을 기본값(100%)으로 되돌리고 적용 + 저장
	UFUNCTION(BlueprintCallable, Category = "LCO|Audio")
	void ResetToDefaults();

private:
	void LoadAudioSettings();
	void HandleWorldRegisteredToAudioDevice(const UWorld* World, Audio::FDeviceId AudioDeviceId);
	bool ShouldHandleWorld(const UWorld* World) const;
	void ApplyAudioSettingsForWorld(const UWorld* World);

	// 지정한 오디오 장치에 직접 믹스 Push + 클래스별 음량 적용
	// (월드 등록 알림 시점에는 World->GetAudioDevice()가 아직 기본 장치를 돌려주므로 장치 ID로 직접 찾아서 씀. PIE는 세션마다 장치가 따로)
	void ApplyAudioSettingsToDevice(FAudioDevice* AudioDevice, Audio::FDeviceId AudioDeviceId, const UWorld* World);
	void EnsureSoundMixActive(FAudioDevice* AudioDevice, Audio::FDeviceId AudioDeviceId, const UWorld* World, USoundMix* SoundMix);
	void ApplyClassVolume(FAudioDevice* AudioDevice, USoundMix* SoundMix, USoundClass* SoundClass, float Volume, const TCHAR* DebugName, bool bApplyToChildren);
	USoundMix* LoadSoundMix();
	USoundClass* LoadSoundClass(TObjectPtr<USoundClass>& LoadedSoundClass, const TSoftObjectPtr<USoundClass>& SoundClass, const TCHAR* DebugName, bool& bMissingAssetWarningLogged);

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Audio")
	TSoftObjectPtr<USoundMix> GameAudioSoundMix;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Audio")
	TSoftObjectPtr<USoundClass> MasterSoundClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Audio")
	TSoftObjectPtr<USoundClass> BGMSoundClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Audio")
	TSoftObjectPtr<USoundClass> SFXSoundClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Audio")
	TSoftObjectPtr<USoundClass> VoiceSoundClass;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> LoadedGameAudioSoundMix;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> LoadedMasterSoundClass;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> LoadedBGMSoundClass;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> LoadedSFXSoundClass;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> LoadedVoiceSoundClass;

	// 장치별로 마지막에 믹스를 Push한 월드 (같은 장치·같은 월드면 다시 Push하지 않음)
	TMap<Audio::FDeviceId, uint32> SoundMixPushedWorldIdByDevice;
	FDelegateHandle AudioDeviceRegistrationHandle;

	bool bMissingSoundMixWarningLogged = false;
	bool bMissingMasterSoundClassWarningLogged = false;
	bool bMissingBGMSoundClassWarningLogged = false;
	bool bMissingSFXSoundClassWarningLogged = false;
	bool bMissingVoiceSoundClassWarningLogged = false;

	float MasterVolume = 1.0f;
	float BGMVolume = 1.0f;
	float SFXVolume = 1.0f;
	float VoiceVolume = 1.0f;

	static const FString SaveSlotName;
	static constexpr int32 SaveUserIndex = 0;
};
