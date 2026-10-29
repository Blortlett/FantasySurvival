#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "Net/UnrealNetwork.h"

UInventoryComponent::UInventoryComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = false;
    InventoryList.OwnerComponent = this;
}

void UInventoryComponent::BeginPlay()
{
    Super::BeginPlay();

    if (GetOwner() && GetOwner()->HasAuthority())
    {
        // Pre-populate empty slots. Each one is marked dirty as it goes in:
        // adding to the array on its own doesn't move the list's replication
        // key, and a list whose key never moves is one the delta serializer
        // decides has nothing to send — every update, forever.
        for (int32 i = 0; i < NumSlots; ++i)
        {
            FInventorySlot& NewSlot = InventoryList.Slots.AddDefaulted_GetRef();
            NewSlot.SlotIndex = i;
            InventoryList.MarkItemDirty(NewSlot);
        }
    }
}

void UInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UInventoryComponent, InventoryList);
    DOREPLIFETIME(UInventoryComponent, NumSlots);
}

void UInventoryComponent::SetNumSlots(int32 _NumSlots)
{
    if (!HasAuthorityCheck(TEXT("SetNumSlots"))) { return; }

    // The slots are built once, in BeginPlay. Changing the count afterwards
    // would leave the array and the number disagreeing, and every bounds check
    // in here reads the number.
    if (InventoryList.Slots.Num() > 0)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("UInventoryComponent::SetNumSlots: %s already has its %d slots built. Spawn the actor ")
            TEXT("deferred and set the count before FinishSpawning."),
            *GetNameSafe(GetOwner()), InventoryList.Slots.Num());
        return;
    }

    NumSlots = FMath::Max(0, _NumSlots);
}

void UInventoryComponent::OnRep_NumSlots()
{
    OnSlotChanged.Broadcast(INDEX_NONE);
}

bool UInventoryComponent::HasAuthorityCheck(const TCHAR* FuncName) const
{
    const bool bAuth = GetOwner() && GetOwner()->HasAuthority();
    if (!bAuth)
    {
        UE_LOG(LogTemp, Warning, TEXT("UInventoryComponent::%s called without authority"), FuncName);
    }
    return bAuth;
}

const FInventorySlot* UInventoryComponent::GetSlot(int32 SlotIndex) const
{
    for (const FInventorySlot& Slot : InventoryList.Slots)
    {
        if (Slot.SlotIndex == SlotIndex) return &Slot;
    }
    return nullptr;
}

bool UInventoryComponent::GetSlotData(int32 SlotIndex, UItemDefinition*& OutItemDef, int32& OutQuantity) const
{
    const FInventorySlot* Slot = GetSlot(SlotIndex);
    if (!Slot)
    {
        OutItemDef = nullptr;
        OutQuantity = 0;
        return false;
    }

    OutItemDef = Slot->ItemDef;
    OutQuantity = Slot->Quantity;
    return true;
}

void UInventoryComponent::BroadcastSlotChanged(int32 SlotIndex)
{
    OnSlotChanged.Broadcast(SlotIndex);
}

bool UInventoryComponent::Server_MoveItem_Validate(int32 FromSlot, int32 ToSlot)
{
    return FromSlot != ToSlot && FromSlot >= 0 && FromSlot < NumSlots && ToSlot >= 0 && ToSlot < NumSlots;
}

void UInventoryComponent::Server_MoveItem_Implementation(int32 FromSlot, int32 ToSlot)
{
    if (!HasAuthorityCheck(TEXT("Server_MoveItem"))) return;

    FInventorySlot* From = InventoryList.FindSlot(FromSlot);
    FInventorySlot* To = InventoryList.FindSlot(ToSlot);
    if (!From || From->IsEmpty() || !To) return;

    ApplySlotMove(*this, *From, *this, *To);
}

