#include "Notebook/LCOPhotoSubsystem.h"
#include "LastCheckOut.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "TextureResource.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"

namespace
{
	const TCHAR* LCOPhotoSessionFolder = TEXT("_Session");

	IImageWrapperModule& GetImageWrapperModule()
	{
		return FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	}
}

ULCOPhotoSubsystem* ULCOPhotoSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<ULCOPhotoSubsystem>() : nullptr;
}

UTexture2D* ULCOPhotoSubsystem::ResolveEntryImage(const UObject* WorldContextObject, const FLCONotebookEntry& Entry)
{
	const ULCOPhotoSubsystem* PhotoSubsystem = Get(WorldContextObject);
	return PhotoSubsystem ? PhotoSubsystem->GetEntryImage(Entry) : Entry.Image.Get();
}

// ---------- 조회 ----------

bool ULCOPhotoSubsystem::HasPhoto(FName CaptureID) const
{
	return GetPhotoTexture(CaptureID) != nullptr;
}

UTexture2D* ULCOPhotoSubsystem::GetPhotoTexture(FName CaptureID) const
{
	const TObjectPtr<UTexture2D>* Found = CaptureID.IsNone() ? nullptr : Photos.Find(CaptureID);
	return Found ? Found->Get() : nullptr;
}

UTexture2D* ULCOPhotoSubsystem::GetEntryImage(const FLCONotebookEntry& Entry) const
{
	UTexture2D* Photo = GetPhotoTexture(Entry.EntryID);
	return Photo ? Photo : Entry.Image.Get();
}

bool ULCOPhotoSubsystem::IsCapturedPhoto(const UTexture2D* Texture) const
{
	if (!Texture)
	{
		return false;
	}
	for (const TPair<FName, TObjectPtr<UTexture2D>>& Pair : Photos)
	{
		if (Pair.Value.Get() == Texture)
		{
			return true;
		}
	}
	return false;
}

// ---------- 촬영 ----------

UTexture2D* ULCOPhotoSubsystem::SavePhotoFromRenderTarget(FName CaptureID, UTextureRenderTarget2D* RenderTarget)
{
	if (CaptureID.IsNone() || !RenderTarget)
	{
		return nullptr;
	}

	FTextureRenderTargetResource* Resource = RenderTarget->GameThread_GetRenderTargetResource();
	if (!Resource)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] SavePhoto failed: no render target resource (%s)"), *CaptureID.ToString());
		return nullptr;
	}

	// ReadPixels는 렌더링이 끝날 때까지 기다림 (촬영 순간 한 번이라 허용)
	TArray<FColor> Pixels;
	FReadSurfaceDataFlags ReadFlags(RCM_UNorm);
	ReadFlags.SetLinearToGamma(false);
	if (!Resource->ReadPixels(Pixels, ReadFlags) || Pixels.Num() == 0)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] SavePhoto failed: ReadPixels (%s)"), *CaptureID.ToString());
		return nullptr;
	}

	const int32 Width = RenderTarget->SizeX;
	const int32 Height = RenderTarget->SizeY;
	if (Pixels.Num() != Width * Height)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] SavePhoto failed: pixel count mismatch (%s)"), *CaptureID.ToString());
		return nullptr;
	}

	return RegisterPhotoPixels(CaptureID, Pixels, Width, Height);
}

