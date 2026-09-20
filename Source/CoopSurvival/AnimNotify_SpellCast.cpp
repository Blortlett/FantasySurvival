// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimNotify_SpellCast.h"

#include "PlayerCharacter.h"

#include "Components/SkeletalMeshComponent.h"

void UAnimNotify_SpellCast::Notify(USkeletalMeshComponent* _MeshComponent, UAnimSequenceBase* _Animation,
	const FAnimNotifyEventReference& _EventReference)
{
	Super::Notify(_MeshComponent, _Animation, _EventReference);

	if (!IsValid(_MeshComponent)) { return; }

	// The arms hang off the camera and the body off the capsule, so either mesh
	// leads back to the same pawn. Scrubbing the montage in the editor lands
	// here too, where the owner is a preview actor and the cast comes back null.
	if (APlayerCharacter* Character = Cast<APlayerCharacter>(_MeshComponent->GetOwner()))
	{
		Character->PerformSpellCast();
	}
}

FString UAnimNotify_SpellCast::GetNotifyName_Implementation() const
{
	return TEXT("Spell Cast");
}
