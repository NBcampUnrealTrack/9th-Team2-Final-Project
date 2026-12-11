#include "UI/LCOLoadingSubsystem.h"

#include "UI/LCOLoadingOverlayWidget.h"
#include "UI/LCOLoadingSettings.h"
#include "UI/SLCOLoadingScreen.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "CoreGlobals.h"
#include "HAL/ThreadSafeCounter.h"
#include "HAL/IConsoleManager.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "RenderGraphBuilder.h"
#include "UnrealClient.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectHash.h"
#include "ContentStreaming.h"
#include "EngineModule.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "Engine/LevelStreaming.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "ShaderPipelineCache.h"
#include "PipelineStateCache.h"
#include "Engine/GameInstance.h"
#include "GameMapsSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "MoviePlayer.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "IAssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLCOLoading, Log, All);

// Only the loaded world's main game viewport is counted, never Slate, editor views or scene captures.
class FLCOLoadingRenderTracker final : public FWorldSceneViewExtension
{
	struct FProgress
	{
		FThreadSafeCounter Frames;
		TAtomic<bool> bActive { true };
		TAtomic<uint32> LastFrameNumber { MAX_uint32 };
		TAtomic<double> FirstRenderedTime { 0.0 };
	};
public:
	FLCOLoadingRenderTracker(const FAutoRegister& AutoReg, UWorld* InWorld, FViewport* InViewport)
		: FWorldSceneViewExtension(AutoReg, InWorld), Viewport(InViewport), Progress(MakeShared<FProgress, ESPMode::ThreadSafe>()) {}

	int32 GetRenderedFrames() const { return Progress->Frames.GetValue(); }
	double GetFirstRenderedTime() const { return Progress->FirstRenderedTime.Load(); }
	void StopCounting() { Progress->bActive.Store(false); }
	bool MatchesViewport(FViewport* Other) const { return Viewport == Other; }

	virtual void PostRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& ViewFamily) override
	{
		if (ViewFamily.Views.IsEmpty() || ViewFamily.Views[0]->bIsSceneCapture) return;
		const uint32 FrameNumber = ViewFamily.FrameNumber;
		const TSharedRef<FProgress, ESPMode::ThreadSafe> State = Progress;
		// The graph must actually execute. Just building a view or ticking the world does not count.
		GraphBuilder.AddPostExecuteCallback([State, FrameNumber]()
		{
			if (State->bActive.Load() && State->LastFrameNumber.Exchange(FrameNumber) != FrameNumber)
			{
				if (State->Frames.GetValue() == 0) State->FirstRenderedTime.Store(FPlatformTime::Seconds());
				State->Frames.Increment();
			}
		});
	}
protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override
	{
		return Progress->bActive.Load() && Context.Viewport == Viewport
			&& FWorldSceneViewExtension::IsActiveThisFrame_Internal(Context);
	}
private:
	FViewport* Viewport;
	TSharedRef<FProgress, ESPMode::ThreadSafe> Progress;
};

// All mutations and package completion delegates run on the game thread. The state outlives
// OpenLevel and moves with the fading cover; weak callbacks cannot retain assets after removal.
struct FLCOPreloadState
{
	double StartTime = 0.0;
	double LastProgressLogTime = 0.0;
	double CollectionEndTime = -1.0;
	double LoadStartTime = -1.0;
	double LoadEndTime = -1.0;
	double CompileWaitStartTime = -1.0;
	FName RootPackage;
	TArray<FName> Packages;
	TSet<FName> Visited;
	TArray<FName> Dependencies;
	TArray<FName> SoftDependencies;
	TSet<FName> HardPackages;
	TSet<FName> SoftWorldPackages;
	TSet<FName> LoggedExcludedWorlds;
	TSet<FName> WarnedNonLevelInstanceWorlds;
	struct FPackageInfo
	{
		bool bExists = false;
		bool bWorld = false;
		bool bRedirectorOnly = false;
	};
	TMap<FName, FPackageInfo> PackageInfoCache;
	TArray<FName> LoadCandidates;
	TSet<FName> PendingPackageNames;
	double LastCompletedProgressTime = 0.0;
	int32 LastObservedCompletedRequests = 0;
	bool bStallLogged = false;
	TArray<TStrongObjectPtr<UObject>> RetainedObjects;
	int32 CollectIndex = 0;
	int32 DependencyIndex = 0;
	int32 SoftDependencyIndex = 0;
	int32 NextLoadIndex = 0;
	int32 PendingRequests = 0;
	int32 CompletedRequests = 0;
	int32 FailedRequests = 0;
	int32 AlreadyLoadedPackages = 0;
	int32 HardTargets = 0;
	int32 SoftWorldTargets = 0;
	int32 MissingPackages = 0;
	int32 CachedFailures = 0;
	bool bRegistryReady = false;
	bool bCollectionComplete = false;
	bool bFinished = false;

	FPackageInfo GetPackageInfo(IAssetRegistry& Registry, FName PackageName)
	{
		if (const FPackageInfo* Cached = PackageInfoCache.Find(PackageName)) return *Cached;
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPackageName(PackageName, Assets, true);
		FPackageInfo Info;
		Info.bExists = !Assets.IsEmpty() || Registry.GetAssetPackageDataCopy(PackageName).IsSet();
		Info.bRedirectorOnly = !Assets.IsEmpty();
		for (const FAssetData& Asset : Assets)
		{
			Info.bWorld |= Asset.AssetClassPath == UWorld::StaticClass()->GetClassPathName();
			Info.bRedirectorOnly &= Asset.IsRedirector();
		}
		PackageInfoCache.Add(PackageName, Info);
		return Info;
	}

	void LogPendingStall(double Now)
	{
		if (CompletedRequests != LastObservedCompletedRequests)
		{
			LastObservedCompletedRequests = CompletedRequests;
			LastCompletedProgressTime = Now;
			bStallLogged = false;
		}
		if (!bStallLogged && !PendingPackageNames.IsEmpty() && Now - LastCompletedProgressTime >= 2.0)
		{
			bStallLogged = true;
			UE_LOG(LogLCOLoading, Log, TEXT("Preload STALLED: completed=%d/%d unchanged for %.3fs, pending=%d"),
				CompletedRequests, LoadCandidates.Num(), Now - LastCompletedProgressTime, PendingPackageNames.Num());
			TArray<FString> Names;
			for (FName PackageName : PendingPackageNames) Names.Add(PackageName.ToString());
			Names.Sort();
			for (const FString& Name : Names) UE_LOG(LogLCOLoading, Log, TEXT("Preload pending package: %s"), *Name);
		}
	}

	void LogFinish(const TCHAR* Reason) const
	{
		const double End = FPlatformTime::Seconds();
		const double CollectSeconds = (CollectionEndTime >= 0.0 ? CollectionEndTime : End) - StartTime;
		const double LoadSeconds = LoadStartTime >= 0.0 ? (LoadEndTime >= 0.0 ? LoadEndTime : End) - LoadStartTime : 0.0;
		int32 HardCount = HardTargets;
		int32 SoftWorldCount = SoftWorldTargets;
		if (!bCollectionComplete)
		{
			for (FName Candidate : LoadCandidates)
			{
				if (SoftWorldPackages.Contains(Candidate) && !HardPackages.Contains(Candidate)) ++SoftWorldCount;
				else ++HardCount;
			}
		}
		UE_LOG(LogLCOLoading, Log, TEXT("Preload %s: targets=%d (hard=%d, softWorld=%d), alreadyLoaded=%d, failed=%d, missing=%d, cachedFailures=%d, collect=%.3fs, load=%.3fs, compileWait=%.3fs, elapsed=%.3fs"),
			Reason, LoadCandidates.Num(), HardCount, SoftWorldCount, AlreadyLoadedPackages, FailedRequests,
			MissingPackages, CachedFailures, CollectSeconds, LoadSeconds,
			CompileWaitStartTime >= 0.0 ? End - CompileWaitStartTime : 0.0, End - StartTime);
	}

	void RetainPackage(UPackage* Package)
	{
		if (!Package) return;
		if (const UWorld* ExistingWorld = UWorld::FindWorldInPackage(Package))
		{
			if (ExistingWorld->IsInitialized()) return; // Do not pin a live editor / departing game world package.
		}
		RetainedObjects.Emplace(Package);
		// A package alone does not keep all its exports alive. Pin top-level exports as well.
		ForEachObjectWithPackage(Package, [this](UObject* Object)
		{
			// Never keep an active old world alive across LoadMap's world cleanup / GC.
			const UWorld* ExistingWorld = Cast<UWorld>(Object);
			if (!ExistingWorld || !ExistingWorld->IsInitialized()) RetainedObjects.Emplace(Object);
			return true;
		}, EGetObjectsFlags::None, RF_BeginDestroyed | RF_FinishDestroyed);
	}
};

