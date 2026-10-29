#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InventoryTypes.h"
#include "InventoryComponent.generated.h"

class UItemDefinition;

// Fired whenever a single slot's contents change, on the server and on
// every client that receives the replicated change. Dynamic so Blueprint
// widgets can bind to it too.
//
// A SlotIndex of INDEX_NONE means the slots themselves changed rather than what
// is in one of them — the inventory was resized, and anything painting it has
// to lay itself out again rather than repaint a single slot.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInventorySlotChanged, int32, SlotIndex);

// Which of AddItem's and MoveSlotInto's two passes to run. Both is the normal
// call. The single passes let a caller filling more than one inventory top up
// stacks in all of them before starting a new stack in any.
enum class EStackFill : uint8
{
    Both,
    TopUpOnly,
    EmptyOnly
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInventoryComponent();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;

    // Replicated, because an inventory does not have to be the size its class
    // says: a loot bag is built to fit whatever the player it came off was
    // carrying, and a client laying that panel out needs the same number the
    // server filled. See SetNumSlots.
    UPROPERTY(EditDefaultsOnly, ReplicatedUsing = OnRep_NumSlots, Category = "Inventory")
    int32 NumSlots = 24;

    // Server only, and only before the owning actor has finished spawning —
    // the slots themselves are built in BeginPlay, and there is no resizing an
    // inventory once they exist. Spawn the actor deferred, call this, then
    // FinishSpawning.
    void SetNumSlots(int32 _NumSlots);

    // Client-callable RPC server-authoritative inventory
    UFUNCTION(Server, Reliable, WithValidation)
    void Server_MoveItem(int32 FromSlot, int32 ToSlot);

    // Moves a slot in from a different inventory — backpack to hotbar, or a
    // container to either. Called on the DESTINATION component, so ToSlot is
    // always one of ours and the RPC is routed by an actor the client owns.
    // Passing our own component here is the same thing as Server_MoveItem.
    UFUNCTION(Server, Reliable, WithValidation)
    void Server_TransferItem(UInventoryComponent* SourceInventory, int32 FromSlot, int32 ToSlot);

    // The same move in the other direction — out of us and into DestInventory.
    // Called on the SOURCE component, for when the destination is something the
    // client doesn't own and so can't route an RPC through: putting an item
    // into a crate is this, taking one out is Server_TransferItem.
    // Whether the destination accepts the item is its own decision, made in its
    // CanTransferFrom.
    UFUNCTION(Server, Reliable, WithValidation)
    void Server_TransferItemTo(UInventoryComponent* DestInventory, int32 FromSlot, int32 ToSlot);

    // Whether items are allowed to move out of SourceInventory and into this
    // one. Checked on the server, since the request arrives from a client that
    // could name any component it likes.
    virtual bool CanTransferFrom(const UInventoryComponent* SourceInventory) const;

    // Whether an actor that doesn't own this inventory may still reach into it.
    // A player's backpack and hotbar say no — the only way into one is through
    // the actor holding it. A container hands out access to whoever has it open
    // and is standing close enough; see UContainerInventoryComponent.
    virtual bool CanBeAccessedBy(const AActor* _Requester) const;

    // Whether ItemDef may come to rest in SlotIndex. Every inventory here takes
    // anything anywhere; a station whose slots each have a job says otherwise.
    // Answered on the server, since the answer decides whether a client's
    // transfer request is obeyed.
    virtual bool CanAcceptItemInSlot(int32 SlotIndex, const UItemDefinition* ItemDef) const;

    // Server only add / remove items.
    //
    // AddItem is the mechanical "put these items in this container" — loot
    // rolls, machine output, the starting kit, every drag the UI makes. It
    // never puts a pickup notification on anyone's screen. Handing an item to a
    // player is APlayerCharacter::StowItem, which picks between the backpack
    // and hotbar and can announce it.
    //
    // Tops up partial stacks of the item first, then fills empty slots; _Fill
    // runs just one of those.
    bool AddItem(UItemDefinition* ItemDef, int32 Quantity, int32& OutRemainder, EStackFill _Fill = EStackFill::Both);
    bool RemoveItem(int32 SlotIndex, int32 Quantity);

