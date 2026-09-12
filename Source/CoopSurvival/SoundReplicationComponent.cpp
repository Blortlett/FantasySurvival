// Fill out your copyright notice in the Description page of Project Settings.


#include "SoundReplicationComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"


// Sets default values for this component's properties
USoundReplicationComponent::USoundReplicationComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// Component RPCs are dropped unless the component itself replicates
	SetIsReplicatedByDefault(true);
}


// Called when the game starts
void USoundReplicationComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


// Called every frame
void USoundReplicationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

void USoundReplicationComponent::PlaySoundAtLocation(USoundBase* _Sound, FVector _Location)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !IsValid(_Sound)) { return; }

	if (Owner->HasAuthority())
	{
		// Already where the multicast is sent from, and that multicast plays
		// here too — a local play now would be heard twice
		MulticastPlaySoundAtLocation(_Sound, _Location);
		return;
	}

	// Played ahead of the round trip so the player who caused the sound hears
	// it without waiting on the server
	UGameplayStatics::PlaySoundAtLocation(Owner, _Sound, _Location);

	ServerPlaySoundAtLocation(_Sound, _Location);
}

void USoundReplicationComponent::ServerPlaySoundAtLocation_Implementation(USoundBase* _Sound, FVector _Location)
{
	MulticastPlaySoundAtLocation(_Sound, _Location);
}

void USoundReplicationComponent::MulticastPlaySoundAtLocation_Implementation(USoundBase* _Sound, FVector _Location)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !IsValid(_Sound)) { return; }

	// Skipped on the client that asked for the sound, which played it locally
	// already. Owners that aren't pawns — containers, doors — have no such
	// client and play everywhere.
	const APawn* OwnerPawn = Cast<APawn>(Owner);
	if (OwnerPawn && OwnerPawn->IsLocallyControlled() && !OwnerPawn->HasAuthority()) { return; }

	UGameplayStatics::PlaySoundAtLocation(Owner, _Sound, _Location);
}