namespace
{
constexpr int32 LoadingZOrder = MAX_int32;
TAutoConsoleVariable<int32> CVarLCOLoadingPreload(
	TEXT("LCO.Loading.Preload"), 0,
	TEXT("Enable map dependency preloading before OpenLevel (0=off, 1=on)."), ECVF_Default);

// Consume hardware/UI events only in this game's window. Do not change input mode,
// focus, cursor policy or controller ignore-input counters owned by other UI systems.
class FLCOLoadingInputProcessor final : public IInputProcessor
{
public:
	explicit FLCOLoadingInputProcessor(UGameViewportClient* InViewport) : Viewport(InViewport) {}
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent&) override { return Blocks(App); }
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent&) override { return Blocks(App); }
	virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent&) override { return Blocks(App); }
	virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent&) override { return Blocks(App); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent&, const FPointerEvent*) override { return Blocks(App); }
	virtual bool HandleMotionDetectedEvent(FSlateApplication& App, const FMotionEvent&) override { return Blocks(App); }
	virtual const TCHAR* GetDebugName() const override { return TEXT("LCOLoading"); }

private:
	bool Blocks(FSlateApplication& App) const
	{
		const UGameViewportClient* Client = Viewport.Get();
		return Client && Client->GetWindow().IsValid() && Client->GetWindow() == App.GetActiveTopLevelWindow();
	}
	TWeakObjectPtr<UGameViewportClient> Viewport;
};
}

void ULCOLoadingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<ULCOLocalizationSubsystem>();
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Localization->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	LoadingBGM = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/BGM/BGM_Loading_Ambience_Loop.BGM_Loading_Ambience_Loop")));
	if (GEngine)
	{
		GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld* World, ETravelFailure::Type, const FString& Error)
		{
			if (bLoading && World && World->GetGameInstance() == GetGameInstance())
			{
				FinishLoading(false, *Error);
			}
		});
	}
	// Context-aware variant fires before PreLoadMap, where MoviePlayer may begin playback.
	FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &ThisClass::HandlePreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);
	FWorldDelegates::OnWorldTickEnd.AddUObject(this, &ThisClass::HandleWorldTickEnd);
	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	LoadingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickLoading));
}

void ULCOLoadingSubsystem::Deinitialize()
{
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	FTSTicker::GetCoreTicker().RemoveTicker(LoadingTicker);
	ClearFadingScreens();
	if (GEngine) GEngine->OnTravelFailure().RemoveAll(this);
	FCoreUObjectDelegates::PreLoadMapWithContext.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
	FinishLoading(false, TEXT("Subsystem shutdown"));
	StopLoadingBGMImmediately();
	Super::Deinitialize();
}

void ULCOLoadingSubsystem::RequestLevelTravel(FName LevelName)
{
	if (!LevelName.IsNone()) BeginTravelInternal(TSoftObjectPtr<UWorld>(), LevelName, FString());
}

void ULCOLoadingSubsystem::BeginTravel(TSoftObjectPtr<UWorld> Level, const FString& Options)
{
	BeginTravelInternal(Level, NAME_None, Options);
}

void ULCOLoadingSubsystem::BeginTravelInternal(TSoftObjectPtr<UWorld> Level, FName LevelName, const FString& Options)
{
	if ((Level.IsNull() && LevelName.IsNone()) || !GetWorld() || bLoading) return;
	RevealMonitorWorld.Reset();
	const bool bContinueScreen = !FadingScreens.IsEmpty();
	ClearFadingScreens();
	ActiveScreenState = MakeShared<FLCOLoadingScreenState, ESPMode::ThreadSafe>();
	bLoading = true;
	bLastLoadingFailed = false;
	LoadingStartTime = FPlatformTime::Seconds();
	if (!bContinueScreen || ActiveTipText.IsEmpty())
	{
		ScreenStartTime = LoadingStartTime;
		ActiveTipText = SelectLoadingTipText();
	}
	ConfigureLoadingTips();
	ActiveWorld.Reset();
	PreloadState.Reset();
	OpenLevelIssuedTime = 0.0;
	bFirstRenderLogged = false;
	PendingLevel = Level;
	PendingLevelName = LevelName;
	PendingOptions = Options;
	bTravelPending = true;
	bTravelRequested = true;
	PreparationStartTime = 0.0;
	bPresentationFenceStarted = false;
	BlockPlayerInput(GetWorld());
	if (!InstallTravelGuard())
	{
		FinishLoading(false, TEXT("Cannot present pre-travel cover; travel cancelled"));
		return;
	}
	TravelGuard->bTrackPresentedFrames = true;
	TravelGuard->SetRenderOpacity(0.f);
	StartLoadingBGM(); // Give audio the whole cover fade-in before any blocking map load.
	LogLoadingBGMState(TEXT("BeginTravel"));
}

void ULCOLoadingSubsystem::HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName)
{
	check(IsInGameThread());
	// Global map delegates can also belong to another PIE game instance.
	if (!GetGameInstance() || WorldContext.OwningGameInstance != GetGameInstance() || IsRunningDedicatedServer())
	{
		return;
	}
	// The team's logo covers the first menu presentation after the engine loads the startup map.
	if (!bHasLoadedInitialWorld && !bLoading
		&& UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(MapName))
			== FPackageName::ObjectPathToPackageName(UGameMapsSettings::GetGameDefaultMap()))
	{
		return;
	}

	const double TravelStartTime = FPlatformTime::Seconds();
	if (OpenLevelIssuedTime <= 0.0) OpenLevelIssuedTime = TravelStartTime;
	if (bLoading && TravelGuard.IsValid())
	{
		bTravelPending = false;
		StartLoadingBGM(); // Safety net only; keeps an existing voice and its playback position.
		LogLoadingBGMState(TEXT("PreLoadMap"));
		ShowLoadingScreen(ActiveTipText);
		UE_LOG(LogLCOLoading, Log, TEXT("Loading started with presented cover: %s"), *MapName);
		return;
	}
	// 로딩이 이어서 또 일어나면(연속 이동, 사라지는 중 재이동) 팁과 화면 시작 시각을 그대로 이어 씀
	// → 팁이 바뀌거나 글자가 다시 나타나며 튀지 않게
	const bool bContinueScreen = bLoading || !FadingScreens.IsEmpty();
	ReleasePlayerInput();
	RemoveScreens();
	ClearFadingScreens();
	ActiveScreenState = MakeShared<FLCOLoadingScreenState, ESPMode::ThreadSafe>();
	ActiveWorld.Reset();
	bLoading = true;
	bLastLoadingFailed = false;
	RenderedFramesAtReady = 0;
	LastCheckedFrame = MAX_uint64;
	RemainingShaders = 0;
	LoadingStartTime = TravelStartTime;
	PreparationStartTime = 0.0;
	RequiredLoadingCompletedTime = -1.0;
	if (!bContinueScreen || ActiveTipText.IsEmpty())
	{
		ActiveTipText = SelectLoadingTipText();
		ScreenStartTime = TravelStartTime;
	}
	ConfigureLoadingTips();

	// This guard exists underneath MoviePlayer before LoadMap can present a new world.
	// PostLoadMap adds the UMG replacement FIRST, then removes this guard.
	if (!InstallTravelGuard())
	{
		bLastLoadingFailed = true;
		UE_LOG(LogLCOLoading, Error, TEXT("No viewport for travel guard (%s); seamless coverage cannot be guaranteed"), *MapName);
	}
	BlockPlayerInput(GetWorld());
	ShowLoadingScreen(ActiveTipText);
	StartLoadingBGM();
	LogLoadingBGMState(TEXT("PreLoadMapFallback"));
	UE_LOG(LogLCOLoading, Log, TEXT("Loading started: %s"), *MapName);
}

bool ULCOLoadingSubsystem::InstallTravelGuard()
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport || !Viewport->GetGameViewportWidget().IsValid())
	{
		return false;
	}
	ScreenViewport = Viewport;
	if (!ActiveScreenState.IsValid()) ActiveScreenState = MakeShared<FLCOLoadingScreenState, ESPMode::ThreadSafe>();
	TravelGuard = SNew(SLCOLoadingScreen).TipText(ActiveTipText).StartTime(ScreenStartTime).ScreenState(ActiveScreenState);
	Viewport->AddViewportWidgetContent(TravelGuard.ToSharedRef(), LoadingZOrder);
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FLCOLoadingInputProcessor>(Viewport);
		if (!FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0))
		{
			bLastLoadingFailed = true;
			UE_LOG(LogLCOLoading, Error, TEXT("Could not register loading UI input blocker"));
		}
	}
	return TravelGuard->GetParentWidget().IsValid();
}

void ULCOLoadingSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	check(IsInGameThread());
	if (LoadedWorld && LoadedWorld->GetGameInstance() == GetGameInstance())
	{
		bHasLoadedInitialWorld = true;
	}
	if (!bLoading)
	{
		return;
	}
	if (!LoadedWorld)
	{
		FinishLoading(false, TEXT("LoadMap returned no world"));
		return;
	}
	if (LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	LogLoadingBGMState(TEXT("PostLoadMap"));
	ActiveWorld = LoadedWorld;
	bRevealStreamFlushed = false;
	RenderedFramesAtRevealFlush = 0;
	RevealFlushCompletedTime = 0.0;
	CoveredCamera = {};
	RevealMonitorWorld.Reset();
	if (RenderTracker.IsValid()) RenderTracker->StopCounting();
	RenderTracker.Reset();
	PreparationStartTime = FPlatformTime::Seconds();
	const FString MapPackage = LoadedWorld->GetOutermost()->GetName();
	FString ShortMapName = FPackageName::GetShortName(MapPackage);
	ShortMapName.RemoveFromStart(LoadedWorld->StreamingLevelsPrefix);
	const bool bConfiguredMinimal = ULCOLoadingSettings::Get()->MinimalPreparationMaps.ContainsByPredicate(
		[&MapPackage, &ShortMapName](FName Map)
		{
			return Map == FName(*MapPackage) || Map == FName(*ShortMapName);
		});
	bMinimalPreparation = !bTravelRequested || bConfiguredMinimal;
	UE_LOG(LogLCOLoading, Log, TEXT("Preparation mode: map=%s minimal=%d requestedTravel=%d configuredMinimal=%d"),
		*MapPackage, bMinimalPreparation, bTravelRequested, bConfiguredMinimal);
	EnsureWorldRendering(LoadedWorld);
	RequiredLoadingCompletedTime = -1.0;
	RenderedFramesAtReady = 0;
	ShaderCheck = {}; LevelCheck = {}; ResourceCheck = {}; PSOCheck = {};
	BlockPlayerInput(LoadedWorld);
	if (!InstallOverlay(LoadedWorld))
	{
		UE_LOG(LogLCOLoading, Warning, TEXT("UMG handoff unavailable; retaining loading cover and retrying until preparation deadline"));
	}
}

bool ULCOLoadingSubsystem::InstallOverlay(UWorld* World)
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!World || !Viewport || !Viewport->GetGameViewportWidget().IsValid())
	{
		return false;
	}
	// A replaced viewport needs a new input preprocessor as well.
	if (ScreenViewport.Get() != Viewport)
	{
		RemoveScreens();
		if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		}
		InputProcessor.Reset();
		InstallTravelGuard();
	}
	OverlayWidget = CreateWidget<ULCOLoadingOverlayWidget>(GetGameInstance(), ULCOLoadingOverlayWidget::StaticClass());
	if (!OverlayWidget)
	{
		return false;
	}
	OverlayWidget->InitializeLoadingScreen(ActiveTipText, ScreenStartTime, ActiveScreenState);
	OverlayContent = OverlayWidget->TakeWidget();
	// Direct mounting intentionally uses the SAME pixel layout as MoviePlayer (no UMG DPI transform).
	Viewport->AddViewportWidgetContent(OverlayContent.ToSharedRef(), LoadingZOrder);
	ScreenViewport = Viewport;
	if (!OverlayContent->GetParentWidget().IsValid())
	{
		OverlayContent.Reset();
		OverlayWidget = nullptr;
		return false; // Keep the travel guard if the viewport did not accept the UMG host.
	}
	if (TravelGuard.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(TravelGuard.ToSharedRef());
		TravelGuard.Reset();
	}
	if (bManualMovie)
	{
		// The UMG host already owns the same tip, start time and shared screen state.
		// Clear this first so MoviePlayer engine ticks cannot re-enter preparation during StopMovie.
		bManualMovie = false;
		UE_LOG(LogLCOLoading, Log, TEXT("Stopping MoviePlayer: UMG overlay installed; continuing preparation through viewport rendering"));
		GetMoviePlayer()->StopMovie();
	}
	return true;
}

int32 ULCOLoadingSubsystem::GetRemainingShaders() const
{
	check(IsInGameThread());
#if WITH_EDITOR
	// Use the SAME interface and finalization-aware count as DrawMapWarnings.
	// The concrete FShaderCompilingManager override is private; do not call it directly.
	for (IAssetCompilingManager* Manager : FAssetCompilingManager::Get().GetRegisteredManagers())
	{
		if (Manager->GetAssetTypeName() == FShaderCompilingManager::GetStaticAssetTypeName())
		{
			return Manager->GetNumRemainingAssets();
		}
	}
#endif
	// Cooked games / absent compilers have no editor shader compilation to await.
	// This is not a PSO, texture streaming or level streaming readiness claim.
	return 0;
}

void ULCOLoadingSubsystem::HandleWorldTickEnd(UWorld* World, ELevelTick /*TickType*/, float DeltaTime)
{
	// MoviePlayer's engine-tick loop does not tick FTSTicker. Keep readiness live there too.
	if (bLoading && bManualMovie && World && World == ActiveWorld.Get()
		&& GetMoviePlayer()->IsMovieCurrentlyPlaying()) TickLoading(DeltaTime);
}

void ULCOLoadingSubsystem::EnsureWorldRendering(UWorld* World)
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport || Viewport->GetWorld() != World) return;
	if (!FViewport::IsGameRenderingEnabled())
	{
		FViewport::SetGameRenderingEnabled(true);
		UE_LOG(LogLCOLoading, Log, TEXT("Global game viewport rendering enabled behind loading cover"));
	}
	if (Viewport->bDisableWorldRendering)
	{
		Viewport->bDisableWorldRendering = false;
		UE_LOG(LogLCOLoading, Log, TEXT("World rendering enabled behind loading cover"));
	}
	if (RenderTracker.IsValid() && !RenderTracker->MatchesViewport(Viewport->Viewport))
	{
		RenderTracker->StopCounting();
		RenderTracker.Reset();
		ShaderCheck = {}; LevelCheck = {}; ResourceCheck = {}; PSOCheck = {};
		RequiredLoadingCompletedTime = -1.0;
		RenderedFramesAtReady = 0;
		bRevealStreamFlushed = false;
		RenderedFramesAtRevealFlush = 0;
		CoveredCamera = {};
		UE_LOG(LogLCOLoading, Log, TEXT("Game viewport changed; restarting rendered-frame stabilization"));
	}
	if (!RenderTracker.IsValid() && Viewport->Viewport)
	{
		RenderTracker = FSceneViewExtensions::NewExtension<FLCOLoadingRenderTracker>(World, Viewport->Viewport);
		UE_LOG(LogLCOLoading, Log, TEXT("Tracking rendered game-world frames behind loading cover"));
	}
}

bool ULCOLoadingSubsystem::CheckPreparationDeadline(double Now)
{
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	if (PreparationStartTime <= 0.0 || Now - PreparationStartTime < FMath::Max(0.f, Settings->MaxPreparationSeconds)) return false;

	const int32 Frames = RenderTracker.IsValid() ? RenderTracker->GetRenderedFrames() : 0;
	TArray<FString> Pending;
	if (!ActiveWorld.IsValid()) Pending.Add(TEXT("World"));
	if (!OverlayContent.IsValid() || !OverlayContent->GetParentWidget().IsValid()
		|| ScreenViewport.Get() != GetGameInstance()->GetGameViewportClient()) Pending.Add(TEXT("UMG overlay"));
	if (bManualMovie) Pending.Add(TEXT("MoviePlayer handoff"));
	if (bMinimalPreparation)
	{
		if (Frames < 3) Pending.Add(TEXT("MinimalRenderedFrames(3)"));
	}
	else
	{
		auto AddCheck = [&Pending](const FPreparationCheck& State, const TCHAR* Name)
		{
			if (!State.bReportedComplete && !State.bTimedOut) Pending.Add(Name);
		};
		AddCheck(ShaderCheck, TEXT("Shaders"));
		AddCheck(LevelCheck, TEXT("Level/WorldPartition streaming"));
		AddCheck(ResourceCheck, TEXT("Texture/mesh streaming"));
		AddCheck(PSOCheck, TEXT("PSO precache"));
		if (Frames < FMath::Max(1, Settings->MinRenderedFramesAfterLoad)) Pending.Add(TEXT("MinRenderedFramesAfterLoad"));
		if (RequiredLoadingCompletedTime < 0.0
			|| Frames - RenderedFramesAtReady < FMath::Max(1, Settings->PostReadySettleFrames)) Pending.Add(TEXT("PostReadySettleFrames"));
		if (RequiredLoadingCompletedTime < 0.0
			|| Now < RequiredLoadingCompletedTime + FMath::Max(0.f, Settings->PostReadySettleSeconds)) Pending.Add(TEXT("PostReadySettleSeconds"));
		if (Settings->bRevealStreamFlush && !bRevealStreamFlushed) Pending.Add(TEXT("RevealStreamFlush"));
		if (bRevealStreamFlushed && Frames - RenderedFramesAtRevealFlush < 3) Pending.Add(TEXT("RevealPostFlushFrames(3)"));
	}
	if (Now < LoadingStartTime + MinimumLoadingScreenTime) Pending.Add(TEXT("MinimumLoadingScreenTime"));
	const FString PendingNames = Pending.IsEmpty() ? TEXT("Final reveal") : FString::Join(Pending, TEXT(", "));
	UE_LOG(LogLCOLoading, Warning, TEXT("Preparation hard timeout at post-load +%.3fs (limit %.2fs), rendered frames=%d; remaining=[%s]; forcing finish"),
		Now - PreparationStartTime, Settings->MaxPreparationSeconds, Frames, *PendingNames);
	// Readiness timeouts pass through the existing successful fade and input release path.
	FinishLoading(!bLastLoadingFailed, TEXT("Preparation hard timeout; remaining checks bypassed"));
	return true;
}

