// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopPlayerState.h"
#include "Bed.h"
#include "PlayerCharacter.h"

ACoopPlayerState::ACoopPlayerState()
{
	VOIPTalkerComponent = CreateDefaultSubobject<UCoopVOIPTalker>(TEXT("VOIP Talker Component"));
}

void ACoopPlayerState::BeginPlay()
{
	Super::BeginPlay();
}

void ACoopPlayerState::SetHomeBed(ABed* _Bed)
{
	HomeBed = _Bed;
}

void ACoopPlayerState::ClearHomeBedIfCurrent(const ABed* _Bed)
{
	if (HomeBed.Get() == _Bed)
	{
		HomeBed = nullptr;
	}
}

TObjectPtr<UCoopVOIPTalker> ACoopPlayerState::GetVOIPTalker()
{
	return VOIPTalkerComponent;
}

void ACoopPlayerState::SetupVoiceComponent(APlayerCharacter* _Character)
{
	if (!IsValid(_Character)) { return; }


	VOIPTalkerComponent->Settings.ComponentToAttachTo = _Character->GetVoiceLocationComponent();
	VOIPTalkerComponent->Settings.AttenuationSettings = _Character->GetVoiceAttenuationSettings();

	UE_LOG(LogTemp, Warning, TEXT("SetupVoiceComponent - AttachTo: %s, Attenuation: %s"),
		VOIPTalkerComponent->Settings.ComponentToAttachTo ? TEXT("Valid") : TEXT("NULL"),
		VOIPTalkerComponent->Settings.AttenuationSettings ? TEXT("Valid") : TEXT("NULL"));

	UE_LOG(LogTemp, Warning, TEXT("SetupVoiceComponent successsssssssssssss"));

	if (bRegistered)
	{
		UE_LOG(LogTemp, Warning, TEXT("VOIP Talker already registered"));
		return;
	}

	// Registers voice talker component;
	VOIPTalkerComponent->RegisterWithPlayerState(this);
	
	bRegistered = true;
	UE_LOG(LogTemp, Warning, TEXT("VOIP Talker Registered"));
}