bool UInventoryComponent::IsSlotMoveAllowed(const UInventoryComponent& FromComp, const FInventorySlot& From,
                                            const UInventoryComponent& ToComp, const FInventorySlot& To)
{
    if (!ToComp.CanAcceptItemInSlot(To.SlotIndex, From.ItemDef)) { return false; }

    // A swap sends To's item back the other way, so the source slot has to be
    // willing to take it as well. The branches below mirror ApplySlotMove's:
    // an empty destination is a move and a matching one is a merge, and
    // neither of those puts anything into From.
    const bool bWouldSwap = !To.IsEmpty() && To.ItemDef != From.ItemDef;
    if (bWouldSwap && !FromComp.CanAcceptItemInSlot(From.SlotIndex, To.ItemDef)) { return false; }

    return true;
}

bool UInventoryComponent::ApplySlotMove(UInventoryComponent& FromComp, FInventorySlot& From,
                                        UInventoryComponent& ToComp, FInventorySlot& To)
{
    if (!IsSlotMoveAllowed(FromComp, From, ToComp, To)) { return false; }

    if (To.IsEmpty())
    {
        // simple move
        To.ItemDef = From.ItemDef;
        To.Quantity = From.Quantity;
        From.ItemDef = nullptr;
        From.Quantity = 0;
    }
    else if (To.ItemDef == From.ItemDef && From.ItemDef != nullptr)
    {
        // merge stacks, respecting max stack size
        const int32 MaxStack = From.ItemDef->MaxStackSize;
        const int32 SpaceInTo = MaxStack - To.Quantity;
        const int32 MoveAmount = FMath::Min(SpaceInTo, From.Quantity);
        To.Quantity += MoveAmount;
        From.Quantity -= MoveAmount;
        if (From.Quantity <= 0) From.ItemDef = nullptr;
    }
    else
    {
        // swap
        Swap(From.ItemDef, To.ItemDef);
        Swap(From.Quantity, To.Quantity);
    }

    FromComp.InventoryList.MarkItemDirty(From);
    ToComp.InventoryList.MarkItemDirty(To);

    // Broadcast slot changed events
    FromComp.BroadcastSlotChanged(From.SlotIndex);
    ToComp.BroadcastSlotChanged(To.SlotIndex);

    return true;
}

bool UInventoryComponent::Server_TransferItem_Validate(UInventoryComponent* SourceInventory, int32 FromSlot, int32 ToSlot)
{
    // Only structurally impossible requests are rejected here — a false return
    // disconnects the client. Whether the transfer is *permitted* is decided in
    // the implementation, which can just ignore it instead.
    return SourceInventory != nullptr && FromSlot >= 0 && ToSlot >= 0 && ToSlot < NumSlots;
}

void UInventoryComponent::Server_TransferItem_Implementation(UInventoryComponent* SourceInventory, int32 FromSlot, int32 ToSlot)
{
    if (!HasAuthorityCheck(TEXT("Server_TransferItem"))) return;
    if (!IsValid(SourceInventory)) return;

    // Both ends the same component is a plain move within one inventory
    if (SourceInventory == this)
    {
        Server_MoveItem_Implementation(FromSlot, ToSlot);
        return;
    }

    if (!CanTransferFrom(SourceInventory)) return;

    FInventorySlot* From = SourceInventory->InventoryList.FindSlot(FromSlot);
    FInventorySlot* To = InventoryList.FindSlot(ToSlot);
    if (!From || From->IsEmpty() || !To) return;

    ApplySlotMove(*SourceInventory, *From, *this, *To);
}

bool UInventoryComponent::Server_TransferItemTo_Validate(UInventoryComponent* DestInventory, int32 FromSlot, int32 ToSlot)
{
    // FromSlot is ours so it can be bounds-checked here. ToSlot belongs to the
    // destination, whose slot count we don't know, so it's only checked for
    // sign — FindSlot rejects the rest without disconnecting anyone.
    return DestInventory != nullptr && FromSlot >= 0 && FromSlot < NumSlots && ToSlot >= 0;
}

void UInventoryComponent::Server_TransferItemTo_Implementation(UInventoryComponent* DestInventory, int32 FromSlot, int32 ToSlot)
{
    if (!HasAuthorityCheck(TEXT("Server_TransferItemTo"))) return;
    if (!IsValid(DestInventory)) return;

    // Both ends the same component is a plain move within one inventory
    if (DestInventory == this)
    {
        Server_MoveItem_Implementation(FromSlot, ToSlot);
        return;
    }

    // Asked of the destination, so a container decides for itself what it will
    // take — the same question Server_TransferItem asks, from the other side
    if (!DestInventory->CanTransferFrom(this)) return;

    FInventorySlot* From = InventoryList.FindSlot(FromSlot);
    FInventorySlot* To = DestInventory->InventoryList.FindSlot(ToSlot);
    if (!From || From->IsEmpty() || !To) return;

    ApplySlotMove(*this, *From, *DestInventory, *To);
}

