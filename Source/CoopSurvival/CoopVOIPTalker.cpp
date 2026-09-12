// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopVOIPTalker.h"

void UCoopVOIPTalker::BeginPlay()
{
	Super::BeginPlay();

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green, TEXT("VOIP: Begin Play"));
	}
}

void UCoopVOIPTalker::OnTalkingBegin(UAudioComponent* AudioComponent)
{
	Super::OnTalkingBegin(AudioComponent);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green, TEXT("VOIP: Talking Began"));
	}
	UE_LOG(LogTemp, Warning, TEXT("VOIP: Talking Began"));
}

void UCoopVOIPTalker::OnTalkingEnd()
{
	Super::OnTalkingEnd();

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red, TEXT("VOIP: Talking Ended"));
	}
	UE_LOG(LogTemp, Warning, TEXT("VOIP: Talking Ended"));
}