UTexture2D* ULCOPhotoSubsystem::RegisterPhotoPixels(FName CaptureID, TArray<FColor>& Pixels, int32 Width, int32 Height)
{
	if (CaptureID.IsNone() || Width <= 0 || Height <= 0 || Pixels.Num() != Width * Height)
	{
		return nullptr;
	}

	// 화면 / 렌더 타깃 알파가 0으로 나오는 경우가 있어 불투명으로 고정 + 평균 밝기
	double LuminanceSum = 0.0;
	for (FColor& Pixel : Pixels)
	{
		Pixel.A = 255;
		LuminanceSum += (0.2126 * Pixel.R + 0.7152 * Pixel.G + 0.0722 * Pixel.B) / 255.0;
	}
	LastPhotoLuminance = static_cast<float>(LuminanceSum / Pixels.Num());

	// PNG 저장 (_Session)
	TSharedPtr<IImageWrapper> Wrapper = GetImageWrapperModule().CreateImageWrapper(EImageFormat::PNG);
	if (Wrapper.IsValid() && Wrapper->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), Width, Height, ERGBFormat::BGRA, 8))
	{
		const FString SessionDir = GetSessionDir();
		IFileManager::Get().MakeDirectory(*SessionDir, /*Tree*/ true);

		const FString FilePath = GetPhotoFilePath(SessionDir, CaptureID);
		const TArray64<uint8>& Compressed = Wrapper->GetCompressed(100);
		if (!FFileHelper::SaveArrayToFile(Compressed, *FilePath))
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] SavePhoto: PNG write failed -> %s (texture is still used this session)"), *FilePath);
		}
	}

	UTexture2D* Texture = CreateTextureFromPixels(Pixels, Width, Height, CaptureID);
	if (!Texture)
	{
		return nullptr;
	}

	Photos.Add(CaptureID, Texture);
	OnPhotoChanged.Broadcast(CaptureID);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhoto] SavePhoto %s (%dx%d, Luminance = %.2f)"), *CaptureID.ToString(), Width, Height, LastPhotoLuminance);
	return Texture;
}

// ---------- 스크린샷 촬영 ----------

void ULCOPhotoSubsystem::RequestScreenPhoto(FName CaptureID, FIntPoint OutputSize, TFunction<void(UTexture2D*)> OnDone)
{
	if (CaptureID.IsNone() || !GEngine || !GEngine->GameViewport)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] RequestScreenPhoto failed: no game viewport (%s)"), *CaptureID.ToString());
		if (OnDone)
		{
			OnDone(nullptr);
		}
		return;
	}

	FPendingPhotoRequest& Request = PendingRequests.AddDefaulted_GetRef();
	Request.CaptureID = CaptureID;
	Request.OutputSize = FIntPoint(FMath::Max(64, OutputSize.X), FMath::Max(64, OutputSize.Y));
	Request.OnDone = MoveTemp(OnDone);

	// 이미 요청 중이면 같은 스크린샷을 같이 씀
	if (ScreenshotHandle.IsValid())
	{
		return;
	}

	// 델리게이트가 묶여 있으면 엔진이 파일로 저장하지 않고 픽셀만 넘겨줌
	// bShowUI = false : UMG(뷰파인더 / 플래시 등)를 빼고 3D 화면만
	ScreenshotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &ThisClass::HandleScreenshotCaptured);
	FScreenshotRequest::RequestScreenshot(/*bInShowUI*/ false, /*bAddFilenameSuffix*/ false);

	TimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::HandleScreenshotTimeout), FMath::Max(0.1f, ScreenshotTimeout));
}

bool ULCOPhotoSubsystem::IsPhotoPending(FName CaptureID) const
{
	return PendingRequests.ContainsByPredicate([CaptureID](const FPendingPhotoRequest& Request) { return Request.CaptureID == CaptureID; });
}

void ULCOPhotoSubsystem::HandleScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UnbindScreenshot();
	FinishPendingRequests(&Colors, Width, Height);
}

bool ULCOPhotoSubsystem::HandleScreenshotTimeout(float /*DeltaTime*/)
{
	TimeoutHandle.Reset();
	UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] Screenshot timeout -> fallback image"));
	UnbindScreenshot();
	FinishPendingRequests(nullptr, 0, 0);
	return false;
}

void ULCOPhotoSubsystem::UnbindScreenshot()
{
	if (ScreenshotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);
		ScreenshotHandle.Reset();
	}
	if (TimeoutHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimeoutHandle);
		TimeoutHandle.Reset();
	}
}

void ULCOPhotoSubsystem::FinishPendingRequests(const TArray<FColor>* Colors, int32 Width, int32 Height)
{
	// 콜백 안에서 새 요청이 들어와도 섞이지 않게 먼저 꺼냄
	TArray<FPendingPhotoRequest> Requests = MoveTemp(PendingRequests);
	PendingRequests.Reset();

	const bool bValid = Colors && Width > 0 && Height > 0 && Colors->Num() == Width * Height;
	for (FPendingPhotoRequest& Request : Requests)
	{
		UTexture2D* Texture = nullptr;
		if (bValid)
		{
			TArray<FColor> Pixels;
			CropAndResize(*Colors, Width, Height, Request.OutputSize.X, Request.OutputSize.Y, Pixels);
			Texture = RegisterPhotoPixels(Request.CaptureID, Pixels, Request.OutputSize.X, Request.OutputSize.Y);
		}

		if (Request.OnDone)
		{
			Request.OnDone(Texture);
		}
	}
}

