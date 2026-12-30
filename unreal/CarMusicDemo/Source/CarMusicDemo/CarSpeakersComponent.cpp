#include "CarSpeakersComponent.h"

#include "AkAudioDevice.h"
#include "AkAudioEvent.h"
#include "AkComponent.h"
#include "AkGameplayStatics.h"
#include "GameFramework/Actor.h"

UCarSpeakersComponent::UCarSpeakersComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork; // the actor has moved and UAkComponent has sent its single position
}

void UCarSpeakersComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	AkComponent = NewObject<UAkComponent>(Owner, TEXT("CarSpeakersAk"));
	AkComponent->SetupAttachment(Owner->GetRootComponent());
	AkComponent->RegisterComponent();
	AkComponent->SetAttenuationScalingFactor(AttenuationScale);
	SendSpeakers();
	if (Music)
	{
		Music->PostOnComponent(AkComponent, FOnAkPostEventCallback(), 0, true);
	}
}

void UCarSpeakersComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AkComponent)
	{
		AkComponent->DestroyComponent();
		AkComponent = nullptr;
	}
	Super::EndPlay(Reason);
}

void UCarSpeakersComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FAkAudioDevice* Device = FAkAudioDevice::Get();
	UAkComponent* Listener = Device ? Device->GetSpatialAudioListener() : nullptr;
	if (bListenerAfterCamera && Listener && Listener->PrimaryComponentTick.TickGroup != TG_PostUpdateWork)
	{
		Listener->SetTickGroup(TG_PostUpdateWork); // every frame: the integration makes a new listener with every player
	}
	SendSpeakers();
}

void UCarSpeakersComponent::SendSpeakers()
{
	if (!AkComponent || Speakers.Num() == 0)
	{
		return;
	}
	const FTransform& Car = GetOwner()->GetActorTransform();
	TArray<FAkChannelMask> Masks;
	TArray<FTransform> Places;
	Masks.Reserve(Speakers.Num());
	Places.Reserve(Speakers.Num());
	for (const FCarSpeaker& Speaker : Speakers)
	{
		Masks.Add(Speaker.Plays);
		Places.Add(Speaker.Place * Car);
	}
	UAkGameplayStatics::SetMultipleChannelMaskEmitterPositions(AkComponent, Masks, Places, AkMultiPositionType::MultiDirections);
}
