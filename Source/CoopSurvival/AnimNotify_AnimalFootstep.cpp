// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimNotify_AnimalFootstep.h"

#include "AnimalCharacter.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

UAnimNotify_AnimalFootstep::UAnimNotify_AnimalFootstep()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(140, 100, 60);
#endif
}

void UAnimNotify_AnimalFootstep::Notify(USkeletalMeshComponent* _MeshComponent, UAnimSequenceBase* _Animation,
	const FAnimNotifyEventReference& _EventReference)
{
	Super::Notify(_MeshComponent, _Animation, _EventReference);

	if (!IsValid(_MeshComponent)) { return; }

	UWorld* World = _MeshComponent->GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) { return; }

	USoundBase* ToPlay = Sound;
	if (!IsValid(ToPlay))
	{
		// Null in the animation editor's preview, which is fine: there the
		// notify's own Sound is the only thing to play
		if (const AAnimalCharacter* Animal = Cast<AAnimalCharacter>(_MeshComponent->GetOwner()))
		{
			ToPlay = Animal->FootstepSound;
		}
	}
	if (!IsValid(ToPlay)) { return; }

	const FVector Location = (!FootBone.IsNone() && _MeshComponent->DoesSocketExist(FootBone))
		? _MeshComponent->GetSocketLocation(FootBone)
		: _MeshComponent->GetComponentLocation();

	// The sound's attenuation culls it before a voice is made when the listener
	// is out of range, so distant animals cost next to nothing here
	UGameplayStatics::PlaySoundAtLocation(World, ToPlay, Location, VolumeMultiplier);
}

FString UAnimNotify_AnimalFootstep::GetNotifyName_Implementation() const
{
	return FootBone.IsNone()
		? FString(TEXT("Animal Footstep"))
		: FString::Printf(TEXT("Footstep %s"), *FootBone.ToString());
}