void ULCOPhotoSubsystem::CropAndResize(const TArray<FColor>& Src, int32 SrcW, int32 SrcH, int32 DstW, int32 DstH, TArray<FColor>& OutPixels)
{
	OutPixels.SetNumUninitialized(DstW * DstH);

	// 출력 비율에 맞춰 가운데 영역 선택
	const double DstAspect = static_cast<double>(DstW) / DstH;
	double CropW = SrcW;
	double CropH = SrcW / DstAspect;
	if (CropH > SrcH)
	{
		CropH = SrcH;
		CropW = SrcH * DstAspect;
	}
	const double OffsetX = (SrcW - CropW) * 0.5;
	const double OffsetY = (SrcH - CropH) * 0.5;
	const double ScaleX = CropW / DstW;
	const double ScaleY = CropH / DstH;

	for (int32 Y = 0; Y < DstH; ++Y)
	{
		const int32 Y0 = FMath::Clamp(FMath::FloorToInt(OffsetY + Y * ScaleY), 0, SrcH - 1);
		const int32 Y1 = FMath::Clamp(FMath::CeilToInt(OffsetY + (Y + 1) * ScaleY), Y0 + 1, SrcH);
		for (int32 X = 0; X < DstW; ++X)
		{
			const int32 X0 = FMath::Clamp(FMath::FloorToInt(OffsetX + X * ScaleX), 0, SrcW - 1);
			const int32 X1 = FMath::Clamp(FMath::CeilToInt(OffsetX + (X + 1) * ScaleX), X0 + 1, SrcW);

			// 박스 필터 (줄일 때 계단 / 깜빡임 방지)
			uint32 R = 0, G = 0, B = 0, Count = 0;
			for (int32 SY = Y0; SY < Y1; ++SY)
			{
				const FColor* Row = Src.GetData() + SY * SrcW;
				for (int32 SX = X0; SX < X1; ++SX)
				{
					R += Row[SX].R;
					G += Row[SX].G;
					B += Row[SX].B;
					++Count;
				}
			}
			Count = FMath::Max(1u, Count);
			OutPixels[Y * DstW + X] = FColor(R / Count, G / Count, B / Count, 255);
		}
	}
}

void ULCOPhotoSubsystem::Deinitialize()
{
	UnbindScreenshot();
	PendingRequests.Reset();
	Super::Deinitialize();
}

// ---------- 세이브 연동 ----------

bool ULCOPhotoSubsystem::CommitSessionToSlot(const FString& SlotName)
{
	if (SlotName.IsEmpty()) return false;
	TArray<FString> Files;
	const FString SessionDir = GetSessionDir();
	IFileManager::Get().FindFiles(Files, *(SessionDir / TEXT("*.png")), true, false);
	return CopyPhotos(SessionDir, GetSlotDir(SlotName)) == Files.Num();
}

void ULCOPhotoSubsystem::RemoveSlotPhotos(const FString& SlotName)
{
	IFileManager::Get().DeleteDirectory(*GetSlotDir(SlotName), false, true);
}

void ULCOPhotoSubsystem::RestoreFromSlot(const FString& SlotName, const TArray<FName>& EntryIDs)
{
	Photos.Empty();

	const FString SessionDir = GetSessionDir();
	CopyPhotos(GetSlotDir(SlotName), SessionDir);

	int32 Loaded = 0;
	for (const FName& EntryID : EntryIDs)
	{
		const FString FilePath = GetPhotoFilePath(SessionDir, EntryID);
		if (EntryID.IsNone() || !IFileManager::Get().FileExists(*FilePath))
		{
			continue;
		}

		if (UTexture2D* Texture = LoadTextureFromPNG(FilePath, EntryID))
		{
			Photos.Add(EntryID, Texture);
			++Loaded;
		}
	}

	OnPhotoChanged.Broadcast(NAME_None);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhoto] RestoreFromSlot %s: %d photos loaded"), *SlotName, Loaded);
}

