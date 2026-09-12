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

};