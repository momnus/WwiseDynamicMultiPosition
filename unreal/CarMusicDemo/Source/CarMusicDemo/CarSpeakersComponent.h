// Plays one multichannel Wwise event through several points of a moving actor: a channel per speaker, one voice.
#pragma once

#include "CoreMinimal.h"
#include "AkGameplayTypes.h"
#include "Components/ActorComponent.h"
#include "CarSpeakersComponent.generated.h"

class UAkAudioEvent;
class UAkComponent;

USTRUCT(BlueprintType)
struct FCarSpeaker
{
	GENERATED_BODY()

	/** Place of the speaker in the space of the actor, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers", meta = (MakeEditWidget = true))
	FTransform Place;

	/** Channels of the audio file that this speaker plays. Do not use LFE: Wwise drops it on headphones and stereo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers")
	FAkChannelMask Plays;
};

/**
 * UAkComponent sends a single position to Wwise every time its actor moves, and that replaces multiple positions.
 * So this component sends the speakers again every frame, after all movement of the frame.
 * The listener of the integration ticks before the camera is updated and stays one frame behind; see bListenerAfterCamera.
 */
UCLASS(ClassGroup = "Audiokinetic", meta = (BlueprintSpawnableComponent))
class UCarSpeakersComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCarSpeakersComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers")
	TObjectPtr<UAkAudioEvent> Music;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers")
	TArray<FCarSpeaker> Speakers;

	/** 1 if the attenuations of the Wwise project are in centimetres, 100 if they are in metres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers", meta = (ClampMin = "0.01"))
	float AttenuationScale = 1.f;

	/** Moves the tick of the Wwise listener after the camera update, for the whole game. Without it the listener is one
	 *  frame late, and at speed every sound of the car runs ahead of the driver (83 cm at 180 km/h and 60 fps). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Car Speakers")
	bool bListenerAfterCamera = true;

	/** The Wwise object of the speakers, for RTPCs, switches and events of your own. */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Car Speakers")
	TObjectPtr<UAkComponent> AkComponent;

	/** Sends the speakers to Wwise now. Called every frame. */
	UFUNCTION(BlueprintCallable, Category = "Car Speakers")
	void SendSpeakers();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};