void ULCOPhotoSubsystem::ClearSession()
{
	Photos.Empty();
	ResetDirectory(GetSessionDir());
	OnPhotoChanged.Broadcast(NAME_None);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhoto] ClearSession"));
}

// ---------- 경로 ----------

FString ULCOPhotoSubsystem::GetPhotoRootDir()
{
	return FPaths::ProjectSavedDir() / TEXT("Photos");
}

FString ULCOPhotoSubsystem::GetSessionDir()
{
	return GetPhotoRootDir() / LCOPhotoSessionFolder;
}

FString ULCOPhotoSubsystem::GetSlotDir(const FString& SlotName)
{
	return GetPhotoRootDir() / SlotName;
}

FString ULCOPhotoSubsystem::GetPhotoFilePath(const FString& Directory, FName CaptureID)
{
	return Directory / (CaptureID.ToString() + TEXT(".png"));
}

// ---------- 내부 ----------

UTexture2D* ULCOPhotoSubsystem::CreateTextureFromPixels(const TArray<FColor>& Pixels, int32 Width, int32 Height, FName CaptureID)
{
	if (Width <= 0 || Height <= 0 || Pixels.Num() != Width * Height)
	{
		return nullptr;
	}

	const FName TextureName = MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(),
		FName(*FString::Printf(TEXT("T_Photo_%s"), *CaptureID.ToString())));
	UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, TextureName);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}

	Texture->SRGB = true;
	Texture->Filter = TF_Bilinear;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;

	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();

	Texture->UpdateResource();
	return Texture;
}

UTexture2D* ULCOPhotoSubsystem::LoadTextureFromPNG(const FString& FilePath, FName CaptureID)
{
	TArray<uint8> FileData;
	if (!FFileHelper::LoadFileToArray(FileData, *FilePath))
	{
		return nullptr;
	}

	TSharedPtr<IImageWrapper> Wrapper = GetImageWrapperModule().CreateImageWrapper(EImageFormat::PNG);
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(FileData.GetData(), FileData.Num()))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] LoadPNG failed: invalid PNG %s"), *FilePath);
		return nullptr;
	}

	TArray64<uint8> Raw;
	if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] LoadPNG failed: decode %s"), *FilePath);
		return nullptr;
	}

	const int32 Width = static_cast<int32>(Wrapper->GetWidth());
	const int32 Height = static_cast<int32>(Wrapper->GetHeight());
	if (Raw.Num() != static_cast<int64>(Width) * Height * 4)
	{
		return nullptr;
	}

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Width * Height);
	FMemory::Memcpy(Pixels.GetData(), Raw.GetData(), Raw.Num());
	return CreateTextureFromPixels(Pixels, Width, Height, CaptureID);
}

void ULCOPhotoSubsystem::ResetDirectory(const FString& Directory)
{
	IFileManager& FileManager = IFileManager::Get();
	if (FileManager.DirectoryExists(*Directory))
	{
		FileManager.DeleteDirectory(*Directory, /*RequireExists*/ false, /*Tree*/ true);
	}
	FileManager.MakeDirectory(*Directory, /*Tree*/ true);
}

int32 ULCOPhotoSubsystem::CopyPhotos(const FString& SrcDir, const FString& DstDir)
{
	ResetDirectory(DstDir);

	IFileManager& FileManager = IFileManager::Get();
	if (!FileManager.DirectoryExists(*SrcDir))
	{
		return 0;
	}

	TArray<FString> FileNames;
	FileManager.FindFiles(FileNames, *(SrcDir / TEXT("*.png")), /*Files*/ true, /*Directories*/ false);

	int32 Copied = 0;
	for (const FString& FileName : FileNames)
	{
		if (FileManager.Copy(*(DstDir / FileName), *(SrcDir / FileName)) == COPY_OK)
		{
			++Copied;
		}
		else
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhoto] Copy failed: %s -> %s"), *(SrcDir / FileName), *DstDir);
		}
	}
	return Copied;
}
