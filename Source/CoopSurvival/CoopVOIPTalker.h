// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Net/VoiceConfig.h"
#include "CoopVOIPTalker.generated.h"

/**
 * 
 */
UCLASS()
class COOPSURVIVAL_API UCoopVOIPTalker : public UVOIPTalker
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;

	virtual void OnTalkingBegin(UAudioComponent* AudioComponent) override;
	virtual void OnTalkingEnd() override;
};