bool UInventoryComponent::CanTransferFrom(const UInventoryComponent* SourceInventory) const
{
    if (!IsValid(SourceInventory)) { return false; }

    // Both inventories on the same actor covers the player's own backpack and
    // hotbar
    if (SourceInventory->GetOwner() == GetOwner()) { return true; }

    // Otherwise the source decides for itself whether our owner may reach in —
    // a chest they have open and are standing next to
    return SourceInventory->CanBeAccessedBy(GetOwner());
}

bool UInventoryComponent::CanBeAccessedBy(const AActor* _Requester) const
{
    return false;
}

bool UInventoryComponent::CanAcceptItemInSlot(int32 SlotIndex, const UItemDefinition* ItemDef) const
{
    return true;
}

bool UInventoryComponent::AddItem(UItemDefinition* ItemDef, int32 Quantity, int32& OutRemainder, EStackFill _Fill)
{
    if (!HasAuthorityCheck(TEXT("AddItem")) || !ItemDef) { OutRemainder = Quantity; return false; }

    OutRemainder = Quantity;

    // Pass 1: fill existing partial stacks of the same item
    for (FInventorySlot& Slot : InventoryList.Slots)
    {
        if (OutRemainder <= 0 || _Fill == EStackFill::EmptyOnly) break;
        if (!CanAcceptItemInSlot(Slot.SlotIndex, ItemDef)) continue;
        if (Slot.ItemDef == ItemDef && Slot.Quantity < ItemDef->MaxStackSize)
        {
            const int32 Space = ItemDef->MaxStackSize - Slot.Quantity;
            const int32 Add = FMath::Min(Space, OutRemainder);
            Slot.Quantity += Add;
            OutRemainder -= Add;
            InventoryList.MarkItemDirty(Slot);
            BroadcastSlotChanged(Slot.SlotIndex);
        }
    }

    // Pass 2: fill empty slots
    for (FInventorySlot& Slot : InventoryList.Slots)
    {
        if (OutRemainder <= 0 || _Fill == EStackFill::TopUpOnly) break;
        if (!CanAcceptItemInSlot(Slot.SlotIndex, ItemDef)) continue;
        if (Slot.IsEmpty())
        {
            const int32 Add = FMath::Min(ItemDef->MaxStackSize, OutRemainder);
            Slot.ItemDef = ItemDef;
            Slot.Quantity = Add;
            OutRemainder -= Add;
            InventoryList.MarkItemDirty(Slot);
            BroadcastSlotChanged(Slot.SlotIndex);
        }
    }

    return OutRemainder < Quantity; // true if we added at least something
}

int32 UInventoryComponent::AddItemToSlot(int32 SlotIndex, UItemDefinition* ItemDef, int32 Quantity)
{
    if (!HasAuthorityCheck(TEXT("AddItemToSlot")) || !ItemDef || Quantity <= 0) { return 0; }

    FInventorySlot* Slot = InventoryList.FindSlot(SlotIndex);
    if (!Slot) { return 0; }

    // One named slot rather than "wherever it fits", so a slot already holding
    // something else is a refusal rather than a reason to look elsewhere
    if (!Slot->IsEmpty() && Slot->ItemDef != ItemDef) { return 0; }

    // Read before anything is written — assigning ItemDef below changes what
    // IsEmpty reports
    const int32 Existing = Slot->IsEmpty() ? 0 : Slot->Quantity;

    const int32 Add = FMath::Min(ItemDef->MaxStackSize - Existing, Quantity);
    if (Add <= 0) { return 0; }

    Slot->ItemDef = ItemDef;
    Slot->Quantity = Existing + Add;

    InventoryList.MarkItemDirty(*Slot);
    BroadcastSlotChanged(SlotIndex);

    return Add;
}