bool ULCOLoadingSubsystem::CheckPreparation(UWorld* World, double Now, int32 RenderedFrames)
{
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	const double Elapsed = Now - PreparationStartTime;
	auto Check = [Elapsed, RenderedFrames, Settings](FPreparationCheck& State, bool bReady, float Timeout,
		const TCHAR* Name, bool bRequireStableFrames)
	{
		if (State.bTimedOut) return true;
		const int32 Warmup = bRequireStableFrames ? FMath::Max(0, Settings->StreamingWarmupFrames) : 0;
		const int32 RequiredStable = bRequireStableFrames ? FMath::Max(1, Settings->StreamingStableFrames) : 1;
		if (!bReady || RenderedFrames < Warmup)
		{
			State.StableFrames = 0;
			State.bReportedComplete = false;
		}
		else if (RenderedFrames > 0 && State.LastSampledFrame != RenderedFrames)
		{
			// If the game thread missed several render completions, count only this observed sample.
			State.StableFrames = FMath::Min(State.StableFrames + 1, RequiredStable);
		}
		State.LastSampledFrame = RenderedFrames;
		if (State.StableFrames >= RequiredStable)
		{
			if (!State.bReportedComplete)
			{
				State.bReportedComplete = true;
				UE_LOG(LogLCOLoading, Log, TEXT("%s stable at post-load +%.3fs, rendered frame %d, engine frame %llu"),
					Name, Elapsed, RenderedFrames, static_cast<unsigned long long>(GFrameCounter));
			}
			return true;
		}
		if (Elapsed >= FMath::Max(0.f, Timeout))
		{
			State.bTimedOut = true;
			UE_LOG(LogLCOLoading, Warning, TEXT("%s timeout at post-load +%.3fs (limit %.2fs), rendered frame %d; continuing"),
				Name, Elapsed, Timeout, RenderedFrames);
			return true;
		}
		return false;
	};
	RemainingShaders = GetRemainingShaders();
	const bool bShaders = Check(ShaderCheck, RemainingShaders == 0, Settings->ShaderTimeoutSeconds, TEXT("Shaders"), false);
	const bool bWarm = RenderedFrames >= FMath::Max(0, Settings->StreamingWarmupFrames);
	bool bLevelsReady = bWarm;
	if (bWarm)
	{
		for (const ULevelStreaming* Level : World->GetStreamingLevels())
		{
			if (Level && ((Level->ShouldBeLoaded() && !Level->IsLevelLoaded())
				|| (Level->ShouldBeVisible() && !Level->IsLevelVisible()))) bLevelsReady = false;
		}
		if (UWorldPartitionSubsystem* Partition = World->GetSubsystem<UWorldPartitionSubsystem>())
		{
			bLevelsReady &= Partition->IsAllStreamingCompleted();
		}
	}
	const bool bLevels = Check(LevelCheck, bLevelsReady, Settings->LevelStreamingTimeoutSeconds, TEXT("Level/WorldPartition streaming"), true);
	const bool bResources = Check(ResourceCheck, bWarm && IStreamingManager::Get().GetNumWantingResources() == 0,
		Settings->ResourceStreamingTimeoutSeconds, TEXT("Texture/mesh streaming"), true);
	const bool bPSO = Check(PSOCheck, bWarm && FShaderPipelineCache::NumPrecompilesRemaining() == 0
		&& PipelineStateCache::NumActivePrecacheRequests() == 0, Settings->PSOTimeoutSeconds, TEXT("PSO precache"), true);
	// UE 5.8 exposes blocking VT sync but no public nonblocking pending counter;
	// Nanite's pending-page count is private. Do not substitute an unsafe/private API or
	// a blocking render-thread flush for a bounded readiness check. Keep settling rendered views.
	return bShaders && bLevels && bResources && bPSO;
}

void ULCOLoadingSubsystem::StartPreload()
{
	PreloadState = MakeShared<FLCOPreloadState>();
	PreloadState->StartTime = FPlatformTime::Seconds();
	PreloadState->LastProgressLogTime = PreloadState->StartTime;
	if (CVarLCOLoadingPreload.GetValueOnGameThread() == 0)
	{
		PreloadState->bFinished = true;
		UE_LOG(LogLCOLoading, Log, TEXT("Preload disabled by LCO.Loading.Preload; opening after cover presentation"));
		return;
	}
	FString Target = PendingLevelName.IsNone() ? PendingLevel.ToSoftObjectPath().GetLongPackageName() : PendingLevelName.ToString();
	Target = UWorld::RemovePIEPrefix(Target);
	if (Target.StartsWith(TEXT("/Game/"))) PreloadState->RootPackage = FName(*Target);
	const FString CurrentMap = GetWorld() ? UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) : FString();
	if (!CurrentMap.IsEmpty() && (Target == CurrentMap
		|| (FPackageName::IsShortPackageName(Target) && Target == FPackageName::GetShortName(CurrentMap))))
	{
		PreloadState->bFinished = true;
		UE_LOG(LogLCOLoading, Log, TEXT("Preload skipped for same map: targets=0, elapsed=0.000s, timeout=0"));
		return;
	}
	UE_LOG(LogLCOLoading, Log, TEXT("Async preload started for %s (limit %.1fs)"), *Target,
		ULCOLoadingSettings::Get()->PreloadTimeoutSeconds);
}

