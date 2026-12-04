#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOSenseVolume.generated.h"

class UBoxComponent;
class UDataTable;

// 감각(직감) 성공 영역. 플레이어가 이 박스 안에서 감각을 사용하면 성공으로 판정한다
// 레벨에 배치하고 박스 크기를 영역에 맞춘다
//
// [아이템 연동] 직감 = 아직 찾지 못한 물건을 느끼는 능력
// - TargetItemIDs에 아이템 ID(DT_ItemData 행 이름)를 고르면,
//   그 아이템이 아직 이 박스 안에 남아 있을 때만 감지됨
//   · 박스 안의 필드 아이템(ALCOFieldItem)이 아직 줍지 않은 상태
//   · 박스 안의 수납장(ALCOContainer)에 그 아이템이 아직 들어 있음
// - 플레이어가 주우면/꺼내면 더 이상 감지되지 않음 (이미 찾았으므로)
// - 비워 두면 기존과 같이 아이템 조건 없이 감지됨
// - 여러 볼륨이 겹치면 감지 가능한 볼륨 중 하나만 성공 처리:
//   Priority 높은 순 → 찾을 아이템이 있는 볼륨 우선 → 크기가 작은(더 구체적인) 볼륨 우선
UCLASS()
class LASTCHECKOUT_API ALCOSenseVolume : public AActor
{
	GENERATED_BODY()

public:
	ALCOSenseVolume();

	// Location이 박스 안에 있는지 (회전 / 스케일 반영)
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool IsLocationInside(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool IsSenseEnabled() const { return bSenseEnabled; }

	// 스토리 진행에 따라 켜고 끌 때 사용
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void SetSenseEnabled(bool bEnabled) { bSenseEnabled = bEnabled; }

	// 이 볼륨 안에서 감각을 성공했을 때 감각 컴포넌트가 호출
	void NotifySensed(AActor* Sensor);

	// 지금 이 볼륨을 감지할 수 있는지 (켜져 있음 + 찾을 아이템이 아직 박스 안에 남아 있음). 플레이어 위치는 따로 IsLocationInside로 확인
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool CanBeSensed() const;

	// 찾을 아이템이 지정되어 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool HasTargetItems() const;

	// 찾을 아이템 중 하나라도 아직 박스 안에 남아 있는지 (지정이 없으면 true)
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool HasUnfoundTargetItems() const;

	// 박스 안에서 아직 찾지 못한 대상 액터 목록 (필드 아이템 / 수납장). OnSensed에서 강조 연출할 때 사용
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	TArray<AActor*> GetUnfoundTargetActors() const;

	// 겹친 볼륨 중 어느 쪽을 감지할지 비교 (true면 이 볼륨이 Other보다 우선)
	bool IsPreferredOver(const ALCOSenseVolume* Other) const;

	// Sensor 위치에서 감지에 성공할 볼륨 하나를 고름 (없으면 nullptr)
	// 안에 있음 + 켜져 있음 + 찾을 아이템이 남아 있음인 볼륨 중 IsPreferredOver 기준으로 하나
	// 감각 컴포넌트는 이 함수만 호출 (판정 기준은 전부 볼륨 쪽에서 관리)
	static ALCOSenseVolume* FindBestVolume(const AActor* Sensor);

	// 에디터 드롭다운용 (아이템 DataTable의 행 이름 목록)
	UFUNCTION()
	TArray<FName> GetItemIDOptions() const;

#if WITH_EDITOR
	// 찾을 아이템 ID가 DataTable에 없거나, 박스 안에 그 아이템을 가진 필드 아이템/수납장이 없으면 Map Check 경고
	virtual void CheckForErrors() override;
#endif

protected:
	// 볼륨별 연출(단서 강조 등)은 BP에서 구현
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void OnSensed(AActor* Sensor);

	// 박스 안에서 찾을 아이템이 남아 있는 대상을 모음 (bStopAtFirst면 하나 찾으면 바로 종료)
	void CollectUnfoundTargets(TArray<AActor*>& OutActors, bool bStopAtFirst) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sense")
	TObjectPtr<UBoxComponent> Zone;

	// false면 안에서 사용해도 실패 처리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense")
	bool bSenseEnabled = true;

	// 이 볼륨에서 찾아낼 아이템 (DT_ItemData 행 이름). 하나라도 박스 안에 남아 있으면 감지됨. 비우면 아이템 조건 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Item", meta = (DisplayName = "찾을 아이템", GetOptions = "GetItemIDOptions"))
	TArray<FName> TargetItemIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sense|Photo", meta=(DisplayName="찍을 사진 CaptureID"))
	TArray<FName> TargetCaptureIDs;

	// 여러 볼륨이 겹칠 때 우선순위 (높을수록 우선). 같으면 찾을 아이템이 있는 볼륨 → 작은 볼륨 순
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense")
	int32 Priority = 0;

	// 아이템 이름 확인용 DataTable (드롭다운 / Map Check에만 사용)
	UPROPERTY(EditDefaultsOnly, Category = "Sense|Item")
	TSoftObjectPtr<UDataTable> ItemDataTable;

	// 이 볼륨에서 감각 성공 시 띄울 독백 (UI.csv 키). 비우면 DefaultMonologueKey 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Monologue")
	FName MonologueKey;

	// 볼륨별 문구가 없을 때 기본 성공 독백 (None이면 표시 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Monologue")
	FName DefaultMonologueKey = TEXT("MONOLOGUE_SENSE_SUCCESS");
};