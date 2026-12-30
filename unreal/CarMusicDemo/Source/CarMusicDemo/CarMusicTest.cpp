#include "CarMusicTest.h"

#include "AkAudioDevice.h"
#include "AkAudioEvent.h"
#include "AkComponent.h"
#include "AkGameplayStatics.h"
#include "AkSettings.h"
#include "Camera/CameraComponent.h"
#include "CarSpeakersComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Wwise/API/WwiseSoundEngineAPI.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, CarMusicDemo, "CarMusicDemo");
DEFINE_LOG_CATEGORY_STATIC(LogCarMusic, Log, All);

namespace
{
	constexpr int32 Fps = 60;
	constexpr int32 Warmup = 20, Length = 150; // frames of one mode
	const FVector HeadPlace(0, 0, 100);        // cm: x forward, y right, z up
	const FVector Places[3] = {{30, -76, 60}, {30, 76, 60}, {-140, 0, 80}};
	const int32 Masks[3] = {AK_SPEAKER_FRONT_LEFT, AK_SPEAKER_FRONT_RIGHT, AK_SPEAKER_FRONT_CENTER};
	const TCHAR* Names[] = {TEXT("still"), TEXT("once"), TEXT("before_move"), TEXT("after_move"), TEXT("component")};

	FCriticalSection Lock;
	TArray<float> Samples;
	int32 Channels = 0;

	void Capture(AkAudioBuffer& Buffer, AkOutputDeviceID, void*)
	{
		FScopeLock Scope(&Lock);
		Channels = Buffer.NumChannels();
		Samples.Append(static_cast<const float*>(Buffer.GetInterleavedData()), Buffer.uValidFrames * Channels);
	}
}

ACarMusicCar::ACarMusicCar()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Head = CreateDefaultSubobject<UCameraComponent>(TEXT("Head"));
	Head->SetupAttachment(RootComponent);
	Head->SetRelativeLocation(HeadPlace);
}

void ACarMusicCar::Begin(ECarMode InMode, UAkAudioEvent* Music)
{
	Mode = InMode;
	if (Mode == ECarMode::Still)
	{
		Speed = 0;
	}
	if (Mode == ECarMode::Still || Mode == ECarMode::Component)
	{
		Speakers = NewObject<UCarSpeakersComponent>(this);
		Speakers->Music = Music;
		Speakers->AttenuationScale = 100; // the attenuations of the demo are in metres
		for (int32 K = 0; K < 3; ++K)
		{
			FCarSpeaker& S = Speakers->Speakers.AddDefaulted_GetRef();
			S.Place = FTransform(Places[K]);
			S.Plays.ChannelMask = Masks[K];
		}
		Speakers->RegisterComponent();
		return;
	}
	// The component of the first mode has moved the listener after the camera. Back to what the integration does
	if (UAkComponent* Listener = FAkAudioDevice::Get()->GetSpatialAudioListener())
	{
		Listener->SetTickGroup(TG_DuringPhysics);
	}
	Ak = NewObject<UAkComponent>(this);
	Ak->SetupAttachment(RootComponent);
	Ak->RegisterComponent();
	Ak->SetAttenuationScalingFactor(100);
	Send();
	Music->PostOnComponent(Ak, FOnAkPostEventCallback(), 0, true);
}

void ACarMusicCar::Send() const
{
	TArray<FAkChannelMask> M;
	TArray<FTransform> P;
	for (int32 K = 0; K < 3; ++K)
	{
		M.AddDefaulted_GetRef().ChannelMask = Masks[K];
		P.Add(FTransform(Places[K]) * GetActorTransform());
	}
	UAkGameplayStatics::SetMultipleChannelMaskEmitterPositions(Ak, M, P, AkMultiPositionType::MultiDirections);
}

void ACarMusicCar::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Mode == ECarMode::BeforeMove)
	{
		Send();
	}
	if (Speed > 0)
	{
		AddActorWorldOffset(FVector(Speed * DeltaTime, 0, 0));
	}
	if (Mode == ECarMode::AfterMove)
	{
		Send();
	}
}

ACarMusicGameMode::ACarMusicGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ASpectatorPawn::StaticClass();
}

