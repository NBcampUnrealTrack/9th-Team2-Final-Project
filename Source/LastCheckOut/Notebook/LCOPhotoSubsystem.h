#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Notebook/LCONotebookTypes.h"
#include "LCOPhotoSubsystem.generated.h"

class UTexture2D;
class UTextureRenderTarget2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOPhotoChanged, FName, CaptureID);

/**
 * 카메라로 실제 찍은 사진 관리 (GameInstance 단위라 레벨 이동해도 유지)
 *
 * - CaptureID → 사진 텍스처 보관. 수첩 / 알림 / 카메라 팝업은 GetEntryImage로 꺼내 씀
 *   (실사진이 없으면 수첩 항목의 Image = DT_NotebookData 이미지로 대체)
 * - 수첩 항목(FLCONotebookEntry.Image)에는 넣지 않음: 런타임 텍스처는 세이브 파일에 저장되지 않기 때문
 *   파일 이름이 CaptureID라 세이브에는 따로 저장할 항목이 없음 (수첩 항목 ID로 다시 찾음)
 *
 * [파일 위치] Saved/Photos/
 *   _Session/<CaptureID>.png   : 지금 플레이 중에 찍은 사진 (촬영 즉시 저장)
 *   <세이브 슬롯>/<CaptureID>.png : 저장에 성공하면 _Session을 통째로 복사
 *   → 저장하지 않고 끄거나 새 게임을 시작해도 기존 세이브의 사진은 그대로 남음
 *
 * [촬영 방식] 플레이어 화면을 UI 없이 스크린샷으로 받아(다음 그리기 때) 가운데를 잘라 줄여서 사용
 *   → 노출 / Lumen / 맵 포스트 프로세스(1993 필름 톤)가 보이는 화면과 똑같음. 한 프레임 늦게 완성되므로 콜백으로 전달
 *
 * [흐름]
 *   촬영      : LCOCameraCaptureComponent → RequestScreenPhoto
 *   저장 성공  : LCOSaveManager → CommitSessionToSlot
 *   불러오기   : LCOSaveManager::ApplyLoadedData → RestoreFromSlot (수첩 복원보다 먼저)
 *   새 게임    : LCOGameMode::StartNewGameProgress → ClearSession
 */
