// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "ContainerInventoryComponent.h"

#include "CampfireInventoryComponent.generated.h"

class UItemDefinition;

/**
 * What one item turns into when the fire cooks it.
 */
USTRUCT(BlueprintType)
struct FCookingRecipe
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cooking")
    TObjectPtr<UItemDefinition> Input = nullptr;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cooking")
    TObjectPtr<UItemDefinition> Output = nullptr;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cooking", meta = (ClampMin = "1"))
    int32 OutputQuantity = 1;
};

/**
 * Which job a slot does. The layout is fixed by index, so this is worked out
 * from the index rather than stored per slot — nothing has to replicate.
 */
UENUM(BlueprintType)
enum class ECampfireSlotRole : uint8
{
    Fuel,
    Input,
    Output
};

/**
 * The campfire's slots.
 *
 * Three jobs across one inventory: slot 0 takes fuel, slot 1 takes whatever
 * this fire has a recipe for, and the rest are output — which no player may
 * put anything into. The fire itself writes those through
 * UInventoryComponent::AddItemToSlot, which doesn't consult the filter below,
 * so "server authority only" is a matter of which function you can reach
 * rather than a flag anyone could set.
 *
 * The recipes live here rather than on the campfire actor because the input
 * slot's filter needs them, and a component reaching up to cast its own owner
 * would point the dependency the wrong way. The fire's cook tick reads them
 * back off this component.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UCampfireInventoryComponent : public UContainerInventoryComponent
{
    GENERATED_BODY()

public:
    UCampfireInventoryComponent();

    static constexpr int32 FuelSlotIndex = 0;
    static constexpr int32 InputSlotIndex = 1;
    static constexpr int32 FirstOutputSlotIndex = 2;

    // How many slots the cooked results land in. NumSlots is derived from this,
    // so changing it in a Blueprint changes the size of the whole inventory.
    UPROPERTY(EditDefaultsOnly, Category = "Campfire", meta = (ClampMin = "1"))
    int32 NumOutputSlots = 2;

    // What the fuel slot takes. Matching is hierarchical, so Item.Resource.Wood
    // also admits a future Item.Resource.Wood.Log without touching this.
    UPROPERTY(EditDefaultsOnly, Category = "Campfire")
    FGameplayTag FuelItemType;

    // What this fire can cook. The input slot accepts an item exactly when
    // there's an entry for it here, so a new cookable is one entry and no
    // filter edit.
    UPROPERTY(EditDefaultsOnly, Category = "Campfire")
    TArray<FCookingRecipe> Recipes;

    // Null if this fire can't cook ItemDef
    const FCookingRecipe* FindRecipe(const UItemDefinition* _ItemDef) const;

    // Whether the output slots between them could take one whole cook of
    // _Recipe: empty slots, plus the space left on stacks of the same result
    bool HasRoomForOutput(const FCookingRecipe& _Recipe) const;

    UFUNCTION(BlueprintPure, Category = "Campfire")
    ECampfireSlotRole GetSlotRole(int32 _SlotIndex) const;

    UFUNCTION(BlueprintPure, Category = "Campfire")
    int32 GetLastOutputSlotIndex() const { return FirstOutputSlotIndex + FMath::Max(1, NumOutputSlots) - 1; }

    // How much fuel is sitting in the fuel slot. Readable on clients, which is
    // what greys out the panel's on switch.
    UFUNCTION(BlueprintPure, Category = "Campfire")
    int32 GetFuelCount() const;

    virtual bool CanAcceptItemInSlot(int32 _SlotIndex, const UItemDefinition* _ItemDef) const override;

protected:
    // NumSlots is derived here rather than in the constructor: NumOutputSlots is
    // a Blueprint default and hasn't been applied yet when the constructor runs.
    // Registration happens on the server and on every client before BeginPlay,
    // so the base class builds the right number of slots and GetNumSlots is
    // already correct when the panel lays itself out.
    virtual void OnRegister() override;
};
