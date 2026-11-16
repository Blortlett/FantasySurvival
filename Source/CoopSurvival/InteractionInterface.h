// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "InteractionInterface.generated.h"

/**
 * 
 */

UINTERFACE(MinimalAPI, Blueprintable)
class UInteractionInterface : public UInterface
{
	GENERATED_BODY()

};

class COOPSURVIVAL_API IInteractionInterface
{
	GENERATED_BODY()

public:
	// Gets overridden in BP or C++
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interface")
	void OnInteract(AActor* _Instigator);

	// The text under the crosshair while the player looks at this. Empty means
	// the crosshair widget's own default ("'E' To Interact"). Asked every frame
	// on the local client, so keep it cheap.
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interface")
	FText GetInteractPrompt() const;
	virtual FText GetInteractPrompt_Implementation() const { return FText::GetEmpty(); }

};