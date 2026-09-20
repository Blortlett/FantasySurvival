// Fill out your copyright notice in the Description page of Project Settings.


#include "LootBag.h"
#include "ContainerInventoryComponent.h"
#include "InventoryTypes.h"
#include "ItemDefinition.h"

ALootBag::ALootBag(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // Both halves are sized by PrepareForContents before the slots are built,
    // so what is set here only matters for a bag dropped into a level by hand
    if (IsValid(Inventory))
    {
        Inventory->bAcceptsDeposits = false;
    }

    HotbarInventory = CreateDefaultSubobject<UContainerInventoryComponent>(TEXT("HotbarInventory"));
    HotbarInventory->bAcceptsDeposits = false;
}

void ALootBag::BeginPlay()
{
    Super::BeginPlay();

    if (!HasAuthority()) { return; }

    // The slots are the only thing that empties a bag, so the bag watches them
    // rather than polling
    for (UContainerInventoryComponent* BagInventory : GetInventories())
    {
        BagInventory->OnSlotChanged.AddUniqueDynamic(this, &ALootBag::HandleSlotChanged);
    }

    // Server side only, so the bag goes when the server says it does and the
    // destruction replicates down. Zero is the engine's "never expire", which
    // is what Lifetime means at zero too.
    SetLifeSpan(Lifetime);
}

TArray<UContainerInventoryComponent*> ALootBag::GetInventories() const
{
    TArray<UContainerInventoryComponent*> Inventories = Super::GetInventories();

    if (IsValid(HotbarInventory)) { Inventories.Add(HotbarInventory); }

    return Inventories;
}

void ALootBag::PrepareForContents(int32 _BackpackSlots, int32 _HotbarSlots)
{
    if (IsValid(Inventory)) { Inventory->SetNumSlots(_BackpackSlots); }
    if (IsValid(HotbarInventory)) { HotbarInventory->SetNumSlots(_HotbarSlots); }
}

void ALootBag::TakeContentsFrom(UInventoryComponent* _Backpack, UInventoryComponent* _Hotbar)
{
    if (!HasAuthority()) { return; }

    MoveContents(_Backpack, Inventory);
    MoveContents(_Hotbar, HotbarInventory);
}

void ALootBag::MoveContents(UInventoryComponent* _From, UInventoryComponent* _To)
{
    if (!IsValid(_From) || !IsValid(_To)) { return; }

    // Slot for slot rather than "wherever it fits". A player walking back to
    // their body finds their axe where their axe was.
    for (int32 SlotIndex = 0; SlotIndex < _From->GetNumSlots(); ++SlotIndex)
    {
        const FInventorySlot* Slot = _From->GetSlot(SlotIndex);
        if (!Slot || Slot->IsEmpty()) { continue; }

        // Read before anything moves — RemoveItem clears the slot in place
        UItemDefinition* ItemDef = Slot->ItemDef;
        const int32 Quantity = Slot->Quantity;

        int32 Moved = _To->AddItemToSlot(SlotIndex, ItemDef, Quantity);

        // The bag was built to the same size as the thing it is emptying, so
        // the matching slot is free and the whole stack has already landed. A
        // bag sized down in its Blueprint is the only way there is anything
        // left, and it goes wherever there is room rather than staying on a
        // body that is about to stand up again carrying it.
        if (Moved < Quantity)
        {
            int32 Remainder = 0;
            _To->AddItem(ItemDef, Quantity - Moved, Remainder);
            Moved = Quantity - Remainder;
        }

        if (Moved > 0)
        {
            _From->RemoveItem(SlotIndex, Moved);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("%s: no room for %d x %s — it stays on the body"),
                *GetNameSafe(_To->GetOwner()), Quantity, *GetNameSafe(ItemDef));
        }
    }
}

void ALootBag::OnBeforeOpened(AActor* _Instigator)
{
    // Somebody is working on this bag, so it is not the untouched one Lifetime
    // is about
    SetLifeSpan(Lifetime);
}

void ALootBag::CloseFor(AActor* _Viewer)
{
    Super::CloseFor(_Viewer);

    // A bag emptied while it was open stayed for the looter's sake. They have
    // closed it now, so there is nothing left holding it here.
    DestroyIfSpent();
}

void ALootBag::HandleSlotChanged(int32 _SlotIndex)
{
    DestroyIfSpent();
}

bool ALootBag::IsEmpty() const
{
    for (const UContainerInventoryComponent* BagInventory : GetInventories())
    {
        if (!BagInventory->IsEmpty()) { return false; }
    }

    return true;
}

void ALootBag::DestroyIfSpent()
{
    if (!HasAuthority()) { return; }
    if (!IsEmpty()) { return; }

    // Emptying a bag is what somebody standing over it came to do, and their
    // panel is still up. It goes when they close it, which is the other place
    // this is asked.
    for (const UContainerInventoryComponent* BagInventory : GetInventories())
    {
        if (BagInventory->HasViewers()) { return; }
    }

    // On the next tick rather than now: this runs inside an inventory's own
    // slot-changed broadcast, and tearing the actor down from under the list
    // being walked would make the rest of that move depend on who was bound
    // first.
    GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        Destroy();
    }));
}