    // Server only. Spends Quantity of ItemDef from wherever it is, taking from
    // one slot until it is empty and moving to the next.
    //
    // RemoveItem works on a single named slot, which is the wrong shape for a
    // cost: a player holding three runes across two stacks can afford a cast
    // that no one slot can pay for. This is the whole-inventory version of it.
    //
    // All or nothing. A player who cannot afford the quantity loses none of it
    // and the call returns false, so a caller that spends before acting cannot
    // charge for something it then fails to do.
    bool ConsumeItem(UItemDefinition* ItemDef, int32 Quantity);

    // How many of ItemDef this inventory holds, counted across every slot.
    // Safe to call on clients — it reads the replicated slots.
    UFUNCTION(BlueprintPure, Category = "Inventory")
    int32 GetItemCount(const UItemDefinition* ItemDef) const;

    // Whether every slot is empty. Reads the replicated slots, so a client's
    // answer is whatever has reached it — on the server it is the truth.
    UFUNCTION(BlueprintPure, Category = "Inventory")
    bool IsEmpty() const;

    // Server only. Places items in one named slot, ignoring that slot's accept
    // rules — how a machine writes its own output, which the players it's
    // shown to are not allowed to put anything into. Returns how many landed,
    // which is zero if the slot holds something else or is already full.
    int32 AddItemToSlot(int32 SlotIndex, UItemDefinition* ItemDef, int32 Quantity);

    // Server only. Moves FromSlot's stack into Dest without the caller naming a
    // slot: stacks of the same item in Dest are topped up first, then the rest
    // goes into the first empty slots that will take it. Never swaps. Whatever
    // doesn't fit stays where it was. Returns whether anything moved.
    //
    // Dest's CanTransferFrom is asked first, the same as for a drag. _Fill runs
    // just the top-up or just the empty-slot pass.
    bool MoveSlotInto(int32 FromSlot, UInventoryComponent& Dest, EStackFill _Fill = EStackFill::Both);

    const FInventorySlot* GetSlot(int32 SlotIndex) const;

    // How many slots this inventory has. Safe to read on clients — the count
    // replicates ahead of the slots themselves, so a panel can lay itself out
    // before there is anything to put in it.
    UFUNCTION(BlueprintPure, Category = "Inventory")
    int32 GetNumSlots() const { return NumSlots; }

    // Blueprint-friendly version of GetSlot. Returns false if the slot hasn't
    // replicated yet, in which case the outputs are cleared to "empty".
    UFUNCTION(BlueprintPure, Category = "Inventory")
    bool GetSlotData(int32 SlotIndex, UItemDefinition*& OutItemDef, int32& OutQuantity) const;

    // UI binds here — fired on both server and clients whenever a slot changes
    UPROPERTY(BlueprintAssignable, Category = "Inventory")
    FOnInventorySlotChanged OnSlotChanged;

    // Called by FInventorySlot replication callbacks (InventoryTypes.cpp)
    void BroadcastSlotChanged(int32 SlotIndex);

protected:
    UPROPERTY(Replicated)
    FInventoryList InventoryList;

    // Announces the new size through OnSlotChanged, since a panel built against
    // the old one has the wrong number of slot widgets in it
    UFUNCTION()
    void OnRep_NumSlots();

private:
    bool HasAuthorityCheck(const TCHAR* FuncName) const;

    // Move, merge or swap From's contents into To. The two slots can belong to
    // different components, so each list is marked dirty and broadcast through
    // whichever component owns it.
    // Returns false and leaves both slots alone if a slot filter refuses the
    // move. Every transfer RPC ends up here, so this is the one place the
    // filters have to be asked.
    static bool ApplySlotMove(UInventoryComponent& FromComp, FInventorySlot& From,
                              UInventoryComponent& ToComp, FInventorySlot& To);

    // Whether both ends of a move would accept what they end up holding.
    static bool IsSlotMoveAllowed(const UInventoryComponent& FromComp, const FInventorySlot& From,
                                  const UInventoryComponent& ToComp, const FInventorySlot& To);
};