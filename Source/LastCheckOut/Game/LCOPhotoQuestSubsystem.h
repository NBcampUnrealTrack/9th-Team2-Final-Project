#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCOPhotoQuestSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOPhotoQuestEvent);

// 촬영 스팟이 지금 찍을 수 있는 상태인지
UENUM(BlueprintType)
enum class ELCOPhotoSpotState : uint8
{
	NotQuestSpot	UMETA(DisplayName = "퀘스트 스팟 아님"),
	Allowed			UMETA(DisplayName = "촬영 가능"),
	NotAccepted		UMETA(DisplayName = "퀘스트 수락 전"),
	OutdoorFirst	UMETA(DisplayName = "야외 먼저"),
	Finished		UMETA(DisplayName = "퀘스트 끝남")
};

USTRUCT(BlueprintType)
struct FLCOPhotoSpotChecklistEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName SpotID;
	UPROPERTY(BlueprintReadOnly) bool bCaptured = false;
};

// 1막 서브퀘스트 "보고서용 현장 사진" 진행 관리
// - 수락 / 보고 여부는 상태 플래그로 저장 (StateFlag_Accepted / StateFlag_Reported)
// - 몇 장 찍었는지는 수첩에 등록된 사진(스팟 ID)으로 계산 → 따로 저장하지 않음
// - 야외 스팟을 다 찍기 전에는 본관 스팟 촬영을 막음
// - 스팟 ID는 수첩 DataTable(DT_NotebookData) 행 이름과 같아야 함
// - 선배 통화(WorkSenior)의 의뢰 / 보고 대사 노드에 들어가면 자동으로 수락 / 보고 처리
// - 보고 통화가 끝나고 RewardDelay초 뒤 이동속도 영구 보상 + 주인공 대사
// - 조절값(보상 속도, 대기 시간, 진행도 자막 시간): 프로젝트 세팅 → Game → LCO Photo Quest
// - 콘솔: LCO.PhotoQuest.Accept / LCO.PhotoQuest.Status / LCO.PhotoQuest.Reset
// 설정: Config/DefaultGame.ini [/Script/LastCheckOut.LCOPhotoQuestSubsystem] (비우면 아래 기본값)
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOPhotoQuestSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	ULCOPhotoQuestSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static ULCOPhotoQuestSubsystem* Get(const UObject* WorldContextObject);

	// 퀘스트 수락 (선배 의뢰 전화 끝)
	UFUNCTION(BlueprintCallable, Category = "LCO|PhotoQuest")
	void AcceptQuest();

	// 보고 완료 (선배 보고 전화 끝)
	UFUNCTION(BlueprintCallable, Category = "LCO|PhotoQuest")
	void MarkReported();
	void SetReportRewardDeferred(bool bDeferred);

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsAccepted() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsReported() const;

	// 수락했고 아직 보고 전
	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsInProgress() const { return IsAccepted() && !IsReported(); }

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsQuestSpot(FName SpotID) const;

	// Commission photos remain in the notebook but are not deduction evidence.
	bool IsCommissionPhoto(FName EntryID) const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsSpotCaptured(FName SpotID) const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	ELCOPhotoSpotState GetSpotState(FName SpotID) const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	int32 GetOutdoorCount() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	int32 GetMainCount() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool HasYouthPhoto() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsOutdoorComplete() const { return GetOutdoorCount() >= OutdoorSpotIDs.Num(); }

	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsMainComplete() const { return GetMainCount() >= MainSpotIDs.Num(); }

	// 보고할 수 있는 상태 (야외 + 본관 + 청년 사진)
	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	bool IsReadyToReport() const;

	// 카메라가 퀘스트 스팟 촬영에 성공하면 호출 (진행도 자막 / 이벤트)
	void HandleSpotCaptured(FName SpotID);
	UFUNCTION(BlueprintPure, Category = "LCO|PhotoQuest")
	TArray<FLCOPhotoSpotChecklistEntry> GetSpotChecklist(FName ObjectiveKey) const;

	// 청년 사진 자동 촬영 (두 번째 만남 연출 끝). 플레이어 카메라로 수첩 등록 → 본관 7/6
	UFUNCTION(BlueprintCallable, Category = "LCO|PhotoQuest")
	bool CaptureYouthPhoto();

	// 본관 첫 촬영 성공 (청년 첫 만남 연출용)
	UPROPERTY(BlueprintAssignable, Category = "LCO|PhotoQuest")
	FOnLCOPhotoQuestEvent OnFirstMainSpotCaptured;

	// 본관 스팟을 모두 찍음 (청년 두 번째 만남 연출용). 아무도 받지 않으면 바로 완료 자막
	UPROPERTY(BlueprintAssignable, Category = "LCO|PhotoQuest")
	FOnLCOPhotoQuestEvent OnMainSpotsCompleted;

	// 청년 사진까지 등록되어 보고할 수 있음
	UPROPERTY(BlueprintAssignable, Category = "LCO|PhotoQuest")
	FOnLCOPhotoQuestEvent OnReadyToReport;

	// 콘솔 테스트용: 수락 / 보고 플래그와 퀘스트 사진을 모두 지움
	void ResetForTest();

	void LogStatus() const;

	// 야외 스팟 (수첩 행 이름)
	UPROPERTY(Config)
	TArray<FName> OutdoorSpotIDs;

	// 본관 스팟 (수첩 행 이름)
	UPROPERTY(Config)
	TArray<FName> MainSpotIDs;

	// 청년 사진 (본관 7/6)
	UPROPERTY(Config)
	FName YouthPhotoID;

	UPROPERTY(Config)
	FName StateFlag_Accepted;

	UPROPERTY(Config)
	FName StateFlag_Reported;

	// 사진을 다 찍어 보고할 수 있음 (선배 통화 선택지 조건). 보고하면 꺼짐
	UPROPERTY(Config)
	FName StateFlag_ReadyToReport;

	// 선배 대화 ID / 의뢰 · 보고 마지막 노드 (여기에 들어가면 수락 / 보고 처리)
	UPROPERTY(Config)
	FName SeniorDialogueID;

	UPROPERTY(Config)
	FName AcceptNodeID;

	UPROPERTY(Config)
	FName ReportNodeID;

	// 보상 대사 (DialogueFlow_<ID>.csv) / 시작 노드
	UPROPERTY(Config)
	FName RewardDialogueID;

	UPROPERTY(Config)
	FName RewardDialogueNode;