bool ULCOLoadingSubsystem::TickPreload(double Now)
{
	FLCOPreloadState& State = *PreloadState;
	if (State.bFinished) return true;
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	const double Elapsed = Now - State.StartTime;
	State.LogPendingStall(Now);
	if (CVarLCOLoadingPreload.GetValueOnGameThread() == 0)
	{
		State.bFinished = true;
		State.LogFinish(TEXT("disabled during preload"));
		return true;
	}
	if (Elapsed >= FMath::Max(0.f, Settings->PreloadTimeoutSeconds))
	{
		State.bFinished = true;
		UE_LOG(LogLCOLoading, Warning, TEXT("Preload TIMEOUT after %.3fs: pending=%d, collectionComplete=%d; continuing to OpenLevel"),
			Elapsed, State.PendingRequests, State.bCollectionComplete);
		State.LogFinish(TEXT("timeout"));
		return true;
	}
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	if (!State.bRegistryReady)
	{
		if (Registry.IsLoadingAssets()) return false; // Never WaitForCompletion / ScanPathsSynchronous here.
		if (State.RootPackage.IsNone())
		{
			const FString ShortName = UWorld::RemovePIEPrefix(PendingLevelName.ToString());
			TArray<FAssetData> Worlds;
			Registry.GetAssetsByClass(UWorld::StaticClass()->GetClassPathName(), Worlds);
			for (const FAssetData& Asset : Worlds)
			{
				if (Asset.PackageName.ToString().StartsWith(TEXT("/Game/")) && Asset.AssetName.ToString().Equals(ShortName, ESearchCase::IgnoreCase))
				{
					if (!State.RootPackage.IsNone())
					{
						State.bFinished = true;
						UE_LOG(LogLCOLoading, Warning, TEXT("Ambiguous short travel name %s; skipping preload after %.3fs"), *ShortName, Elapsed);
						return true;
					}
					State.RootPackage = Asset.PackageName;
				}
			}
		}
		if (State.RootPackage.IsNone())
		{
			State.bFinished = true;
			UE_LOG(LogLCOLoading, Warning, TEXT("No /Game/ map registry entry; preload targets=0, elapsed=%.3fs; using normal travel"), Elapsed);
			return true;
		}
		const FString CurrentMap = GetWorld() ? UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) : FString();
		if (State.RootPackage == FName(*CurrentMap))
		{
			State.bFinished = true;
			UE_LOG(LogLCOLoading, Log, TEXT("Preload skipped for same map: targets=0, elapsed=%.3fs"), Elapsed);
			return true;
		}
		State.bRegistryReady = true;
		State.Packages.Add(State.RootPackage);
		State.Visited.Add(State.RootPackage);
	}
	const double WorkDeadline = FPlatformTime::Seconds() + FMath::Max(0.1f, Settings->PreloadCollectBudgetMs) / 1000.0;
	auto VisitDependency = [this, &State, &Registry, Settings](FName Dependency, bool bSoft)
	{
		const FString PackagePath = Dependency.ToString();
		if (!PackagePath.StartsWith(TEXT("/Game/"))) return;
		// Only soft edges are filtered. Do not mark excluded nodes visited: a hard edge may still need them.
		if (bSoft && Dependency != State.RootPackage && Settings->PreloadExcludedWorlds.Contains(Dependency))
		{
			if (!State.LoggedExcludedWorlds.Contains(Dependency))
			{
				State.LoggedExcludedWorlds.Add(Dependency);
				UE_LOG(LogLCOLoading, Log, TEXT("Preload skip travel-destination world: %s"), *PackagePath);
			}
			return;
		}
		if (FailedPreloadPackages.Contains(Dependency))
		{
			++State.CachedFailures;
			return;
		}
		const FLCOPreloadState::FPackageInfo Info = State.GetPackageInfo(Registry, Dependency);
		if (!Info.bExists)
		{
			++State.MissingPackages;
			FailedPreloadPackages.Add(Dependency);
			return;
		}
		if (bSoft && !Info.bWorld) return;
		if (bSoft && Dependency != State.RootPackage && !State.WarnedNonLevelInstanceWorlds.Contains(Dependency))
		{
			const bool bExpectedLevelInstance = Settings->PreloadLevelInstanceFolders.ContainsByPredicate(
				[&PackagePath](const FString& ConfiguredFolder)
				{
					FString Folder = ConfiguredFolder;
					while (Folder.EndsWith(TEXT("/"))) Folder.LeftChopInline(1);
					return !Folder.IsEmpty() && (PackagePath.Equals(Folder, ESearchCase::IgnoreCase)
						|| PackagePath.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase));
				});
			if (!bExpectedLevelInstance)
			{
				State.WarnedNonLevelInstanceWorlds.Add(Dependency);
				UE_LOG(LogLCOLoading, Warning, TEXT("Preload soft world outside configured level-instance folders (still followed): %s"), *PackagePath);
			}
		}
		if (bSoft) State.SoftWorldPackages.Add(Dependency);
		else State.HardPackages.Add(Dependency);
		if (!State.Visited.Contains(Dependency))
		{
			State.Visited.Add(Dependency);
			State.Packages.Add(Dependency);
		}
	};
	// Time-slice nodes AND edges. Loaded nodes only inspect their direct soft-world links.
	while (!State.bCollectionComplete && FPlatformTime::Seconds() < WorkDeadline)
	{
		if (State.DependencyIndex < State.Dependencies.Num())
		{
			VisitDependency(State.Dependencies[State.DependencyIndex++], false);
			continue;
		}
		if (State.SoftDependencyIndex < State.SoftDependencies.Num())
		{
			VisitDependency(State.SoftDependencies[State.SoftDependencyIndex++], true);
			continue;
		}
		if (State.CollectIndex >= State.Packages.Num())
		{
			State.bCollectionComplete = true;
			State.CollectionEndTime = FPlatformTime::Seconds();
			State.LoadStartTime = State.CollectionEndTime;
			State.LastCompletedProgressTime = State.LoadStartTime;
			for (FName Candidate : State.LoadCandidates)
			{
				if (State.SoftWorldPackages.Contains(Candidate) && !State.HardPackages.Contains(Candidate)) ++State.SoftWorldTargets;
				else ++State.HardTargets;
			}
			UE_LOG(LogLCOLoading, Log, TEXT("Preload collection complete: targets=%d (hard=%d, softWorld=%d), alreadyLoaded=%d, graph=%d, missing=%d, cachedFailures=%d, collect=%.3fs"),
				State.LoadCandidates.Num(), State.HardTargets, State.SoftWorldTargets, State.AlreadyLoadedPackages,
				State.Packages.Num(), State.MissingPackages, State.CachedFailures, State.CollectionEndTime - State.StartTime);
			break;
		}
		const FName PackageName = State.Packages[State.CollectIndex++];
		State.Dependencies.Reset(); State.SoftDependencies.Reset();
		State.DependencyIndex = 0; State.SoftDependencyIndex = 0;
		if (FailedPreloadPackages.Contains(PackageName)) { ++State.CachedFailures; continue; }
		const FLCOPreloadState::FPackageInfo Info = State.GetPackageInfo(Registry, PackageName);
		if (!Info.bExists)
		{
			++State.MissingPackages;
			FailedPreloadPackages.Add(PackageName);
			continue;
		}
		UPackage* Existing = FindPackage(nullptr, *PackageName.ToString());
		const bool bLoaded = Existing && Existing->IsFullyLoaded();
		if (bLoaded)
		{
			State.RetainPackage(Existing);
			++State.AlreadyLoadedPackages;
		}
		else
		{
			Registry.GetDependencies(PackageName, State.Dependencies, UE::AssetRegistry::EDependencyCategory::Package,
				UE::AssetRegistry::EDependencyQuery::Hard);
		}
		Registry.GetDependencies(PackageName, State.SoftDependencies, UE::AssetRegistry::EDependencyCategory::Package,
			UE::AssetRegistry::EDependencyQuery::Soft);
		if (PackageName == State.RootPackage)
		{
#if !WITH_EDITOR
			if (!bLoaded && State.Dependencies.IsEmpty() && State.SoftDependencies.IsEmpty())
			{
				State.LoadCandidates.Add(PackageName);
				UE_LOG(LogLCOLoading, Warning, TEXT("No cooked registry dependencies for %s; preloading map package as hard-reference fallback"), *PackageName.ToString());
			}
#endif
			continue;
		}
		// Redirectors may forward hard edges to real packages, but are never requested themselves.
		if (!bLoaded && !Info.bRedirectorOnly) State.LoadCandidates.Add(PackageName);
	}
	if (!State.bCollectionComplete)
	{
		if (Now - State.LastProgressLogTime >= 1.0)
		{
			State.LastProgressLogTime = Now;
			UE_LOG(LogLCOLoading, Log, TEXT("Preload collecting: visited=%d/%d packages, targets=%d, elapsed=%.3fs"),
				State.CollectIndex, State.Packages.Num(), State.LoadCandidates.Num(), Elapsed);
		}
		return false;
	}
	while (State.NextLoadIndex < State.LoadCandidates.Num()
		&& State.PendingRequests < FMath::Max(1, Settings->PreloadMaxConcurrentRequests)
		&& FPlatformTime::Seconds() < WorkDeadline)
	{
		const FName PackageName = State.LoadCandidates[State.NextLoadIndex++];
		if (FailedPreloadPackages.Contains(PackageName))
		{
			++State.CachedFailures;
			++State.CompletedRequests;
			continue;
		}
		UPackage* Existing = FindPackage(nullptr, *PackageName.ToString());
		if (Existing && Existing->IsFullyLoaded())
		{
			State.RetainPackage(Existing);
			++State.CompletedRequests;
			continue;
		}
		++State.PendingRequests;
		State.PendingPackageNames.Add(PackageName);
		const TWeakPtr<FLCOPreloadState> WeakState = PreloadState;
		LoadPackageAsync(PackageName.ToString(), FLoadPackageAsyncDelegate::CreateWeakLambda(this,
			[this, WeakState, RequestedName = PackageName](const FName& LoadedName, UPackage* Package, EAsyncLoadingResult::Type Result)
			{
				check(IsInGameThread());
				if (Result == EAsyncLoadingResult::Failed) FailedPreloadPackages.Add(LoadedName);
				if (const TSharedPtr<FLCOPreloadState> Current = WeakState.Pin())
				{
					Current->PendingPackageNames.Remove(RequestedName);
					--Current->PendingRequests;
					++Current->CompletedRequests;
					if (Result == EAsyncLoadingResult::Succeeded && Package) Current->RetainPackage(Package);
					else
					{
						++Current->FailedRequests;
						UE_LOG(LogLCOLoading, Warning, TEXT("Preload package failed: %s"), *LoadedName.ToString());
					}
				}
			}));
	}
	const bool bLoadsComplete = State.NextLoadIndex >= State.LoadCandidates.Num() && State.PendingRequests == 0;
	if (bLoadsComplete && State.LoadEndTime < 0.0)
	{
		State.LoadEndTime = FPlatformTime::Seconds();
		UE_LOG(LogLCOLoading, Log, TEXT("Preload loads complete: load=%.3fs, packages=%d"),
			State.LoadEndTime - State.LoadStartTime, State.LoadCandidates.Num());
	}
	int32 RemainingCompilation = 0;
	bool bCompileWaitExpired = false;
#if WITH_EDITOR
	RemainingCompilation = FAssetCompilingManager::Get().GetNumRemainingAssets();
	if (bLoadsComplete && RemainingCompilation > 0 && State.CompileWaitStartTime < 0.0)
		State.CompileWaitStartTime = FPlatformTime::Seconds();
	bCompileWaitExpired = State.CompileWaitStartTime >= 0.0
		&& FPlatformTime::Seconds() - State.CompileWaitStartTime >= FMath::Max(0.f, Settings->PreloadEditorCompileWaitSeconds);
	if (!bCompileWaitExpired)
	{
		FAssetCompilingManager::Get().ProcessAsyncTasks(true);
		RemainingCompilation = FAssetCompilingManager::Get().GetNumRemainingAssets();
		bCompileWaitExpired = State.CompileWaitStartTime >= 0.0
			&& FPlatformTime::Seconds() - State.CompileWaitStartTime >= FMath::Max(0.f, Settings->PreloadEditorCompileWaitSeconds);
	}
#endif
	if (Now - State.LastProgressLogTime >= 1.0)
	{
		State.LastProgressLogTime = Now;
		UE_LOG(LogLCOLoading, Log, TEXT("Preload progress: %d/%d packages, pending=%d, editorCompilation=%d, elapsed=%.3fs"),
			State.CompletedRequests, State.LoadCandidates.Num(), State.PendingRequests, RemainingCompilation, Elapsed);
	}
	if (bLoadsComplete && (RemainingCompilation == 0 || bCompileWaitExpired))
	{
		State.bFinished = true;
		if (bCompileWaitExpired && RemainingCompilation > 0)
			UE_LOG(LogLCOLoading, Warning, TEXT("Preload editor compile wait reached %.2fs with %d assets remaining; continuing"),
				Settings->PreloadEditorCompileWaitSeconds, RemainingCompilation);
		State.LogFinish(bCompileWaitExpired && RemainingCompilation > 0 ? TEXT("complete (compile wait capped)") : TEXT("complete"));
		return true;
	}
	return false;
}

