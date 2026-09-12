// Fill out your copyright notice in the Description page of Project Settings.


#include "SharedCrate.h"
#include "ContainerInventoryComponent.h"

ASharedCrate::ASharedCrate(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // Storage, so it stays put once the players have emptied it
    bHideWhenEmptied = false;

    // Already built by the parent constructor, which runs first
    if (IsValid(Inventory))
    {
        Inventory->bAcceptsDeposits = true;
    }
}