private:
	UFUNCTION()
	void RefreshProgressFromNotebook();

	UFUNCTION()
	void HandleDialogueNodeEntered(FName DialogueID, FName NodeID);

	// 보고 통화가 끝나면(대화창이 닫히면) 보상 지급
	UFUNCTION()
	void HandleDialogueFinished(FName DialogueID, bool bCompletedNormally);

	// 보고는 기록했지만 대화창이 닫히길 기다리는 중
	bool bRewardPending = false;
	bool bReportRewardDeferred = false;

	FTimerHandle RewardTimer;
	FTimerHandle OutdoorDoneDialogueTimer;

	void TryPlayOutdoorDoneDialogue(FName SpotID);

	// 다 찍었으면 보고 가능 플래그 켜기
	void UpdateReadyToReport();

	void ApplyReportReward();
	void ScheduleRewardPresentation();
	void GiveReward();

	// 보고 통화가 끝나고 보상 대사가 뜰 때까지 F 상호작용 금지 (전화기를 다시 누르지 않게)
	void SetPlayerInteractionBlocked(bool bBlocked) const;

	UGameInstance* GetGameInstanceSafe() const;

	int32 CountCaptured(const TArray<FName>& SpotIDs) const;
	bool HasNotebookEntry(FName EntryID) const;

	void ShowProgress(FName FormatKey, int32 Count, int32 Total) const;
	void ShowMonologueKey(FName Key) const;
};
