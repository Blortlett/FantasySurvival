// Fill out your copyright notice in the Description page of Project Settings.


#include "LootContainer.h"
#include "ContainerInventoryComponent.h"
#include "ItemDefinition.h"
#include "LootTable.h"
#include "ResourceRespawnSubsystem.h"

#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ALootContainer::ALootContainer(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
}

void ALootContainer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(ALootContainer, bEmptied);
}

void ALootContainer::BeginPlay()
{
    Super::BeginPlay();

    // The server watches its own slots. OnSlotChanged fires there on every
    // mutation, so taking the last item out is heard without anything having to
    // poll the chest or tell it.
    if (HasAuthority() && IsValid(Inventory))
    {
        Inventory->OnSlotChanged.AddDynamic(this, &ALootContainer::HandleSlotChanged);
    }
}

void ALootContainer::OnBeforeOpened(AActor* _Instigator)
{
    SpawnLoot();

    // A table that rolls nothing leaves a stocked chest with nothing in it and
    // no slot change to hear, so the check is made here as well. Without it that
    // chest sits there empty for the rest of the session instead of cycling.
    CheckEmptied();
}

void ALootContainer::HandleSlotChanged(int32 _SlotIndex)
{
    CheckEmptied();
}

void ALootContainer::CheckEmptied()
{
    if (!HasAuthority() || bEmptied) { return; }

    // A crate the players stock themselves is meant to sit there empty. It is
    // also empty before it is ever opened, which is the other reason the stocked
    // check matters: a chest nobody has touched has not been looted.
    if (!bHideWhenEmptied || !bLootSpawned) { return; }

    if (!IsValid(Inventory) || !Inventory->IsEmpty()) { return; }

    bEmptied = true;

    // The server gets no OnRep of its own
    ApplyEmptiedState();

    const UWorld* World = GetWorld();
    ViewerWaitDeadline = (IsValid(World) ? World->GetTimeSeconds() : 0.0) + DespawnDelay + MaxViewerWaitSeconds;

    // Never destroyed from here. This is running inside the inventory's
    // OnSlotChanged broadcast, and the panel that took the item is another
    // listener on the same delegate — tearing the actor down mid-broadcast would
    // make the last item's arrival depend on which handler was bound first.
    if (DespawnDelay > 0.0f)
    {
        GetWorldTimerManager().SetTimer(DespawnTimer, this, &ALootContainer::FinishDespawn,
            DespawnDelay, /*bLoop=*/ false);
    }
    else
    {
        GetWorldTimerManager().SetTimerForNextTick(this, &ALootContainer::FinishDespawn);
    }
}

void ALootContainer::OnRep_Emptied()
{
    // Only ever set, never cleared — a chest that comes back is a new actor,
    // not this one turned back on
    if (bEmptied)
    {
        ApplyEmptiedState();
    }
}

void ALootContainer::ApplyEmptiedState()
{
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);

    BP_OnEmptied();
}

void ALootContainer::FinishDespawn()
{
    if (!HasAuthority()) { return; }

    const UWorld* World = GetWorld();
    const double Now = IsValid(World) ? World->GetTimeSeconds() : 0.0;

    // Held alive, hidden, while the player who emptied it still has the panel up,
    // because destroying the actor out from under a panel leaves that panel
    // painting slots whose component has gone.
    //
    // Asked again on a timer rather than hooked onto CloseFor the way ALootBag
    // does it. A bag is destroyed outright and has its Lifetime as a backstop; a
    // chest has to reach the respawn queue, and a viewer who disconnects or dies
    // is dropped by their weak pointer going stale rather than by any CloseFor
    // this could hang off. Polling is the one path that covers all four ways a
    // panel stops being open, and the deadline stops a client that never closes
    // it from keeping the chest out of the queue for good.
    if (IsValid(Inventory) && Inventory->HasViewers() && Now < ViewerWaitDeadline)
    {
        GetWorldTimerManager().SetTimer(DespawnTimer, this, &ALootContainer::FinishDespawn,
            ViewerRecheckDelay, /*bLoop=*/ false);
        return;
    }

    if (UWorld* MutableWorld = GetWorld())
    {
        if (UResourceRespawnSubsystem* Respawns = MutableWorld->GetSubsystem<UResourceRespawnSubsystem>())
        {
            // The same queue the resource nodes use: one heap, one timer, the
            // same jitter, and the same refusal to put something back where a
            // player is standing or somebody has built
            Respawns->ScheduleActorRespawn(GetClass(), GetActorTransform(), RespawnDelay);
        }
    }

    Destroy();
}

void ALootContainer::SpawnLoot()
{
    if (bLootSpawned) { return; }

    // Marked before the roll rather than after, so a table that happens to
    // produce nothing still counts as stocked and the chest doesn't re-roll
    // every time somebody opens it
    bLootSpawned = true;

    if (!IsValid(LootTable) || !IsValid(Inventory)) { return; }

    TArray<FLootRollResult> RolledLoot;
    LootTable->RollLoot(RolledLoot);

    for (const FLootRollResult& Result : RolledLoot)
    {
        if (!IsValid(Result.ItemDef) || Result.Quantity <= 0) { continue; }

        // AddItem splits the roll across slots and respects MaxStackSize, so a
        // quantity larger than one stack still lands correctly
        int32 Remainder = 0;
        Inventory->AddItem(Result.ItemDef, Result.Quantity, Remainder);

        if (Remainder > 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("%s: loot roll dropped %d x %s — the chest has no room left"),
                *GetName(), Remainder, *Result.ItemDef->GetName());
        }
    }
}
