# 9th-Team2-Final-Project

🎮 **[프로젝트 이름 : Last Check-Out]**  
Unreal Engine 5.8 기반의 1인칭 심리 서바이벌 호러 / 추리 어드벤처 게임입니다.

## 1. 프로젝트 개요 (Overview)

**장르:** First-Person Psychological Survival Horror / Investigation  
(1인칭 심리 서바이벌 호러 / 추리 어드벤처)

**플랫폼:** Windows

**개발 엔진:** Unreal Engine 5.8

**개발 언어:** C++

**대상 플레이어:**  
고난도 조사 및 추론 퍼즐과 서바이벌 호러 장르를 선호하는 게이머

**예상 플레이 시간:**  
약 4 ~ 6시간

---

## 2. 프로젝트 목표

추리와 공포가 자연스럽게 결합된 게임 플레이를 구현하는 것을 목표로 합니다.

플레이어는 단순한 사건 조사를 시작으로 호텔에 숨겨진 단서를 하나씩 발견하고,  
과거의 사건을 직접 재현하며 사건의 진실에 접근하게 됩니다.

단서를 수집하고 추론하는 **조사 과정**과  
추격자를 피해 살아남아야 하는 **서바이벌 요소**를 결합하여  
긴장감 있는 게임 플레이를 구현하고자 했습니다.

---

## 3. 게임 특징 (Game Features)

### 🔎 사건 조사

호텔 곳곳에 숨겨진 단서와 증거를 조사하며 사건의 진실을 추적합니다.

### 🕰️ 과거의 현장 재현

회사에서 지급받은 특수 장비를 활용하여  
현재의 공간에서 과거에 발생했던 사건의 현장을 재현합니다.

### 🧩 추리 및 퍼즐

수집한 단서와 주변 환경을 분석하여 사건의 흐름을 추론하고  
퍼즐을 해결하며 다음 사건으로 진행합니다.

### 👁️ 심리적 공포

갑작스러운 공포 연출뿐만 아니라  
알 수 없는 존재와 폐쇄적인 호텔 공간에서 느껴지는 심리적 압박감을 중심으로 공포를 연출합니다.

### 🏃 서바이벌

조사를 진행하는 과정에서 플레이어를 위협하는 추격자가 등장하며,  
추격을 피해 안전한 장소로 이동하고 탈출해야 합니다.

---

## 4. 한 줄 요약

> 단순 실족사 조사를 위해 파견된 보험조사관이 회사에서 지급받은 특수 장비로
> '과거의 현장'을 재현하며 호텔에 숨겨진 참극에 휘말리고,
> 추격자의 위협을 피해 탈출하는 심리 서바이벌 호러.

---

## 5. 기술 스택

#### 개발 환경

- **엔진**: Unreal Engine 5.8
- **언어**: C++, Blueprint
- **IDE**: JetBrains Rider
- **버전 관리**: Git + Git LFS (GitHub), SourceTree / GitHub Desktop
- **브랜치 운영**: `main` (안정화 · 최종본), `dev` (개발 통합)
- **협업 도구**: Notion, Miro, Discord
- **플랫폼**: Windows (Steam)

#### 사용 플러그인 / 에셋

사용 플러그인 · 모듈

- Enhanced Input: 키 설정 변경이 가능한 입력 시스템
- AI Module / Navigation System: NPC · 관리인 AI
- Level Sequence (Sequencer): 컷신 · 연출
- UMG / Slate: UI · HUD
- Gameplay Tags: 상태 · 조건 관리
- Live Link · Control Rig: 메타휴먼 애니메이션
- HDRI Backdrop: 야외 하늘 · 조명
- Data Validation: 에셋 참조 검사
- Modeling Tools: 에디터 내 간단한 모델링
- Apple ARKit Face Support : 메타휴먼 얼굴 캡처(Live Link Face)에 쓰임
- Model Context Protocol / AllToolsets : 개발 보조용(Claude 연동)
- Movie Player : 로딩 화면에 쓰임
- Niagara : 먼지 파티클(엔진 기본 기능)
- Physics Core, Developer Settings, Asset Registry 등 : 엔진 기본 모듈

마켓플레이스 에셋

- 캐릭터 · 애니메이션
    - MetaHuman (Fab)
    - City Sample Crowd
    - Free Animation Library, Sample Animation Pack
    - Free Interaction Animation, FLife Anim Pack
    - Paragon Animations Retargeted To Manny
    - PHOTOGRAPHER
    - HS_Business_Suit_55
- 환경 · 소품
    - Survival Horror Props
    - Old Wooden Furniture, Free Furniture Pack, Wabi Sabi Interior
    - Classic Office, Golden Pub, Industrial Restaurant Kitchen Bar Pack
    - Underground Tunnel, Overgrown Factory ENV, Safe House, Jobsite
    - City Park, Iceland Environment, Quixel Megascans
    - Indoor Plant Pack, Modern Luxury Bed, Luggage Cart, Elevator
    - BefourStudios – Motel Reception Interior
    - Store Props Collection
    - Table Set 01
    - Tirgames Assets – Restroom
    - Road Barrier 01
    - 3DModel_FuseBox
    - Flant: Low Poly Trees Free, Monstera
    - FreeAS
