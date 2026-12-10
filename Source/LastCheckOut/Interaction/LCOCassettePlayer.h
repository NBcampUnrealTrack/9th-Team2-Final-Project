#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "Save/LCOSaveableActor.h"
#include "LCOCassettePlayer.generated.h"

class ALCOCassettePlayer;
class UAudioComponent;
class UInventoryComponent;
class USoundBase;

// 카세트 1종류: 아이템 ID → 재생할 소리
USTRUCT(BlueprintType)
struct FLCOCassetteEntry
{
	GENERATED_BODY()

	// 카세트 아이템 ID (DT_ItemData에 등록된 ID)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette")
	FName ItemID;

	// 재생할 소리 (녹음 음성 / 음악). Looping은 끄고 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette")
	TObjectPtr<USoundBase> Sound;

	// 자막 / 대사 텍스트 (UI 연결용. 이 클래스는 표시하지 않음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette", meta = (MultiLine = "true"))
	FText Subtitle;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCassettePlaybackSignature, ALCOCassettePlayer*, Player, FName, ItemID);

// 카세트 플레이어 (라디오 등): 카세트를 들고 상호작용하면 카세트 종류에 따라 다른 소리를 재생
// - 상호작용 부품 = LCOInteract 컴포넌트 (BP에서 추가. InputID는 비워도 됨)
// - bConsumeCassette = false (기본): 카세트는 인벤토리에 그대로 남음
//   bConsumeCassette = true: 넣은 카세트는 인벤토리에서 소모되고 플레이어에 남음 (돌려주지 않음)
// - F 동작 (위에서부터 우선)
//   1) 재생 중 → 정지
//   2) 인벤토리에 Cassettes에 등록된 카세트가 있음 → 그 카세트 재생 (기존 카세트는 교체)
//      여러 개면 아직 재생한 적 없는 카세트 우선, 모두 재생했으면 현재 카세트 다음 것 (배열 순서로 순환)
//   3) 넣어둔 카세트가 있음 → 처음부터 다시 재생
//   4) 아무것도 없음 → OnCassetteMissing (문구: MissingCassettePrompt)
// - 소리는 CassetteAudio 컴포넌트로 재생 (위치 / Attenuation은 BP에서 설정)
// - 저장: 넣었던 카세트 목록 (마지막 = 현재 들어 있는 카세트). 재생 위치는 저장하지 않음 (로드 시 정지 상태)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOCassettePlayer : public AActor, public ILCOInteractionReceiver, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOCassettePlayer();

	// ILCOInteractionReceiver
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// ILCOSaveableActor
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	// 현재 들어 있는 카세트 재생 (처음부터). 카세트가 없으면 무시
	UFUNCTION(BlueprintCallable, Category = "Cassette")
	void PlayCurrentCassette();

	// 재생 정지
	UFUNCTION(BlueprintCallable, Category = "Cassette")
	void StopCassette();

	UFUNCTION(BlueprintPure, Category = "Cassette")
	bool IsPlaying() const { return bPlaying; }

	// 현재 들어 있는 카세트 ID (없으면 None)
	UFUNCTION(BlueprintPure, Category = "Cassette")
	FName GetCurrentCassette() const { return InsertedCassettes.IsEmpty() ? NAME_None : InsertedCassettes.Last(); }

	// 이 플레이어에 넣은 적이 있는 카세트인지
	UFUNCTION(BlueprintPure, Category = "Cassette")
	bool HasInsertedCassette(FName ItemID) const { return InsertedCassettes.Contains(ItemID); }

	// 카세트 항목 찾기 (자막 등). 없으면 false
	UFUNCTION(BlueprintPure, Category = "Cassette")
	bool FindCassetteEntry(FName ItemID, FLCOCassetteEntry& OutEntry) const;

	// 재생이 시작될 때 (넣었을 때 / 다시 재생할 때)
	UPROPERTY(BlueprintAssignable, Category = "Cassette")
	FOnCassettePlaybackSignature OnPlaybackStartedDelegate;

	// 끝까지 재생됐을 때 (정지 / 교체로 끊기면 호출되지 않음). 스토리 / 수첩 갱신용
	UPROPERTY(BlueprintAssignable, Category = "Cassette")
	FOnCassettePlaybackSignature OnPlaybackFinishedDelegate;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- BP 연출 이벤트 ----------

	// 새 카세트를 넣었을 때 (넣는 소리 / 카세트 메시 표시). 직후 OnPlaybackStarted가 호출됨
	UFUNCTION(BlueprintImplementableEvent, Category = "Cassette")
	void OnCassetteInserted(FName ItemID);

	// 재생이 시작될 때 (자막 시작, 릴 회전 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "Cassette")
	void OnPlaybackStarted(FName ItemID);

	// 재생이 멈췄을 때. bFinished: 끝까지 재생됐으면 true, 플레이어가 멈췄거나 교체됐으면 false
	UFUNCTION(BlueprintImplementableEvent, Category = "Cassette")
	void OnPlaybackStopped(FName ItemID, bool bFinished);

	// 카세트가 없는데 상호작용했을 때 (안내 소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "Cassette")
	void OnCassetteMissing();

	// 연출 없이 모습만 맞출 때 (BeginPlay, 저장 복원). CurrentItemID: 들어 있는 카세트 (없으면 None)
	UFUNCTION(BlueprintImplementableEvent, Category = "Cassette")
	void OnCassettePlayerInitialized(FName CurrentItemID);

	// ---------- 컴포넌트 ----------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cassette")
	TObjectPtr<UAudioComponent> CassetteAudio;

	// ---------- 설정값 ----------

	// 넣을 수 있는 카세트 목록 (배열 순서 = 여러 개 가지고 있을 때 우선순위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette")
	TArray<FLCOCassetteEntry> Cassettes;

	// 카세트 넣을 때 소리 (비우면 없음. BP OnCassetteInserted에서 처리해도 됨)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Sound")
	TObjectPtr<USoundBase> InsertSound;

	// 플레이어가 정지할 때 소리 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Sound")
	TObjectPtr<USoundBase> StopSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Prompt")
	FText InsertPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Prompt")
	FText PlayPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Prompt")
	FText StopPrompt;

	// 넣을 카세트도, 들어 있는 카세트도 없을 때
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette|Prompt")
	FText MissingCassettePrompt;

	// true: 넣으면 인벤토리에서 소모 / false: 카세트를 들고 있으면 소모 없이 재생
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cassette")
	bool bConsumeCassette = false;

private:
	// 인벤토리에서 재생할 카세트 고르기 (재생한 적 없는 것 우선, 그다음 현재 다음 것부터 순환). 없으면 None
	FName FindCassetteToInsert(const AActor* Interactor) const;

	// 카세트 넣고 재생 (bConsumeCassette면 1개 소모)
	void InsertCassette(FName ItemID, UInventoryComponent* Inventory);

	// 재생 중이면 끊음 (bFinished = false로 OnPlaybackStopped)
	void StopInternal(bool bPlayStopSound);

	const FLCOCassetteEntry* FindEntry(FName ItemID) const;

	UFUNCTION()
	void HandleAudioFinished();

	// 넣었던 카세트 (넣은 순서, 마지막 = 현재 들어 있는 카세트)
	TArray<FName> InsertedCassettes;

	bool bPlaying = false;

	// Stop()으로 끊을 때도 OnAudioFinished가 불리므로, 그때는 "끝까지 재생"으로 처리하지 않음
	bool bIgnoreAudioFinished = false;
};
