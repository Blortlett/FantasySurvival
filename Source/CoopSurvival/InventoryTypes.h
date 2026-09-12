// InventoryTypes.h
#pragma once
#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "InventoryTypes.generated.h"

class UItemDefinition;
class UInventoryComponent;

USTRUCT(BlueprintType)
struct FInventorySlot : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<UItemDefinition> ItemDef = nullptr;

    UPROPERTY()
    int32 Quantity = 0;

    UPROPERTY()
    int32 SlotIndex = INDEX_NONE; // stable slot position, not array index

    bool IsEmpty() const { return ItemDef == nullptr || Quantity <= 0; }

    // Called on clients when this slot is added/changed/removed via replication
    void PostReplicatedAdd(const struct FInventoryList& InArraySerializer);
    void PostReplicatedChange(const struct FInventoryList& InArraySerializer);
    void PreReplicatedRemove(const struct FInventoryList& InArraySerializer);
};

USTRUCT()
struct FInventoryList : public FFastArraySerializer
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FInventorySlot> Slots;

    UPROPERTY(NotReplicated)
    TWeakObjectPtr<UInventoryComponent> OwnerComponent;

    bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
    {
        return FastArrayDeltaSerialize<FInventorySlot, FInventoryList>(Slots, DeltaParms, *this);
    }

    FInventorySlot* FindSlot(int32 SlotIndex);
};

template<>
struct TStructOpsTypeTraits<FInventoryList> : public TStructOpsTypeTraitsBase2<FInventoryList>
{
    enum { WithNetDeltaSerializer = true };
};