- 효과
    - Dynamic Flashlight
    - Blood Decals, Footprint
 

## 6. 아키텍처

#### 클래스 다이어그램

- 게임 프레임워크 · 서브시스템
    
    ```jsx
    classDiagram
        direction LR
        class UGameInstance
        class ULCOGameInstance {
            StartMode (새 게임/이어하기)
        }
        UGameInstance <|-- ULCOGameInstance
    
        class AGameMode
        class ALCOGameMode {
            +TravelToLevel(Level, PlayerStartTag)
            +ReachEnding(EndingID)
            +AdvanceTimeOfDay()
            #StartPlay()
            #HandleMatchHasStarted()
            -StorePlayerCarryData()
            -RestorePlayerCarryData()
            -StartChapterTransition()
        }
        AGameMode <|-- ALCOGameMode
    
        class AGameModeBase
        class ALCOMainMenuGameMode
        AGameModeBase <|-- ALCOMainMenuGameMode
    
        class UGameInstanceSubsystem
        class ULCOStorySubsystem
        class ULCONotebookSubsystem
        class ULCOSaveManager {
            +SaveGame()
            +StartContinue()
            +ApplyLoadedData()
        }
        class ULCOWorldStateSubsystem {
            +CaptureWorldState()
            +ApplyWorldState()
        }
        class ULCOPuzzleSubsystem
        class ULCOLocalizationSubsystem
        class ULCOLoadingSubsystem
        class ULCOGameSettingsSubsystem
        class ULCOAudioSettingsSubsystem
        class ULCOAchievementSubsystem
        class ULCOPhotoSubsystem
        class ULCOTutorialSubsystem
        class ULCODialogueLogSubsystem
    
        UGameInstanceSubsystem <|-- ULCOStorySubsystem
        UGameInstanceSubsystem <|-- ULCONotebookSubsystem
        UGameInstanceSubsystem <|-- ULCOSaveManager
        UGameInstanceSubsystem <|-- ULCOWorldStateSubsystem
        UGameInstanceSubsystem <|-- ULCOPuzzleSubsystem
        UGameInstanceSubsystem <|-- ULCOLocalizationSubsystem
        UGameInstanceSubsystem <|-- ULCOLoadingSubsystem
        UGameInstanceSubsystem <|-- ULCOGameSettingsSubsystem
        UGameInstanceSubsystem <|-- ULCOAudioSettingsSubsystem
        UGameInstanceSubsystem <|-- ULCOAchievementSubsystem
        UGameInstanceSubsystem <|-- ULCOPhotoSubsystem
        UGameInstanceSubsystem <|-- ULCOTutorialSubsystem
        UGameInstanceSubsystem <|-- ULCODialogueLogSubsystem
    
        class USaveGame
        class ULCOSaveGame {
            ChapterID, StoryFlags, StateFlags
            NotebookEntries
            PlayerData, MapStates
            SolvedPuzzleIDs, TimeOfDay
        }
        USaveGame <|-- ULCOSaveGame
        USaveGame <|-- ULCOGameSettingsSaveGame
        USaveGame <|-- ULCOAudioSettingsSaveGame
        USaveGame <|-- ULCOAchievementSaveGame
    
        ALCOGameMode ..> ULCOSaveManager : 이어하기 적용
        ALCOGameMode ..> ULCOWorldStateSubsystem : 맵 이동 시 Capture/Apply
        ALCOGameMode ..> ULCOStorySubsystem : 챕터 진행 구독
        ULCOSaveManager ..> ULCOSaveGame : 저장/불러오기
        ULCOSaveManager ..> ULCOStorySubsystem
        ULCOSaveManager ..> ULCONotebookSubsystem
        ULCOSaveManager ..> ULCOWorldStateSubsystem
        ULCOSaveManager ..> ULCOPuzzleSubsystem
    ```
    
    !image.png
    
- 플레이어
    
    ```jsx
    classDiagram
        direction LR
        class ACharacter
        class ALCOPlayerCharacter {
            Camera / SpringArm
            FirstPersonMesh
            Flashlight (SpotLight)
        }
        ACharacter <|-- ALCOPlayerCharacter
    
        class APlayerController
        class ALCOPlayerController {
            이동·시점 차단 관리
            입력 모드 / 메뉴 입력
        }
        APlayerController <|-- ALCOPlayerController
        APlayerController <|-- ALCOMainMenuPlayerController
    
        class UAnimInstance
        UAnimInstance <|-- ULCOPlayerAnimInstance
    
        ALCOPlayerCharacter *-- UInventoryComponent : 소지품·아이템 사용·버프
        ALCOPlayerCharacter *-- ULCOQuickSlotComponent : Q 휠·카메라·손전등·UV
        ALCOPlayerCharacter *-- ULCOCameraCaptureComponent : 사진 촬영 판정
        ALCOPlayerCharacter *-- ULCOPlayerInteractionComponent : F 상호작용 트레이스
        ALCOPlayerCharacter *-- ULCOStaminaComponent : 달리기·탈진
        ALCOPlayerCharacter *-- ULCOSenseComponent : 직감(Tab)
        ALCOPlayerCharacter *-- ULCOFootstepComponent : 바닥별 발소리
        ALCOPlayerCharacter *-- ULCOHidingComponent : 숨기
        ALCOPlayerCharacter *-- ULCOCameraOcclusionComponent
        ALCOPlayerCharacter *-- USuspicionComponent : 관리인 의심도
        ALCOPlayerCharacter *-- ULCOViewFocusComponent : 연출 시점 고정·줌
    
        ULCOPlayerInteractionComponent ..> ULCOInteractComponent : 대상 감지
        ULCOCameraCaptureComponent ..> ULCOCameraCapturePointComponent : 촬영 지점
        ULCOCameraCaptureComponent ..> ULCONotebookSubsystem : 사진 등록
        ULCOSenseComponent ..> ALCOSenseVolume : 단서 감지
        ULCOFootstepComponent ..> ALCOFootstepSurfaceVolume
        
    ```
    
    !image.png
    
