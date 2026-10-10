// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopPlayerState.h"
#include "Bed.h"
#include "BuildingSubsystem.h"
#include "PlayerCharacter.h"
#include "WardStone.h"

#include "Net/UnrealNetwork.h"

ACoopPlayerState::ACoopPlayerState()
{
	VOIPTalkerComponent = CreateDefaultSubobject<UCoopVOIPTalker>(TEXT("VOIP Talker Component"));
}

void ACoopPlayerState::BeginPlay()
{
	Super::BeginPlay();
}

void ACoopPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ACoopPlayerState, AuthorizedWardStones, COND_OwnerOnly);
}

bool ACoopPlayerState::IsAuthorizedOnWardStone(const AWardStone* _Stone) const
{
	return _Stone != nullptr && AuthorizedWardStones.Contains(_Stone);
}

void ACoopPlayerState::AddAuthorizedWardStone(AWardStone* _Stone)
{
	if (!HasAuthority() || !IsValid(_Stone)) { return; }

	AuthorizedWardStones.AddUnique(_Stone);
}

void ACoopPlayerState::RemoveAuthorizedWardStone(AWardStone* _Stone)
{
	if (!HasAuthority()) { return; }

	// Stones that have since been destroyed are dropped along with it
	AuthorizedWardStones.RemoveAll([_Stone](const TObjectPtr<AWardStone>& Stone)
	{
		return Stone == _Stone || !IsValid(Stone);
	});
}

void ACoopPlayerState::OnSetUniqueId()
{
	Super::OnSetUniqueId();

	if (!HasAuthority()) { return; }

	const UWorld* World = GetWorld();
	const UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return; }

	for (AWardStone* Stone : Subsystem->GetWardStones())
	{
		Stone->SyncAuthorizationTo(this);
	}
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
