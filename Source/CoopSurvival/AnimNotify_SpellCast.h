// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"

#include "AnimNotify_SpellCast.generated.h"

/**
 * The frame a spell leaves the hands.
 *
 * Place one on the wind-up in a weapon's cast montages, at the point the
 * gesture finishes, and a delivery with bCastOnAnimNotify set goes off from
 * there instead of from the press. Without it that delivery never casts, and
 * with it a shield arrives as the arms finish raising it rather than before
 * they have started.
 *
 * Only the delivery waiting for it is affected. A wind-up thrown by the release
 * and a bolt thrown by the press both ignore this, so one already carrying it
 * costs nothing.
 */
UCLASS(meta = (DisplayName = "Spell Cast"))
class COOPSURVIVAL_API UAnimNotify_SpellCast : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* _MeshComponent, UAnimSequenceBase* _Animation,
		const FAnimNotifyEventReference& _EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