- 상호작용 · 저장 인터페이스
    
    ```jsx
    classDiagram
        direction TB
        class ILCOInteractionReceiver {
            <<interface>>
            +HandleInteraction(Source, Interactor)
            +IsInteractionLocked()
            +GetInteractionPrompt()
        }
        class ILCOSaveableActor {
            <<interface>>
            +SaveActorState() FLCOActorSaveState
            +LoadActorState(State)
        }
        class ULCOInteractComponent {
            상호작용 판정 메시
            외곽선 하이라이트
        }
    
        class ALCOOpenableBase {
            열림/닫힘/잠금
            살짝 열린 상태
        }
        ILCOInteractionReceiver <|.. ALCOOpenableBase
        ILCOSaveableActor <|.. ALCOOpenableBase
        ALCOOpenableBase <|-- ALCODoor
        ALCODoor <|-- ALCODoubleDoor
        ALCOOpenableBase <|-- ALCOSwingDoor
        ALCOOpenableBase <|-- ALCOContainer
        ALCOContainer <|-- ALCODrawerContainer
        ALCODrawerContainer <|-- ALCOKeyholeDrawerContainer
        ALCOContainer <|-- ALCOSwingDoorContainer
    
        class ALCOSwitch
        ILCOInteractionReceiver <|.. ALCOSwitch
        ILCOSaveableActor <|.. ALCOSwitch
        ALCOSwitch <|-- ALCOLamp
        ALCOSwitch <|-- ALCOGramophone
    
        class ALCOPuzzleBase {
            PuzzleID
            해결 시 PuzzleSubsystem 기록
        }
        ILCOInteractionReceiver <|.. ALCOPuzzleBase
        ILCOSaveableActor <|.. ALCOPuzzleBase
        ALCOPuzzleBase <|-- ALCOPuzzle_Clock
        ALCOPuzzleBase <|-- ALCOPuzzle_ChessBoard
        ALCOPuzzleBase <|-- ALCOPuzzle_FuseBox
        ALCOPuzzleBase <|-- ALCOPuzzle_FrameAlign
        ALCOPuzzleBase <|-- ALCOPuzzle_AnswerInput
        ALCOPuzzleBase <|-- ALCOPuzzle_Sequence
    
        class ALCOFieldItem
        ILCOInteractionReceiver <|.. ALCOFieldItem
        ILCOSaveableActor <|.. ALCOFieldItem
        class ALCOInspectSpot
        ILCOInteractionReceiver <|.. ALCOInspectSpot
        ILCOSaveableActor <|.. ALCOInspectSpot
        class ALCOElevator
        ILCOInteractionReceiver <|.. ALCOElevator
        ILCOSaveableActor <|.. ALCOElevator
        class ALCOCassettePlayer
        ILCOInteractionReceiver <|.. ALCOCassettePlayer
        ILCOSaveableActor <|.. ALCOCassettePlayer
        ILCOInteractionReceiver <|.. ALCOPhone
        ILCOInteractionReceiver <|.. ALCOPiano
        ILCOInteractionReceiver <|.. ALCOHidingSpot
        ILCOInteractionReceiver <|.. ALCOElevatorLanding
        ILCOInteractionReceiver <|.. ALCONPCBase
    
        ULCOInteractComponent ..> ILCOInteractionReceiver : 소유 액터에 전달
        
    ```
    
    !image.png
    
