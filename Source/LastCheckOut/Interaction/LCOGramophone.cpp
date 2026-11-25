#include "Interaction/LCOGramophone.h"
#include "Interaction/LCOInteractComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALCOGramophone::ALCOGramophone()
{
	Body = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);

	MusicAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("MusicAudio"));
	MusicAudio->SetupAttachment(Body);
	MusicAudio->bAutoActivate = false;

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		MusicAudio->AttenuationSettings = DefaultAttenuation.Object;
	}

	// 스위치 딸깍 소리 대신 소리 없음 (필요하면 BP에서 바늘 소리 등 지정)
	TurnOnSound = nullptr;
	TurnOffSound = nullptr;

	TurnOnPrompt = NSLOCTEXT("LCOInteraction", "GramophoneTurnOnPrompt", "음악 틀기");
	TurnOffPrompt = NSLOCTEXT("LCOInteraction", "GramophoneTurnOffPrompt", "음악 끄기");
}

void ALCOGramophone::BeginPlay()
{
	if (Music)
	{
		MusicAudio->SetSound(Music);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOGramophone] %s has no Music"), *GetName());
	}

	OnSwitchChanged.AddDynamic(this, &ALCOGramophone::HandleSwitchChanged);

	Super::BeginPlay();

	// 에디터에서 켜둔 상태로 시작하면 바로 재생
	ApplyMusicState(false);
}

void ALCOGramophone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnSwitchChanged.RemoveDynamic(this, &ALCOGramophone::HandleSwitchChanged);

	Super::EndPlay(EndPlayReason);
}

void ALCOGramophone::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	ApplyMusicState(false);
}

bool ALCOGramophone::IsMusicPlaying() const
{
	return MusicAudio && MusicAudio->IsPlaying();
}

void ALCOGramophone::HandleSwitchChanged(ALCOSwitch* Switch, bool bNewIsOn)
{
	ApplyMusicState(true);
}

void ALCOGramophone::ApplyMusicState(bool bFade)
{
	if (!MusicAudio->Sound)
	{
		return;
	}

	if (bIsOn)
	{
		if (bFade && FadeInDuration > 0.f)
		{
			// 페이드아웃 중에 다시 켜도 처음부터 페이드인
			MusicAudio->FadeIn(FadeInDuration, 1.f, 0.f);
		}
		else if (!MusicAudio->IsPlaying())
		{
			// 시작 / 복원 시 여러 번 불려도 처음부터 다시 틀지 않음
			MusicAudio->Play(0.f);
		}
	}
	else if (MusicAudio->IsPlaying())
	{
		if (bFade && FadeOutDuration > 0.f)
		{
			MusicAudio->FadeOut(FadeOutDuration, 0.f);
		}
		else
		{
			MusicAudio->Stop();
		}
	}
}
