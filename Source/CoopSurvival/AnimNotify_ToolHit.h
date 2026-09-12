// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"

#include "AnimNotify_ToolHit.generated.h"

/**
 * The frame a swing connects.
 *
 * Place one on a tool's action montage at the point the head reaches what it's
 * aimed at, and the trace runs from there instead of from the click. Without
 * it the tree loses health before the axe has visibly moved.
 *
 * Both halves of an item's montage pair want one — the arms montage is what
 * the owner's own swing runs on, and the body montage is what everyone else
 * sees. APlayerCharacter::PerformToolHit throws away everything but the
 * swinger's copy, so having it fire on all of them costs nothing.
 */
UCLASS(meta = (DisplayName = "Tool Hit"))
class COOPSURVIVAL_API UAnimNotify_ToolHit : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* _MeshComponent, UAnimSequenceBase* _Animation,
		const FAnimNotifyEventReference& _EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