bool ULCOLoadingSubsystem::TickLoading(float /*DeltaTime*/)
{
	check(IsInGameThread());
	const double Now = FPlatformTime::Seconds();
	if (!bLoading)
	{
		TickRevealCameraMonitor(Now);
		return true;
	}
	if (bTravelPending)
	{
		if (!TravelGuard.IsValid() || !TravelGuard->GetParentWidget().IsValid())
		{
			FinishLoading(false, TEXT("Pre-travel cover removed; travel cancelled"));
			return true;
		}
		const double FadeSeconds = FMath::Max(0.f, ULCOLoadingSettings::Get()->TravelFadeInSeconds);
		TravelGuard->SetRenderOpacity(FadeSeconds > 0.0
			? static_cast<float>(FMath::Clamp((Now - LoadingStartTime) / FadeSeconds, 0.0, 1.0)) : 1.f);
		if (TravelGuard->OpaquePaintFrames < 2
			|| Now - LoadingStartTime < FMath::Max(0.f, ULCOLoadingSettings::Get()->MinCoverVisibleSeconds)) return true;
		if (!bPresentationFenceStarted)
		{
			TravelPresentationFence.BeginFence(FRenderCommandFence::ESyncDepth::Swapchain);
			bPresentationFenceStarted = true;
			return true;
		}
		if (!TravelPresentationFence.IsFenceComplete()) return true;
		// Use real time: a persistent/worldless component's GetPlayState clock may not advance with this world.
		if (IsValid(LoadingBGMComponent) && LoadingBGMComponent->IsPlaying()
			&& Now < LoadingBGMFadeReadyTime) return true;
		if (!PreloadState.IsValid())
		{
			StartPreload();
			if (!PreloadState->bFinished) return true;
		}
		if (!TickPreload(Now)) return true;
		bTravelPending = false;
		UE_LOG(LogLCOLoading, Log, TEXT("Travel cover presented for %d opaque frames; opening %s"),
			TravelGuard->OpaquePaintFrames, *(PendingLevelName.IsNone() ? PendingLevel.ToString() : PendingLevelName.ToString()));
		LogLoadingBGMState(TEXT("BeforeOpenLevel"));
		UE_LOG(LogLCOLoading, Log, TEXT("Travel timing: cover=%.3fs, BGM fade remaining=%.3fs, preload targets=%d"),
			FPlatformTime::Seconds() - LoadingStartTime, FMath::Max(0.0, LoadingBGMFadeReadyTime - FPlatformTime::Seconds()),
			PreloadState.IsValid() ? PreloadState->LoadCandidates.Num() : 0);
		OpenLevelIssuedTime = FPlatformTime::Seconds();
		if (!PendingLevelName.IsNone()) UGameplayStatics::OpenLevel(GetGameInstance(), PendingLevelName, true, PendingOptions);
		else UGameplayStatics::OpenLevelBySoftObjectPtr(GetGameInstance(), PendingLevel, true, PendingOptions);
		return true;
	}
	// Run before all preparation early returns, including overlay retry and frame deduplication.
	if (CheckPreparationDeadline(Now)) return true;
	UWorld* World = ActiveWorld.Get();
	if (!World) return true;
	const bool bViewportChanged = ScreenViewport.Get() != GetGameInstance()->GetGameViewportClient();
	if (!OverlayContent.IsValid() || !OverlayContent->GetParentWidget().IsValid() || bViewportChanged)
	{
		// Keep retrying under the existing cover; the hard deadline also bounds a missing viewport.
		if (!InstallOverlay(World)) return true;
	}
	BlockPlayerInput(World);
	EnsureWorldRendering(World);
	if (LastCheckedFrame == GFrameCounter) return true;
	LastCheckedFrame = GFrameCounter;
	const int32 RenderedFrames = RenderTracker.IsValid() ? RenderTracker->GetRenderedFrames() : 0;
	const double FirstRenderedTime = RenderTracker.IsValid() ? RenderTracker->GetFirstRenderedTime() : 0.0;
	if (!bFirstRenderLogged && FirstRenderedTime > 0.0 && OpenLevelIssuedTime > 0.0)
	{
		bFirstRenderLogged = true;
		LogLoadingBGMState(TEXT("FirstRenderedWorldFrame"));
		UE_LOG(LogLCOLoading, Log, TEXT("First rendered world frame %.3fs after OpenLevel (post-load +%.3fs)"),
			FirstRenderedTime - OpenLevelIssuedTime, FirstRenderedTime - PreparationStartTime);
	}
	if (!CoveredCamera.bValid && RenderedFrames > 0 && CaptureCamera(World, CoveredCamera))
	{
		UE_LOG(LogLCOLoading, Log, TEXT("Covered camera at rendered frame %d: target=%s location=%s rotation=%s"),
			RenderedFrames, *CoveredCamera.ViewTargetPath, *CoveredCamera.Location.ToString(), *CoveredCamera.Rotation.ToString());
	}
	if (bMinimalPreparation)
	{
		// No shader, streaming, PSO, settle or reveal-flush waits for startup/menu worlds.
		if (RenderedFrames >= 3 && Now >= LoadingStartTime + MinimumLoadingScreenTime)
		{
			UE_LOG(LogLCOLoading, Log, TEXT("Minimal preparation complete after %d rendered world frames, post-load +%.3fs"),
				RenderedFrames, Now - PreparationStartTime);
			FinishLoading(!bLastLoadingFailed, TEXT("Minimal preparation rendered-frame minimum satisfied"));
		}
		return true;
	}
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	if (!CheckPreparation(World, Now, RenderedFrames))
	{
		RequiredLoadingCompletedTime = -1.0;
		RenderedFramesAtReady = RenderedFrames;
		return true;
	}
	if (RequiredLoadingCompletedTime < 0.0)
	{
		RequiredLoadingCompletedTime = Now;
		RenderedFramesAtReady = RenderedFrames;
		UE_LOG(LogLCOLoading, Log, TEXT("All preparation passed at +%.3fs, rendered frame %d; settling for %.2fs and %d frames"),
			Now - LoadingStartTime, RenderedFrames, Settings->PostReadySettleSeconds, Settings->PostReadySettleFrames);
	}
	const bool bEnoughRenderedFrames = RenderedFrames >= FMath::Max(1, Settings->MinRenderedFramesAfterLoad)
		&& RenderedFrames - RenderedFramesAtReady >= FMath::Max(1, Settings->PostReadySettleFrames);
	if (bEnoughRenderedFrames && Now >= FMath::Max(LoadingStartTime + MinimumLoadingScreenTime,
		RequiredLoadingCompletedTime + FMath::Max(0.f, Settings->PostReadySettleSeconds)))
	{
		if (Settings->bRevealStreamFlush && !bRevealStreamFlushed)
		{
			const double FlushStart = FPlatformTime::Seconds();
			const int32 OutstandingRequests = IStreamingManager::Get().StreamAllResources(FMath::Max(0.f, Settings->RevealStreamFlushSeconds));
			const ERHIFeatureLevel::Type FeatureLevel = World->GetFeatureLevel();
			ENQUEUE_RENDER_COMMAND(LCORevealVirtualTextureSync)(
				[FeatureLevel](FRHICommandListImmediate& RHICmdList)
				{
					// Process accumulated view feedback and complete outstanding VT page work.
					// FlushVirtualTextureCache evicts resident tiles, so it must not be used here.
					GetRendererModule().SyncVirtualTextureUpdates(RHICmdList, FeatureLevel);
				});
			FlushRenderingCommands();
			bRevealStreamFlushed = true;
			RevealFlushCompletedTime = FPlatformTime::Seconds();
			RenderedFramesAtRevealFlush = RenderTracker.IsValid() ? RenderTracker->GetRenderedFrames() : RenderedFrames;
			UE_LOG(LogLCOLoading, Log, TEXT("Reveal stream flush complete: %.3fs, resourceLimit=%.2fs, outstanding=%d, VT=SyncVirtualTextureUpdates, rendered frame=%d; waiting for 3 more world frames"),
				RevealFlushCompletedTime - FlushStart, Settings->RevealStreamFlushSeconds, OutstandingRequests, RenderedFramesAtRevealFlush);
			return true;
		}
		if (bRevealStreamFlushed && RenderedFrames - RenderedFramesAtRevealFlush < 3) return true;
		if (bRevealStreamFlushed)
		{
			UE_LOG(LogLCOLoading, Log, TEXT("Reveal post-flush render wait complete: %d frames in %.3fs"),
				RenderedFrames - RenderedFramesAtRevealFlush, Now - RevealFlushCompletedTime);
		}
		FCameraSnapshot RevealCamera;
		if (CaptureCamera(World, RevealCamera))
		{
			CompareCameras(CoveredCamera, RevealCamera, TEXT("cover-to-reveal"));
			UE_LOG(LogLCOLoading, Log, TEXT("Reveal camera: target=%s location=%s rotation=%s"),
				*RevealCamera.ViewTargetPath, *RevealCamera.Location.ToString(), *RevealCamera.Rotation.ToString());
			LastRevealCamera = RevealCamera;
			RevealMonitorWorld = World;
			RevealMonitorStartTime = FPlatformTime::Seconds();
			// Include the whole reveal fade plus 0.5 seconds after the cover is fully gone.
			RevealMonitorEndTime = RevealMonitorStartTime + SLCOLoadingScreen::TotalFadeSeconds + 0.5;
		}
		UE_LOG(LogLCOLoading, Log, TEXT("Reveal after %d rendered world frames (%d since ready), post-load +%.3fs"),
			RenderedFrames, RenderedFrames - RenderedFramesAtReady, Now - PreparationStartTime);
		// UE 5.8 exposes exposure readback but no public API to seed only its history.
		// Retain the converged history; a camera cut / ResetViewState would invalidate temporal history.
		LogLoadingBGMState(TEXT("RevealBeforeInputRelease"));
		FinishLoading(!bLastLoadingFailed, TEXT("Preparation, rendered-frame minimum and settle satisfied"));
	}
	return true;
}