int32 UInventoryComponent::GetItemCount(const UItemDefinition* ItemDef) const
{
    if (!ItemDef) { return 0; }

    int32 Count = 0;

    for (const FInventorySlot& Slot : InventoryList.Slots)
    {
        if (Slot.ItemDef == ItemDef)
        {
            Count += Slot.Quantity;
        }
    }

    return Count;
}

bool UInventoryComponent::IsEmpty() const
{
    for (const FInventorySlot& Slot : InventoryList.Slots)
    {
        if (!Slot.IsEmpty()) { return false; }
    }

    return true;
}

bool UInventoryComponent::MoveSlotInto(int32 FromSlot, UInventoryComponent& Dest, EStackFill _Fill)
{
    if (!HasAuthorityCheck(TEXT("MoveSlotInto"))) return false;
    if (&Dest == this) return false;
    if (!Dest.CanTransferFrom(this)) return false;

    FInventorySlot* From = InventoryList.FindSlot(FromSlot);
    if (!From || From->IsEmpty()) return false;

    const int32 MaxStack = FMath::Max(1, From->ItemDef->MaxStackSize);
    bool bMovedAny = false;

    // Two passes over the destination: partial stacks of the same item, then
    // empty slots. ApplySlotMove only ever merges or moves here, because both
    // passes skip slots holding anything else.
    const int32 FirstPass = _Fill == EStackFill::EmptyOnly ? 1 : 0;
    const int32 EndPass   = _Fill == EStackFill::TopUpOnly ? 1 : 2;

    for (int32 Pass = FirstPass; Pass < EndPass && !From->IsEmpty(); ++Pass)
    {
        const bool bMerging = Pass == 0;

        for (FInventorySlot& To : Dest.InventoryList.Slots)
        {
            if (From->IsEmpty()) break;

            const bool bCandidate = bMerging
                ? (To.ItemDef == From->ItemDef && To.Quantity < MaxStack)
                : To.IsEmpty();

            if (!bCandidate) continue;

            bMovedAny |= ApplySlotMove(*this, *From, Dest, To);
        }
    }

    return bMovedAny;
}

bool UInventoryComponent::RemoveItem(int32 SlotIndex, int32 Quantity)
{
    if (!HasAuthorityCheck(TEXT("RemoveItem"))) return false;

    FInventorySlot* Slot = InventoryList.FindSlot(SlotIndex);
    if (!Slot || Slot->IsEmpty() || Slot->Quantity < Quantity) return false;

    Slot->Quantity -= Quantity;
    if (Slot->Quantity <= 0) Slot->ItemDef = nullptr;

    InventoryList.MarkItemDirty(*Slot);
    BroadcastSlotChanged(SlotIndex);
    return true;
}

bool UInventoryComponent::ConsumeItem(UItemDefinition* ItemDef, int32 Quantity)
{
    if (!HasAuthorityCheck(TEXT("ConsumeItem"))) return false;

    if (!ItemDef || Quantity <= 0) return false;

    // Counted before anything is taken, so a player who cannot afford the
    // quantity keeps every one of the items they do have
    if (GetItemCount(ItemDef) < Quantity) return false;

    // Slot positions are collected up front. RemoveItem clears a slot's ItemDef
    // as that slot empties and broadcasts the change to anything listening, so
    // walking the live array while removing from it would be reading a list
    // being rewritten underneath.
    TArray<int32> MatchingSlots;

    for (const FInventorySlot& Slot : InventoryList.Slots)
    {
        if (Slot.ItemDef == ItemDef && Slot.Quantity > 0)
        {
            MatchingSlots.Add(Slot.SlotIndex);
        }
    }

    int32 Remaining = Quantity;

    for (const int32 SlotIndex : MatchingSlots)
    {
        if (Remaining <= 0) break;

        const FInventorySlot* Slot = GetSlot(SlotIndex);
        if (!Slot || Slot->ItemDef != ItemDef) continue;

        const int32 TakeFromSlot = FMath::Min(Remaining, Slot->Quantity);

        if (RemoveItem(SlotIndex, TakeFromSlot))
        {
            Remaining -= TakeFromSlot;
        }
    }

    return Remaining <= 0;
}