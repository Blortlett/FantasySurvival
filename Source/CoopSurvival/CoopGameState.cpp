// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopGameState.h"

#include "QuestComponent.h"

ACoopGameState::ACoopGameState()
{
    PrimaryActorTick.bCanEverTick = false;

    // Part of the actor rather than something spawned, so it exists on every
    // machine with no spawning logic behind it
    QuestComponent = CreateDefaultSubobject<UQuestComponent>(TEXT("QuestComponent"));
}
