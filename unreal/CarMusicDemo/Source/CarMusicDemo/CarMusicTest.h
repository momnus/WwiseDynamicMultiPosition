// Drives a car through five ways of placing three speakers and records what the driver hears. Used by the check of the article.
// UnrealEditor-Cmd.exe CarMusicDemo.uproject /Engine/Maps/Entry -game -nullrhi -unattended -CarOut=D:/out
#pragma once

#include "CoreMinimal.h"
#include "AkGameplayTypes.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "CarMusicTest.generated.h"

class UAkAudioEvent;
class UAkComponent;
class UCameraComponent;
class UCarSpeakersComponent;

UENUM()
enum class ECarMode : uint8
{
	Still,      // the component, the car stands: this is how it must sound
	Once,       // Set Multiple Positions once on Begin Play
	BeforeMove, // every Tick, but before the actor moves
	AfterMove,  // every Tick, after the actor has moved
	Component,  // UCarSpeakersComponent
	Count
};

UCLASS()
class ACarMusicCar : public AActor
{
	GENERATED_BODY()

public:
	ACarMusicCar();
	void Begin(ECarMode InMode, UAkAudioEvent* Music);
	virtual void Tick(float DeltaTime) override;

	UPROPERTY() TObjectPtr<UCameraComponent> Head;
	UPROPERTY() TObjectPtr<UAkComponent> Ak;
	UPROPERTY() TObjectPtr<UCarSpeakersComponent> Speakers;
	double Speed = 5000; // cm/s

private:
	void Send() const;
	ECarMode Mode = ECarMode::Still;
};

UCLASS()
class ACarMusicGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACarMusicGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	void Next();
	void Save() const;

	UPROPERTY() TObjectPtr<ACarMusicCar> Car;
	UPROPERTY() TObjectPtr<UAkAudioEvent> Music;
	FString Out;
	int32 Mode = -1;
	int32 Frame = 0;
	bool bCapturing = false;
};