UCLASS()
class LASTCHECKOUT_API ULCOPhotoSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULCOPhotoSubsystem* Get(const UObject* WorldContextObject);

	// 수첩 항목에 표시할 이미지: 실사진 → 없으면 Entry.Image (WorldContext에서 서브시스템을 못 찾아도 Entry.Image)
	static UTexture2D* ResolveEntryImage(const UObject* WorldContextObject, const FLCONotebookEntry& Entry);

	// ---------- 조회 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|Photo")
	bool HasPhoto(FName CaptureID) const;

	// 실사진 (없으면 nullptr)
	UFUNCTION(BlueprintPure, Category = "LCO|Photo")
	UTexture2D* GetPhotoTexture(FName CaptureID) const;

	// 실사진 → 없으면 Entry.Image
	UFUNCTION(BlueprintPure, Category = "LCO|Photo")
	UTexture2D* GetEntryImage(const FLCONotebookEntry& Entry) const;

	// 카메라로 실제 촬영한(또는 세이브에서 불러온) 사진 텍스처인지 (데이터 테이블의 아이콘 / 이미지 에셋이면 false)
	bool IsCapturedPhoto(const UTexture2D* Texture) const;

	// ---------- 촬영 ----------

	// 지금 화면(UI 제외)을 OutputSize로 잘라 줄여 PNG(_Session/<CaptureID>.png) 저장 + 텍스처 등록
	// 완성되면 OnDone(텍스처) 호출. 실패 / 시간 초과면 OnDone(nullptr). 같은 프레임의 요청은 스크린샷 한 장을 같이 씀
	void RequestScreenPhoto(FName CaptureID, FIntPoint OutputSize, TFunction<void(UTexture2D*)> OnDone);

	// 스크린샷을 기다리는 중인지 (알림이 사진 완성을 기다릴 때 사용)
	UFUNCTION(BlueprintPure, Category = "LCO|Photo")
	bool IsPhotoPending(FName CaptureID) const;

	// 마지막으로 찍은 사진의 평균 밝기 (0~1, 플래시 세기 조절용). 찍은 적 없으면 0.5
	UFUNCTION(BlueprintPure, Category = "LCO|Photo")
	float GetLastPhotoLuminance() const { return LastPhotoLuminance; }

	// 렌더 타깃을 읽어 PNG로 저장하고 텍스처로 등록 (예비용). 실패하면 nullptr
	UTexture2D* SavePhotoFromRenderTarget(FName CaptureID, UTextureRenderTarget2D* RenderTarget);

	// 스크린샷 대기 시간 초과(초). 창이 최소화되는 등 그리기가 멈추면 이 시간 뒤 실패 처리
	float ScreenshotTimeout = 1.5f;

	// ---------- 세이브 연동 ----------

	// 저장 성공 시: 슬롯 폴더를 비우고 _Session의 사진을 복사
	bool CommitSessionToSlot(const FString& SlotName);
	void RemoveSlotPhotos(const FString& SlotName);

	// 불러오기 시: 메모리 / _Session을 비우고 슬롯 폴더 사진을 _Session으로 복사한 뒤, EntryIDs에 해당하는 사진만 로드
	void RestoreFromSlot(const FString& SlotName, const TArray<FName>& EntryIDs);

	// 새 게임 시: 메모리와 _Session 폴더 비우기 (슬롯 폴더는 다음 저장 때 교체)
	UFUNCTION(BlueprintCallable, Category = "LCO|Photo")
	void ClearSession();

	// 사진이 추가 / 교체될 때 (None = 전체가 바뀜: 불러오기 / 새 게임)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Photo")
	FOnLCOPhotoChanged OnPhotoChanged;

	// ---------- 경로 ----------

	static FString GetPhotoRootDir();
	static FString GetSessionDir();
	static FString GetSlotDir(const FString& SlotName);
	static FString GetPhotoFilePath(const FString& Directory, FName CaptureID);

	virtual void Deinitialize() override;

private:
	struct FPendingPhotoRequest
	{
		FName CaptureID;
		FIntPoint OutputSize;
		TFunction<void(UTexture2D*)> OnDone;
	};

	// UGameViewportClient::OnScreenshotCaptured (UI 제외 화면 픽셀)
	void HandleScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	bool HandleScreenshotTimeout(float DeltaTime);
	void FinishPendingRequests(const TArray<FColor>* Colors, int32 Width, int32 Height);
	void UnbindScreenshot();

	// 픽셀 저장(PNG) + 텍스처 등록 공용
	UTexture2D* RegisterPhotoPixels(FName CaptureID, TArray<FColor>& Pixels, int32 Width, int32 Height);

	// 화면 픽셀 → 출력 비율로 가운데 자르고 박스 필터로 줄이기
	static void CropAndResize(const TArray<FColor>& Src, int32 SrcW, int32 SrcH, int32 DstW, int32 DstH, TArray<FColor>& OutPixels);

	TArray<FPendingPhotoRequest> PendingRequests;
	FDelegateHandle ScreenshotHandle;
	FTSTicker::FDelegateHandle TimeoutHandle;
	float LastPhotoLuminance = 0.5f;

	// BGRA 8비트 픽셀 → 런타임 텍스처
	static UTexture2D* CreateTextureFromPixels(const TArray<FColor>& Pixels, int32 Width, int32 Height, FName CaptureID);

	// PNG 파일 → 런타임 텍스처 (실패하면 nullptr)
	static UTexture2D* LoadTextureFromPNG(const FString& FilePath, FName CaptureID);

	// 폴더를 지우고 다시 만듦
	static void ResetDirectory(const FString& Directory);

	// Src 폴더의 *.png를 Dst 폴더로 복사 (Dst는 먼저 비움)
	static int32 CopyPhotos(const FString& SrcDir, const FString& DstDir);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTexture2D>> Photos;
};
