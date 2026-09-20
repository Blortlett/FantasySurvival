// Fill out your copyright notice in the Description page of Project Settings.


#include "LootBagWidget.h"
#include "ContainerInventoryComponent.h"
#include "LootBag.h"

void ULootBagWidget::SetContainerActor(AActor* _Container)
{
    Super::SetContainerActor(_Container);

    if (!IsValid(HotbarPanel)) { return; }

    const ALootBag* Bag = Cast<ALootBag>(_Container);

    // Null on close, and on anything that isn't a bag — dropped rather than
    // left pointing at a container that has been looted or destroyed since,
    // the same way the controller drops the inherited half
    HotbarPanel->SetInventorySource(IsValid(Bag) ? Bag->GetHotbarInventory() : nullptr);
}