bool ULCOLoadingSubsystem::CaptureCamera(UWorld* World, FCameraSnapshot& OutSnapshot) const
{
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!PC) return false;
	PC->GetPlayerViewPoint(OutSnapshot.Location, OutSnapshot.Rotation);
	OutSnapshot.ViewTargetPath = GetPathNameSafe(PC->GetViewTarget());
	OutSnapshot.bValid = true;
	return true;
}

void ULCOLoadingSubsystem::CompareCameras(const FCameraSnapshot& Before, const FCameraSnapshot& After, const TCHAR* Phase) const
{
	if (!Before.bValid || !After.bValid) return;
	// Target changes diagnose arrival/restore handoffs without logging normal player look/movement.
	if (Before.ViewTargetPath != After.ViewTargetPath)
	{
		UE_LOG(LogLCOLoading, Warning, TEXT("Camera changed (%s): target=%s -> %s, location=%s -> %s, rotation=%s -> %s"),
			Phase, *Before.ViewTargetPath, *After.ViewTargetPath, *Before.Location.ToString(), *After.Location.ToString(),
			*Before.Rotation.ToString(), *After.Rotation.ToString());
	}
}

void ULCOLoadingSubsystem::TickRevealCameraMonitor(double Now)
{
	UWorld* World = RevealMonitorWorld.Get();
	if (!World) return;
	FCameraSnapshot CurrentCamera;
	if (CaptureCamera(World, CurrentCamera))
	{
		const FString Phase = FString::Printf(TEXT("post-reveal +%.3fs%s"), Now - RevealMonitorStartTime,
			Now > RevealMonitorEndTime ? TEXT(", final sample") : TEXT(""));
		CompareCameras(LastRevealCamera, CurrentCamera, *Phase);
		LastRevealCamera = CurrentCamera;
	}
	if (Now >= RevealMonitorEndTime)
	{
		UE_LOG(LogLCOLoading, Log, TEXT("Reveal camera monitoring complete (fade plus 0.5s)"));
		RevealMonitorWorld.Reset();
	}
}

void ULCOLoadingSubsystem::BlockPlayerInput(UWorld* World)
{
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		const bool bAlreadyBlocked = InputBlockers.ContainsByPredicate([PC](const UInputComponent* Component)
		{
			return IsValid(Component) && Component->GetOwner() == PC;
		});
		if (!bAlreadyBlocked)
		{
			UInputComponent* Blocker = NewObject<UInputComponent>(PC);
			Blocker->Priority = MAX_int32;
			Blocker->bBlockInput = true;
			Blocker->RegisterComponent();
			PC->PushInputComponent(Blocker);
			InputBlockers.Add(Blocker);
			if (PC->PlayerInput)
			{
				PC->PlayerInput->FlushPressedKeys();
			}
		}
	}
}

void ULCOLoadingSubsystem::ReleasePlayerInput()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	for (UInputComponent* Blocker : InputBlockers)
	{
		if (IsValid(Blocker))
		{
			if (APlayerController* PC = Cast<APlayerController>(Blocker->GetOwner()))
			{
				PC->PopInputComponent(Blocker);
				if (PC->PlayerInput)
				{
					PC->PlayerInput->FlushPressedKeys();
				}
			}
			Blocker->DestroyComponent();
		}
	}
	InputBlockers.Reset();
}

bool ULCOLoadingSubsystem::IsLoadingScreenVisible() const
{
	return OverlayContent.IsValid() || TravelGuard.IsValid() || !FadingScreens.IsEmpty()
		|| (IsMoviePlayerEnabled() && GetMoviePlayer()->IsMovieCurrentlyPlaying());
}

void ULCOLoadingSubsystem::RemoveScreens()
{
	if (UGameViewportClient* Viewport = ScreenViewport.Get())
	{
		if (OverlayContent.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(OverlayContent.ToSharedRef());
		}
		if (TravelGuard.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(TravelGuard.ToSharedRef());
		}
	}
	OverlayContent.Reset();
	OverlayWidget = nullptr;
	TravelGuard.Reset();
	ScreenViewport.Reset();
}

void ULCOLoadingSubsystem::BeginFadeOutScreens()
{
	UGameViewportClient* Viewport = ScreenViewport.Get();
	if (!Viewport)
	{
		RemoveScreens();
		return;
	}

	ClearFadingScreens();
	FadingPreloadState = MoveTemp(PreloadState);
	FadingScreenState = MoveTemp(ActiveScreenState);

	// 지금 화면들을 페이드 목록으로 넘기고 로딩 상태는 바로 정리 (게임 입력은 바로 풀림)
	if (OverlayContent.IsValid())
	{
		FadingScreens.Add(OverlayContent);
	}
	if (TravelGuard.IsValid())
	{
		FadingScreens.Add(TravelGuard);
	}
	FadingViewport = Viewport;
	OverlayContent.Reset();
	OverlayWidget = nullptr;
	TravelGuard.Reset();
	ScreenViewport.Reset();

	if (FadingScreens.IsEmpty())
	{
		FadingPreloadState.Reset();
		FadingScreenState.Reset();
		return;
	}

	// 사라지는 동안 클릭이 막히지 않게
	for (const TSharedPtr<SWidget>& Screen : FadingScreens)
	{
		Screen->SetVisibility(EVisibility::HitTestInvisible);
	}

	FadeStartTime = FPlatformTime::Seconds();
	if (FadingScreenState.IsValid()) FadingScreenState->FadeOutStartTime.Store(FadeStartTime);
	FadeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickFadeOut));
}

bool ULCOLoadingSubsystem::TickFadeOut(float /*DeltaTime*/)
{
	// 실제 투명도는 SLCOLoadingScreen이 FadeOutStartTime 기준으로 직접 계산 (글자 먼저, 배경 나중)
	const double Elapsed = FPlatformTime::Seconds() - FadeStartTime;
	if (Elapsed < SLCOLoadingScreen::TotalFadeSeconds)
	{
		return true;
	}

	// 다 사라짐 → 뷰포트에서 제거 (티커는 false 반환으로 스스로 해제)
	FadeTicker.Reset();
	ClearFadingScreens();
	return false;
}

void ULCOLoadingSubsystem::ClearFadingScreens()
{
	if (FadeTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FadeTicker);
		FadeTicker.Reset();
	}

	if (UGameViewportClient* Viewport = FadingViewport.Get())
	{
		for (const TSharedPtr<SWidget>& Screen : FadingScreens)
		{
			if (Screen.IsValid())
			{
				Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
			}
		}
	}
	FadingScreens.Reset();
	FadingViewport.Reset();
	FadingPreloadState.Reset();
	FadingScreenState.Reset();
}

void ULCOLoadingSubsystem::FinishLoading(bool bSuccess, const TCHAR* Reason)
{
	if (RenderTracker.IsValid()) RenderTracker->StopCounting();
	RenderTracker.Reset();
	const bool bWasLoading = bLoading;
	if (bLoading)
	{
		bLastLoadingFailed = !bSuccess;
		if (bSuccess)
		{
			UE_LOG(LogLCOLoading, Log, TEXT("Loading READY: %s"), Reason);
		}
		else
		{
			UE_LOG(LogLCOLoading, Warning, TEXT("Loading FAILED/ABORTED: %s"), Reason);
		}
	}
	bLoading = false;
	bTravelPending = false;
	bTravelRequested = false;
	bMinimalPreparation = false;
	PendingLevel.Reset();
	PendingLevelName = NAME_None;
	PendingOptions.Reset();
	if (bManualMovie)
	{
		bManualMovie = false;
		UE_LOG(LogLCOLoading, Log, TEXT("Stopping MoviePlayer: loading finished (%s)"), Reason);
		GetMoviePlayer()->StopMovie();
	}
	// 정상 완료면 서서히 사라지게, 실패 / 종료면 바로 지움
	if (bWasLoading && bSuccess)
	{
		BeginFadeOutScreens();
		FadeOutLoadingBGM(LoadingBGMFadeOutSeconds);
	}
	else
	{
		RemoveScreens();
		// 화면은 바로 지워도 소리는 툭 끊기지 않게 짧게 줄임
		FadeOutLoadingBGM(LoadingBGMFailFadeOutSeconds);
	}
	PreloadState.Reset(); // Successful fade owns its moved state; aborts release immediately.
	ActiveScreenState.Reset();
	ReleasePlayerInput();
	ActiveWorld.Reset();
	OpenLevelIssuedTime = 0.0;
	bFirstRenderLogged = false;
	RenderedFramesAtReady = 0;
	RemainingShaders = 0;
	LastCheckedFrame = MAX_uint64;
	LoadingStartTime = 0.0;
	PreparationStartTime = 0.0;
	RequiredLoadingCompletedTime = -1.0;

	if (bWasLoading)
	{
		OnLoadingFinished.Broadcast(bSuccess);
	}
}