void ACarMusicGameMode::BeginPlay()
{
	Super::BeginPlay();
	const FString Banks = GetDefault<UAkSettings>()->RootOutputPath.Path; // relative to Content, as the integration reads it
	if (!FParse::Value(FCommandLine::Get(), TEXT("CarOut="), Out))
	{
		UE_LOG(LogCarMusic, Warning, TEXT("Nothing to do: start with -CarOut=<folder for the recordings>"));
		SetActorTickEnabled(false);
		return;
	}

	// The event as the Wwise browser of the editor would make it
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const FString Info = (FPaths::IsRelative(Banks) ? FPaths::ProjectContentDir() / Banks : Banks) / TEXT("Windows/SoundbanksInfo.json");
	if (!FFileHelper::LoadFileToString(Text, *Info) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root))
	{
		UE_LOG(LogCarMusic, Error, TEXT("Cannot read %s"), *Info);
		FPlatformMisc::RequestExitWithStatus(false, 2);
		return;
	}
	Music = NewObject<UAkAudioEvent>(this, TEXT("Play_Test_LRC"));
	for (const TSharedPtr<FJsonValue>& Bank : Root->GetObjectField(TEXT("SoundBanksInfo"))->GetArrayField(TEXT("SoundBanks")))
	{
		const TArray<TSharedPtr<FJsonValue>>* Events;
		if (!Bank->AsObject()->TryGetArrayField(TEXT("Events"), Events)) continue;
		for (const TSharedPtr<FJsonValue>& E : *Events)
		{
			if (E->AsObject()->GetStringField(TEXT("Name")) != TEXT("Play_Test_LRC")) continue;
			FGuid Guid;
			FGuid::Parse(E->AsObject()->GetStringField(TEXT("GUID")), Guid);
			Music->EventInfo = FWwiseEventInfo(Guid, int32(FCString::Strtoui64(*E->AsObject()->GetStringField(TEXT("Id")), nullptr, 10)), FName("Play_Test_LRC"));
		}
	}
	Music->LoadData();
	UE_LOG(LogCarMusic, Display, TEXT("Event %u, loaded %d"), Music->EventInfo.WwiseShortId, Music->IsDataFullyLoaded());

	// Every frame is 1/Fps of the game and of the sound. The -benchmark flag does the same, but the integration goes silent with it
	FApp::SetFixedDeltaTime(1.0 / Fps);
	FApp::SetUseFixedTimeStep(true);
	IWwiseSoundEngineAPI* Engine = IWwiseSoundEngineAPI::Get();
	UAkGameplayStatics::SetPanningRule(PanningRule::PanningRule_Headphones); // the integration starts with Speakers
	Engine->SetOfflineRendering(true);
	Engine->SetOfflineRenderingFrameTime(1.f / Fps);
}

void ACarMusicGameMode::Next()
{
	if (Car)
	{
		Car->Destroy();
	}
	if (++Mode == int32(ECarMode::Count))
	{
		UE_LOG(LogCarMusic, Display, TEXT("Done"));
		SetActorTickEnabled(false);
		FPlatformMisc::RequestExitWithStatus(false, 0);
		return;
	}
	Frame = 0;
	Car = GetWorld()->SpawnActor<ACarMusicCar>();
	GetWorld()->GetFirstPlayerController()->SetViewTarget(Car);
	Car->Begin(ECarMode(Mode), Music);
}

void ACarMusicGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bCapturing) // the output of Wwise exists only some frames after the start
	{
		const AKRESULT Result = IWwiseSoundEngineAPI::Get()->RegisterCaptureCallback(Capture);
		bCapturing = Result == AK_Success;
		if (!bCapturing && ++Frame == 300)
		{
			UE_LOG(LogCarMusic, Error, TEXT("Cannot record the output of Wwise: %d"), int32(Result));
			FPlatformMisc::RequestExitWithStatus(false, 3);
		}
		return;
	}
	if (Mode < 0 || Frame == Warmup + Length)
	{
		if (Mode >= 0)
		{
			Save();
		}
		Next();
		return;
	}
	if (Frame++ == Warmup)
	{
		FScopeLock Scope(&Lock);
		Samples.Reset();
	}
}

void ACarMusicGameMode::Save() const
{
	FScopeLock Scope(&Lock);
	const uint32 Rate = IWwiseSoundEngineAPI::Get()->GetSampleRate();
	TArray<uint8> File;
	const auto Put = [&File](const auto& X) { File.Append(reinterpret_cast<const uint8*>(&X), sizeof(X)); };
	const uint32 Bytes = Samples.Num() * 4;
	File.Append(reinterpret_cast<const uint8*>("RIFF"), 4), Put(uint32(36 + Bytes));
	File.Append(reinterpret_cast<const uint8*>("WAVEfmt "), 8), Put(uint32(16)), Put(uint16(3)), Put(uint16(Channels));
	Put(Rate), Put(uint32(Rate * Channels * 4)), Put(uint16(Channels * 4)), Put(uint16(32));
	File.Append(reinterpret_cast<const uint8*>("data"), 4), Put(Bytes);
	File.Append(reinterpret_cast<const uint8*>(Samples.GetData()), Bytes);
	const FString Name = Out / FString::Printf(TEXT("ue_%d_%s"), Mode, Names[Mode]);
	FFileHelper::SaveArrayToFile(File, *(Name + TEXT(".wav")));
	UE_LOG(LogCarMusic, Display, TEXT("Saved %s: %d samples, %d channels"), *Name, Samples.Num(), Channels);
}