- 연출 · 레벨 이벤트
    
    ```jsx
    classDiagram
        direction LR
        class ILCOSaveableActor {
            <<interface>>
        }
        class AActor
    
        ILCOSaveableActor <|.. ALCOScareEventVolume : 문 연출+대사
        ILCOSaveableActor <|.. ALCOBlackoutScareVolume : 깜빡임·암전
        ILCOSaveableActor <|.. ALCOGlitchApparitionVolume : 복도 끝 형체·글리치
        ILCOSaveableActor <|.. ALCOCorridorSwapVolume : 복도 바꿔치기
        ILCOSaveableActor <|.. ALCOPowerOutageEvent : 지하 정전·퓨즈 복구
        ILCOSaveableActor <|.. ALCOApparitionWalkEvent : 벨보이 환영
        ILCOSaveableActor <|.. ALCOPassingFigureScare
        ILCOSaveableActor <|.. ALCOScareSoundVolume
        ILCOSaveableActor <|.. ALCOScarePhone
        ILCOSaveableActor <|.. ALCOMonologueTriggerVolume : 진입 시 독백
        ILCOSaveableActor <|.. ALCOLevelTransitionTrigger : 맵 이동·이동 막기
    
        AActor <|-- ALCOTaxiIntroDirector : 택시 인트로
        AActor <|-- ALCOArrivalCinematic : 도착 시퀀스→1인칭
        AActor <|-- ALCOPhotoYouthDirector : 사진 퀘 청년 연출
        AActor <|-- ALCOTimeOfDayManager : 챕터별 시간대 조명
        AActor <|-- ALCOWaypointMarker : 목표 마커
        AActor <|-- ALCOVisibilityRegion : 구역 가시성 최적화
        AActor <|-- ALCOTaxiScrollSegment : 무한 도로
    
        ALCOTaxiIntroDirector --> ALCOArrivalCinematic
        ALCOScareEventVolume ..> ULCOViewFocusComponent : 시점 고정
        ALCOPowerOutageEvent ..> ALCOPuzzle_FuseBox : 퓨즈 3개 → 복구
        ALCOLevelTransitionTrigger ..> ALCOGameMode : TravelToLevel
        
    ```
    
    !image.png
    
- NPC · AI
    
    ```jsx
    classDiagram
        direction LR
        class ACharacter
        class ALCONPCBase {
            NPCId
            대화 시작
            활동 지점 루틴
        }
        ACharacter <|-- ALCONPCBase
        ALCONPCBase <|-- ALCOCaretaker : 관리인 (추격 AI)
        ALCONPCBase <|-- ALCOSigolYouth : 시골 청년 (체이싱)
    
        class AAIController
        AAIController <|-- ALCOCaretakerAIController
        ALCOCaretakerAIController ..> USuspicionComponent : 의심도 → 상태
    
        class UBTTaskNode
        UBTTaskNode <|-- ULCOBTTask_DoActivity
        UBTTaskNode <|-- ULCOBTTask_FindSearchPoint
        UBTTaskNode <|-- ULCOBTTask_Interrogate
        UBTTaskNode <|-- ULCOBTTask_NextPatrolPoint
        UBTTaskNode <|-- ULCOBTTask_SetSpeed
        UBTTaskNode <|-- ULCOBTTask_SetState
        UBTTaskNode <|-- ULCOBTService_PlayerNear
    
        AActor <|-- ALCOActivitySpot : NPC 활동 지점
        AActor <|-- ALCOChasingManager : 체이싱 발자국 안내
        AActor <|-- ALCOSafeZoneVolume
        AActor <|-- ALCONPCGroupTrigger
        ALCONPCBase ..> ULCODialogueSubsystem : 대화
        
    ```
    
    !image.png
    
- UI
    
    ```jsx
    classDiagram
        direction LR
        class ULocalPlayerSubsystem
        ULocalPlayerSubsystem <|-- ULCODialogueSubsystem
        ULocalPlayerSubsystem <|-- ULCOMonologueSubsystem
        ULocalPlayerSubsystem <|-- ULCONotificationSubsystem
        ULocalPlayerSubsystem <|-- ULCOObjectiveGuideSubsystem
        ULocalPlayerSubsystem <|-- ULCOPauseMenuSubsystem
        ULocalPlayerSubsystem <|-- ULCONotebookUISubsystem
        ULocalPlayerSubsystem <|-- ULCOInventorySubsystem
        ULocalPlayerSubsystem <|-- ULCOCameraUISubsystem
        ULocalPlayerSubsystem <|-- ULCOSenseUISubsystem
        ULocalPlayerSubsystem <|-- ULCOInteractionPromptSubsystem
        ULocalPlayerSubsystem <|-- ULCOPhotoQuestSubsystem
    
        class UUserWidget
        UUserWidget <|-- ULCODialogueWidget
        UUserWidget <|-- ULCONotebookWidget
        UUserWidget <|-- ULCOInventoryWidget
        UUserWidget <|-- ULCOContainerWidget
        UUserWidget <|-- ULCOQuickSlotWidget
        UUserWidget <|-- ULCOPauseMenuWidget
        UUserWidget <|-- ULCOSettingsWidget
        UUserWidget <|-- ULCOMainMenuWidget
        UUserWidget <|-- ULCOPhoneMenuWidget
        UUserWidget <|-- ULCOLoadingScreenWidget
    
        UUserWidget <|-- ULCOSettingsPanelBase
        ULCOSettingsPanelBase <|-- ULCOGraphicsSettingsPanel
        ULCOSettingsPanelBase <|-- ULCOAudioSettingsPanel
        ULCOSettingsPanelBase <|-- ULCOGameplaySettingsPanel
        ULCOSettingsPanelBase <|-- ULCOControlsSettingsPanel
    
        ULCODialogueSubsystem --> ULCODialogueWidget
        ULCOMonologueSubsystem --> ULCOMonologueWidget
        ULCONotificationSubsystem --> ULCONotificationPopupWidget
        ULCOObjectiveGuideSubsystem --> ULCOObjectiveGuideWidget
        ULCOPauseMenuSubsystem --> ULCOPauseMenuWidget
        ULCOPauseMenuWidget --> ULCOSettingsWidget
        ULCOSettingsWidget o-- ULCOSettingsPanelBase
        
    ```
    
    !image.png
    