void ULCOLoadingSubsystem::HandleWorldCleanup(UWorld* World, bool /*bSessionEnded*/, bool /*bCleanupResources*/)
{
	if (World && World == ActiveWorld.Get())
	{
		FinishLoading(false, TEXT("Prepared world destroyed"));
	}
}

FText ULCOLoadingSubsystem::SelectLoadingTipText()
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;
	TArray<FName> TipKeys = LocalizationSubsystem
		? LocalizationSubsystem->GetUITextKeysWithPrefix(TEXT("LOADING_TIP_"))
		: TArray<FName>();
	if (TipKeys.IsEmpty())
	{
		TipKeys =
		{
			TEXT("LOADING_TIP_001"),
			TEXT("LOADING_TIP_002"),
			TEXT("LOADING_TIP_003"),
			TEXT("LOADING_TIP_004")
		};
	}
	if (TipKeys.IsEmpty()) return FText::GetEmpty();

	ActiveTipKeys = MoveTemp(TipKeys);
	ActiveTipStartIndex = FMath::RandRange(0, ActiveTipKeys.Num() - 1);
	const FName SelectedTipKey = ActiveTipKeys[ActiveTipStartIndex];
	return LocalizationSubsystem
		? LocalizationSubsystem->GetUIText(SelectedTipKey)
		: FText::FromName(SelectedTipKey);
}

void ULCOLoadingSubsystem::ConfigureLoadingTips()
{
	ActiveScreenState->TipStartIndex = ActiveTipStartIndex;
	ActiveScreenState->TipRotateSeconds = ULCOLoadingSettings::Get()->TipRotateSeconds;
	RefreshLoadingTipTexts();
}

void ULCOLoadingSubsystem::HandleLanguageChanged(FName /*NewLanguage*/)
{
	// Preserve the session's key order, random start and elapsed time.
	RefreshLoadingTipTexts();
}

void ULCOLoadingSubsystem::RefreshLoadingTipTexts()
{
	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	TArray<FText> Texts;
	for (const FName Key : ActiveTipKeys)
	{
		Texts.Add(Localization ? Localization->GetUIText(Key) : FText::FromName(Key));
	}
	for (const auto& State : { ActiveScreenState, FadingScreenState })
	{
		if (State.IsValid())
		{
			FScopeLock Lock(&State->TipMutex);
			State->TipTexts = Texts;
		}
	}
	if (Texts.IsValidIndex(ActiveTipStartIndex)) ActiveTipText = Texts[ActiveTipStartIndex];
}

void ULCOLoadingSubsystem::StartLoadingBGM()
{
	// Keep the same voice and playback position, including when reversing a reveal fade-out.
	const ULCOLoadingSettings* Settings = ULCOLoadingSettings::Get();
	if (IsValid(LoadingBGMComponent) && LoadingBGMComponent->IsPlaying())
	{
		if (bLoadingBGMFadingOut)
		{
			// AdjustVolume cancels the scheduled fade-out stop without restarting playback.
			LoadingBGMComponent->AdjustVolume(Settings->LoadingBGMFadeInSeconds, Settings->LoadingBGMVolume);
			LoadingBGMFadeReadyTime = FPlatformTime::Seconds() + FMath::Max(0.f, Settings->LoadingBGMFadeInSeconds);
			bLoadingBGMFadingOut = false;
			LogLoadingBGMState(TEXT("PlaybackFadeRestored"));
		}
		else
		{
			LogLoadingBGMState(TEXT("PlaybackRetained"));
		}
		return;
	}
	if (IsValid(LoadingBGMComponent)) LoadingBGMComponent->Stop();
	LoadingBGMComponent = nullptr;
	LoadingBGMFadeReadyTime = 0.0;
	bLoadingBGMFadingOut = false;

	if (LoadingBGM.IsNull())
	{
		return;
	}

	USoundBase* Sound = LoadingBGM.LoadSynchronous();
	UWorld* World = GetWorld();
	if (!Sound || !World)
	{
		if (!Sound && !bMissingLoadingBGMWarningLogged)
		{
			UE_LOG(LogLCOLoading, Warning, TEXT("Loading BGM not found: %s"), *LoadingBGM.ToString());
			bMissingLoadingBGMWarningLogged = true;
		}
		return;
	}

	// Persist: 이전 맵이 정리될 때 같이 멈추지 않음. 자동 삭제는 끄고 이 서브시스템이 참조를 들고 있음
	// CreateSound2D가 즉시 재생될 수 있으므로 0에서 시작하고 FadeIn으로 올린다.
	LoadingBGMComponent = UGameplayStatics::CreateSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
	if (!LoadingBGMComponent)
	{
		return;
	}
	LoadingBGMComponent->bIsUISound = true;
	LoadingBGMComponent->bIgnoreForFlushing = true;
	LoadingBGMComponent->bStopWhenOwnerDestroyed = false;
	LoadingBGMComponent->FadeIn(Settings->LoadingBGMFadeInSeconds, Settings->LoadingBGMVolume);
	LoadingBGMFadeReadyTime = FPlatformTime::Seconds() + FMath::Max(0.f, Settings->LoadingBGMFadeInSeconds);
	LogLoadingBGMState(TEXT("PlaybackStarted"));
}

void ULCOLoadingSubsystem::LogLoadingBGMState(const TCHAR* Phase) const
{
	const UAudioComponent* Audio = LoadingBGMComponent.Get();
	const bool bValid = IsValid(Audio);
	// VolumeMultiplier and fade target are separate; neither includes SoundClass/device mixing gain.
	UE_LOG(LogLCOLoading, Log, TEXT("Loading BGM [%s]: valid=%d playing=%d component=%s id=%llu ownerWorld=%s currentWorld=%s volumeMultiplier=%.3f fadeTarget=%.3f fadeRemaining=%.3fs fadingOut=%d ignoreFlush=%d"),
		Phase, bValid, bValid && Audio->IsPlaying(), bValid ? *Audio->GetPathName() : TEXT("None"),
		bValid ? static_cast<uint64>(Audio->GetAudioComponentID()) : uint64(0),
		bValid ? *GetPathNameSafe(Audio->GetWorld()) : TEXT("None"), *GetPathNameSafe(GetWorld()),
		bValid ? Audio->VolumeMultiplier : 0.f, bLoadingBGMFadingOut ? 0.f : ULCOLoadingSettings::Get()->LoadingBGMVolume,
		FMath::Max(0.0, LoadingBGMFadeReadyTime - FPlatformTime::Seconds()), bLoadingBGMFadingOut,
		bValid && Audio->bIgnoreForFlushing);
}

void ULCOLoadingSubsystem::FadeOutLoadingBGM(float FadeOutSeconds)
{
	if (!LoadingBGMComponent || bLoadingBGMFadingOut)
	{
		return;
	}

	bLoadingBGMFadingOut = true;
	if (LoadingBGMComponent->IsPlaying())
	{
		// 지금 볼륨(페이드인 중이면 그 값)에서 0까지 줄인 뒤 멈춤
		LoadingBGMComponent->FadeOut(FadeOutSeconds, 0.f);
		LoadingBGMFadeReadyTime = FPlatformTime::Seconds() + FMath::Max(0.f, FadeOutSeconds);
		LogLoadingBGMState(TEXT("FadeOutStarted"));
	}
}

void ULCOLoadingSubsystem::StopLoadingBGMImmediately()
{
	if (LoadingBGMComponent)
	{
		LoadingBGMComponent->Stop();
		LoadingBGMComponent = nullptr;
	}
	LoadingBGMFadeReadyTime = 0.0;
	bLoadingBGMFadingOut = false;
}

void ULCOLoadingSubsystem::ShowLoadingScreen(const FText& TipText)
{
	FLoadingScreenAttributes Attributes;
	// One end-to-end minimum. Manual playback covers LoadMap until the UMG handoff.
	Attributes.MinimumLoadingScreenDisplayTime = 0.0f;
	bManualMovie = GetWorld() && GetWorld()->WorldType != EWorldType::PIE && IsMoviePlayerEnabled();
	Attributes.bAutoCompleteWhenLoadingCompletes = !bManualMovie;
	Attributes.bWaitForManualStop = bManualMovie;
	Attributes.bAllowEngineTick = bManualMovie;
	Attributes.bMoviesAreSkippable = false;
	Attributes.WidgetLoadingScreen = SNew(SLCOLoadingScreen).TipText(TipText).StartTime(ScreenStartTime).ScreenState(ActiveScreenState);
	GetMoviePlayer()->SetupLoadingScreen(Attributes);
}