#### 주요 클래스 설명

- 게임 흐름
    
    
    | 클래스 | 부모 | 역할 |
    | --- | --- | --- |
    | `ULCOGameInstance` | UGameInstance | 게임 시작 모드(새 게임, 이어하기)를 맵 이동 사이에 전달해요. |
    | `ALCOGameMode` | AGameMode | 게임 흐름의 중심이에요. `StartPlay`에서 새 게임 초기화나 이어하기를 적용해요. 맵 액터의 BeginPlay보다 먼저 실행돼야 해서 BeginPlay가 아니라 StartPlay를 써요. `TravelToLevel(Level, PlayerStartTag)`은 이동 전에 플레이어 데이터와 맵 상태를 보관해요. 도착 위치는 `?Entry=태그`로 정해요. 이 밖에 챕터 전환(시작 맵, 시간대, 자동 저장), 엔딩, 도착 후 버프 재적용도 맡아요. |
    | `ALCOMainMenuGameMode` / `ALCOMainMenuPlayerController` | GameModeBase / PlayerController | 메인 메뉴 전용이에요. |
    | `ALCOPlayerController` | APlayerController | 입력 모드, 커서, 메뉴 입력을 관리해요. 이동·시점 차단은 "건 쪽이 푸는" 방식으로 관리해요. |
    | `ALCOLevelTransitionTrigger` | AActor, ISaveable | 박스에 들어가면 맵을 이동해요. 조건이 맞으면 이동을 막고 대사를 띄우는 옵션도 있어요(예: 1막 별관 입구). |
    | `ALCOTimeOfDayManager` | AActor | 챕터에 따라 시간대를 정해요(1막 정오, 2막 해질녘, 3막 저녁). 태양, 하늘, 노출 프리셋은 `ULCOTimeOfDayPresetAsset`에 있어요. |
- 진행 데이터 (GameInstance Subsystem)
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ULCOStorySubsystem` | 챕터, 스토리 플래그(K01~K16), 상태 플래그(예: `C2_NotebookConfiscated`), 지배인 보고 결과를 관리해요. 이벤트 `OnChapterAdvanced`, `OnReportResolved`, `OnStateFlagChanged`를 GameMode, 대화, UI, 도전과제가 받아요. |
    | `ULCONotebookSubsystem` | 수첩 항목(단서 E, 증언 T, 추리 K, 사진, 목표)을 등록하고 조회해요. 데이터 원본은 `DT_NotebookData`예요. 추리 조합과 해금 규칙도 여기서 처리해요. |
    | `ULCOSaveManager` | 세이브 슬롯 1개(`LCO_Save`)를 비동기로 저장해요. 이어하기는 파일 읽기 → 저장한 맵으로 이동 → 새 GameMode가 `ApplyLoadedData()`를 호출하는 순서예요. |
    | `ULCOWorldStateSubsystem` | 맵별 액터 상태(열림, 잠김, 켜짐, 남은 아이템)를 보관해요. `ILCOSaveableActor`를 구현한 액터만 대상이고, 키는 레벨(인스턴스)과 액터 이름이에요. |
    | `ULCOPuzzleSubsystem` | 퍼즐 ID별 해결 기록을 보관해요. 퍼즐은 BeginPlay에서 이 기록을 읽어 해결 상태를 복원해요. |
    | `ULCOLocalizationSubsystem` | `Localization/*.csv`(UI, Items, Notebook, Dialogue_*, DialogueFlow_*)를 런타임에 읽어서 10개 언어 텍스트를 제공해요. 가장 많이 참조되는 서브시스템이에요(82회). |
    | `ULCOLoadingSubsystem` | 로딩 화면을 관리해요(화면을 먼저 덮기, 비동기 미리 불러오기, 렌더링 프레임 기준 준비 판정). 설정은 `ULCOLoadingSettings`에 있어요. |
    | `ULCOGameSettingsSubsystem` | 그래픽 5단계 프리셋, 해상도, 마우스, 키 설정을 관리해요(Enhanced Input User Settings). |
    | `ULCOAudioSettingsSubsystem` | 마스터, BGM, 효과음, 음성 볼륨을 관리해요. Sound Mix를 오디오 장치별로 적용해요. |
    | `ULCOAchievementSubsystem` | 도전과제 27개를 관리해요(단발, 횟수, 수집형). 상호작용한 액터의 태그나 클래스로 진행도가 자동으로 올라가요. 진행도는 별도 슬롯에 저장해서 새 게임을 시작해도 유지돼요. |
    | `ULCOPhotoSubsystem` | 카메라로 찍은 실제 사진을 수첩 이미지로 보관해요. |
- 플레이어
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ALCOPlayerCharacter` | 1인칭 캐릭터예요. 메타휴먼 외형 메시, 1인칭 팔과 손전등, 카메라 메시를 갖고 있고 아래 컴포넌트들을 조합해요. |
    | `UInventoryComponent` | 소지품을 관리해요. `CanAddItem`으로 중복 불가 아이템(증거품, 열쇠, 장비)을 판정하고, 아이템이 들어오면 `OnItemAdded`를 보내요. 아이템 사용 시 버프를 적용해요(`FItemData::BuffEffects`). |
    | `ULCOQuickSlotComponent` | Q 휠 7칸(카메라, 손전등 고정 + 소비 아이템 5칸)이에요. 손전등 일반/UV 전환, 연출 중 카메라 사용 금지(`SetCameraBlocked`)도 여기서 처리해요. |
    | `ULCOCameraCaptureComponent` | 촬영을 판정해요(거리, 중복, 퀘스트 순서, 필름). 촬영 지점은 `ULCOCameraCapturePointComponent`로 표시해요. |
    | `ULCOPlayerInteractionComponent` | F 상호작용 트레이스예요. 대상의 `ULCOInteractComponent`를 거쳐 `ILCOInteractionReceiver`를 호출하고, 상호작용한 대상을 도전과제에도 전달해요. |
    | `ULCOStaminaComponent` | 달리기와 탈진을 관리해요. 시간 기준으로 계산해서 Alt+Tab에도 튀지 않아요. |
    | `ULCOSenseComponent` | 직감(Tab) 능력이에요. 주변 `ALCOSenseVolume`의 단서를 감지하고 횟수를 관리해요. |
    | `ULCOFootstepComponent` | 물리 재질이나 `ALCOFootstepSurfaceVolume`에 따라 바닥별 발소리 큐를 재생해요. |
    | `ULCOViewFocusComponent` | 연출용 공용 컴포넌트예요. 이동·시점 잠금, 대상 쪽으로 회전, 줌인을 처리해요. |
    | `ULCOHidingComponent` / `USuspicionComponent` | 숨기, 관리인 의심도예요. |
- 상호작용 · 저장
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ILCOInteractionReceiver` | 상호작용 공통 인터페이스예요. `HandleInteraction`, `IsInteractionLocked`, `GetInteractionPrompt`를 C++과 BP 모두에서 구현할 수 있어요. |
    | `ILCOSaveableActor` | 저장 공통 인터페이스예요. `SaveActorState`와 `LoadActorState`만 구현하면 맵 이동, 세이브, 이어하기, 새 게임에 자동으로 연결돼요. |
    | `ULCOInteractComponent` | 상호작용 판정 메시예요. 외곽선 하이라이트를 처리하고, 다른 액터의 외곽선을 함께 켜는 `HighlightActors`도 지원해요. |
    | `ALCOOpenableBase` | 열고 닫히는 물건의 부모예요. 열림, 닫힘, 잠금, 살짝 열린 상태를 가져요. 자식으로 문(`ALCODoor`, `ALCODoubleDoor`, `ALCOSwingDoor`)과 수납(`ALCOContainer` → `ALCODrawerContainer` → `ALCOKeyholeDrawerContainer`)이 있어요. |
    | `ALCOSwitch` | 켜짐/꺼짐 액터의 부모예요. 자식은 `ALCOLamp`, `ALCOGramophone`이에요. |
    | `ALCOPuzzleBase` | 퍼즐의 부모예요(PuzzleID, 해결 기록). 자식은 시계, 체스판, 퓨즈박스, 액자 맞추기, 정답 입력, 순서 퍼즐 6종이에요. |
    | `ALCOFieldItem` | 바닥에 놓인 아이템이에요. 주우면 인벤토리에 들어가고, 주운 상태가 저장돼요. |
    | `ALCOInspectSpot` | 보이지 않는 조사 지점이에요. 시선을 고정하고 대사를 띄우며, 한 번만 실행하는 옵션과 조건을 가져요. |
    | `ALCOElevator` / `ALCOElevatorLanding` / `ALCOPhone` / `ALCOPiano` / `ALCOCassettePlayer` | 개별 상호작용 오브젝트예요. |
    | `ULCORevealLightComponent` / `ULCORevealDiscoveryComponent` | UV 손전등 빛이 닿으면 숨은 데칼이 드러나고, 발견 판정을 해요. |
- 연출
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ALCOTaxiIntroDirector` | 택시 인트로예요. 대화, 위치 자막, BGM, 입력 잠금을 처리하고 한 번 본 뒤에는 건너뛰어요. |
    | `ALCOArrivalCinematic` | 터널 시퀀스 → 본관 카메라 → 후진 → 1인칭 블렌드 → 도착 대사 순서로 진행해요. |
    | `ALCOScareEventVolume` | 진입하면 문 연출(열림, 닫힘, 잠김), 시점 회전, 대사를 실행해요. |
    | `ALCOBlackoutScareVolume` | 조명 깜빡임, 암전, 손자국 연출이에요. |
    | `ALCOGlitchApparitionVolume` | 복도 끝 형체예요. Custom Stencil로 형체에만 글리치를 걸어요. |
    | `ALCOCorridorSwapVolume` | 뒤돌면 복도가 바뀌는 연출이에요. |
    | `ALCOPowerOutageEvent` | 지하 정전 → 퓨즈 퍼즐 → 전기 복구까지 상태를 저장해요. |
    | `ALCOApparitionWalkEvent` | 벨보이 환영이 걷다가 사라지는 연출이에요. |
    | `ALCOMonologueTriggerVolume` | 진입하면 독백이나 대사를 띄우고, 상태 플래그로 한 번만 실행해요. |
    | `ALCOPhotoYouthDirector` | 사진 서브퀘스트의 시골 청년 연출이에요. |
    | `ALCOWaypointMarker` | 목표 마커예요. 화면 밖에 있으면 가장자리에 화살표를 보여 줘요. |
    | `ALCOVisibilityRegion` / `ULCOVisibilityRegionSubsystem` | 구역별 가시성으로 최적화해요(이웃 구역 연결). |
- UI
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ULCODialogueSubsystem` + `ULCODialogueWidget` | `DialogueFlow_*.csv` 노드를 따라 진행해요(선택지, 조건, `EventID`). `GIVE_<ItemID>` 이벤트는 대화가 정상 완료될 때만 지급해요. 영화 자막형 타자 효과를 써요. |
    | `ULCOMonologueSubsystem` | 혼잣말 대기열이에요. 대화창이 열려 있으면 기다리고, 추리 결과는 즉시 표시해요. |
    | `ULCONotificationSubsystem` | 아이템 획득과 수첩 기록 알림이에요. 대화 중에 생긴 알림은 모았다가 대화가 끝나면 보여 줘요. |
    | `ULCONotebookWidget` | 수첩이에요(목표, 단서, 증언, 사진, 지도, 조합 탭). 지도 데이터는 `ULCONotebookMapData`(`DA_NotebookMap`)예요. |
    | `ULCOObjectiveGuideSubsystem` | 목표 패널과 조작키 안내예요. 메인과 의뢰 목표를 함께 진행하고, 추적할 목표를 고를 수 있어요. |
    | `ULCOPauseMenuSubsystem` | 플레이 가능한 모든 맵에 일시정지 메뉴를 자동으로 만들어요. |
    | `ULCOSettingsWidget` + `ULCOSettingsPanelBase` 4종 | 설정창이에요(그래픽, 오디오, 게임플레이, 조작). 그래픽은 확인/되돌리기를 거쳐요(`ULCOGraphicsConfirmWidget`). |
    | `ULCOQuickSlotWidget` / `ULCOQuickSlotWheelRing` | Q 휠이에요. 원판은 텍스처 없이 코드로 그려요. |
    | `ULCOUIWidgetLookup` | HUD 안의 위젯을 클래스 기준으로 찾는 공용 함수예요. |
- NPC · AI
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ALCONPCBase` | NPC의 부모예요(NPCId, 대화, 활동 지점 루틴, 머리 시선 추적). `ILCOInteractionReceiver`를 구현해서 F로 대화해요. |
    | `ALCOCaretaker` + `ALCOCaretakerAIController` | 관리인이에요. 플레이어 의심도 구간에 따라 순찰, 수색, 경고, 추격으로 바뀌어요(Behavior Tree). |
    | `ALCOSigolYouth` + `ALCOChasingManager` | 시골 청년 체이싱이에요. NavMesh 최단 경로를 발자국 데칼로 안내해요. |
    | `ULCOBTTask_*` / `ULCOBTService_PlayerNear` | BT 노드예요(활동, 수색 지점, 심문, 순찰, 속도, 상태). |
- 에디터 모듈
    
    
    | 클래스 | 역할 |
    | --- | --- |
    | `ULCOSoundClassValidator` | `LastCheckOutEditor` 모듈에 있어요. SoundWave나 SoundCue를 저장할 때 Sound Class가 없으면 경고해요(외부 팩 폴더는 제외). |

#### 폴더 구조

- 저장소 최상위
    
    ```jsx
    9th-Team2-Final-Project/
    ├─ LastCheckOut.uproject
    ├─ Config/                  DefaultEngine/Game/Input/Scalability.ini
    ├─ Source/
    │  ├─ LastCheckOut/         게임 모듈 (Runtime)
    │  └─ LastCheckOutEditor/   에디터 모듈 (에셋 검증)
    ├─ Content/                 에셋 (아래 5-3)
    ├─ Localization/            대사·UI·아이템·수첩 CSV (10개 언어)
    ├─ Docs/                    AudioLicenses.md 등
    └─ Tools/MapCapture/        수첩 지도 생성·검증 스크립트
    ```
    
- Source/LastCheckOut
    
    ```jsx
    Source/LastCheckOut/
    ├─ Core/            GameInstance, 설정·도전과제 서브시스템, 오디오 헬퍼, 내비게이션 설정
    ├─ Game/            GameMode, 맵 이동 트리거, 연출·공포 액터, 택시/도착 연출,
    │                   시간대, 사진 퀘스트, 가시성 구역, 목표 마커, ViewFocus
    ├─ Player/          PlayerCharacter, PlayerController, AnimInstance,
    │                   상호작용·스태미나·직감·발소리·카메라 가림 컴포넌트
    ├─ Interaction/     상호작용 인터페이스, 문·수납·스위치·엘리베이터·전화·피아노·조사 지점
    │  └─ Reveal/       UV 빛 감지·숨은 데칼 발견
    ├─ Inventory/       InventoryComponent, 슬롯 구조체
    ├─ Item/            FItemData(DT 행), FieldItem
    ├─ QuickSlot/       Q 휠 컴포넌트
    ├─ CameraCapture/   촬영 컴포넌트, 촬영 지점 컴포넌트
    ├─ Notebook/        수첩 서브시스템, 수첩 타입·지도 데이터, 사진 서브시스템
    ├─ Story/           스토리 서브시스템, 플래그·ID 정의
    ├─ Puzzle/          퍼즐 부모·서브시스템·시점 컴포넌트, 퍼즐 6종
    ├─ Save/            SaveGame, SaveManager, SaveableActor 인터페이스, 월드 상태
    ├─ Localization/    CSV 로딩 서브시스템
    ├─ NPC/             NPC 부모, 관리인, 시골 청년, 그룹 트리거, AnimNotify
    ├─ AI/              관리인 AIController, 의심도, BT Task/Service
    │  ├─ Activity/     NPC 활동 지점
    │  └─ Chasing/      체이싱 매니저, 안전 구역
    └─ UI/              대화·독백·알림·수첩·인벤토리·퀵슬롯·카메라·직감·로딩·
       │                메인 메뉴·일시정지·전화·목표 안내 위젯과 서브시스템
       └─ Settings/     설정 패널 4종, 키 설정 줄, 그래픽 확인창
    ```
    
- Content
    
    ```jsx
    Content/
    ├─ Core/              BP_LCOGameMode, BP_LCOHUD, BP_LCOPlayerController, PhysicalMaterials
    ├─ Characters/        Player(입력 IA/IMC, 발소리), NPC, Anim, Mannequins, Common
    ├─ MetaHumans/        NPC 메타휴먼 12명 (Bellboy, Caretaker, FrontDesk …)
    ├─ AI/                Behavior Tree, Blackboard
    ├─ Interactables/     Object(문·서랍·가구 BP), Cinematic, Reveal, Test
    ├─ Scare/             공포 연출 BP (BP_ScareEventVolume, BP_Bellboy_Apparition …)
    ├─ Sequence/          레벨 시퀀스 (LS_Arrival_Tunnel, LS_Arrival_PullBack …)
    ├─ Data/
    │  ├─ DT/             DT_ItemData, DT_NotebookData, DT_Achievements
    │  ├─ DA/             DA_NotebookMap
    │  └─ Items/          아이템 아이콘(T_Icon_*)·필드 아이템
    ├─ UI/                Common, HUD, Inventory, Maps(수첩 지도), Menu, NoteBook, Settings
    ├─ Audio/             BGM, SFX, Voice, MasterClass(SC_*)
    ├─ Map/
    │  ├─ Test/                   플레이 맵 (MainMenu_Test, Test_Taxi, Test_OutdoorSetting,
    │  │                          Test_Hotel, Test_HotelAnnex …) — 이름은 Test지만 실제 진행 맵
    │  ├─ Hotel_Level_Instance/   구역별 레벨 인스턴스 (Inst_Hotel_New, _B1, _Garden, _Annex …)
    │  ├─ ItemMap/                아이템 배치 전용 서브 레벨
    │  └─ L_Hotel/                방 단위 레벨 인스턴스 (LI_B1_ShowerRoom)
    ├─ Environment/       Landscape, Road, Taxi, Evidence, Materials
    ├─ Materials_PostProcess/  글리치, 외곽선, 직감, 속도 버프 PP 머티리얼
    ├─ FX/                Dust(Niagara), Lighting
    ├─ HDRI/              HDRI Backdrop, 창밖 풍경
    ├─ Sandbox/           팀원 개인 작업 폴더 (HD, HJ, WB)
    ├─ Developers/, Collections/
    └─ (git 제외) IgnoredAssets/ · DynamicFlashlight/ · Fab/MetaHuman/ · Outfit/
                           마켓플레이스 팩, 용량 문제로 구글 드라이브 공유
    ```
    
- 데이터 파일 (Localization/)
    
    
    | 파일 | 내용 |
    | --- | --- |
    | `UI.csv` | UI 문구, 독백, 튜토리얼 |
    | `Items.csv` | 아이템 이름과 설명 |
    | `Notebook.csv` / `NotebookTags.csv` | 수첩 항목 텍스트 / 태그와 완료 조건 |
    | `Dialogue_<NPC>.csv` | 대사 텍스트 (TextKey → 10개 언어) |
    | `DialogueFlow_<NPC>.csv` | 대화 노드 흐름 (Node, TextKey, 다음 노드, 선택지, 조건, EventID, 종료) |
    | `DialogueLog.csv` | 대화 기록용 |

## 7. 팀원 및 역할 (Team & Roles)

| 구분 | 이름 | 담당 영역 |
|---|---|---|
| 👑 팀장 | **김현준** | Level Design / UI |
| 🔹 부팀장 | **장희동** | Level Design / UI |
| 👤 팀원 | **윤재성** | Character / Player Control / Animation |
| 👤 팀원 | **전병규** | Inventory / Item System |
| 👤 팀원 | **박지훈** | GameMode / Game Flow |
| 👤 팀원 | **김원빈** | AI / Combat System |
| 👤 팀원 | **임윤택** | Puzzle Gimmick / Interaction System |
