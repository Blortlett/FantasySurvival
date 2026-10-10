// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ContainerInventoryComponent.h"

#include "RuneAltarInventoryComponent.generated.h"

class UItemDefinition;
class URuneItemData;

/**
 * One rune an altar can make, in four numbers.
 *
 * The output is typed to URuneItemData rather than the base item, so the asset
 * picker offers only runes and choosing the element an altar produces is a
 * single dropdown.
 */
USTRUCT(BlueprintType)
struct FRuneInfusionRecipe
{
    GENERATED_BODY()

    // What the player feeds in. DA_RawRune, unless a second raw material turns
    // up later.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Infusion")
    TObjectPtr<UItemDefinition> RawRune = nullptr;

    // How much of it one tick spends
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Infusion", meta = (ClampMin = "1"))
    int32 RawRuneCost = 1;

    // The element this recipe produces
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Infusion")
    TObjectPtr<URuneItemData> InfusedRune = nullptr;

    // How many of them one tick hands back
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Infusion", meta = (ClampMin = "1"))
    int32 InfusedRuneYield = 1;

    // Whether this recipe has been given enough to do anything at all. A recipe
    // missing either half leaves the altar inert rather than half-working.
    bool IsComplete() const;
};

/**
 * Which job a slot does. The layout is fixed by index, so this is worked out
 * from the index rather than stored per slot — nothing has to replicate.
 */
UENUM(BlueprintType)
enum class ERuneAltarSlotRole : uint8
{
    Input,
    Output
};

/**
 * The altar's two slots.
 *
 * Slot 0 takes raw rune and slot 1 holds what comes back out, which no player
 * may put anything into. The altar writes that one through
 * UInventoryComponent::AddItemToSlot, which doesn't consult the filter below,
 * so "server authority only" is a matter of which function you can reach
 * rather than a flag anyone could set.
 *
 * The recipes live here rather than on the altar actor because the input
 * slot's filter needs them, and a component reaching up to cast its own owner
 * would point the dependency the wrong way. Which one is being made is the
 * altar's state, and its infusion tick reads the recipe back off this
 * component.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API URuneAltarInventoryComponent : public UContainerInventoryComponent
{
    GENERATED_BODY()

public:
    URuneAltarInventoryComponent();

    static constexpr int32 InputSlotIndex = 0;
    static constexpr int32 OutputSlotIndex = 1;

    virtual void PostLoad() override;

    // Every rune this altar can make, and at what rate. The player picks one at
    // the altar — see ARuneAltar::SetSelectedRecipe.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar")
    TArray<FRuneInfusionRecipe> Recipes;

#if WITH_EDITORONLY_DATA
    // The single recipe an altar had before it could make every rune. Hidden,
    // and copied into Recipes by PostLoad on an altar that lists none.
    UPROPERTY()
    FRuneInfusionRecipe Infusion;
#endif

    // The recipe at _Index, or null past the end of the list
    const FRuneInfusionRecipe* GetRecipe(int32 _Index) const;

    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    ERuneAltarSlotRole GetSlotRole(int32 _SlotIndex) const;

    // How much raw rune is sitting in the input slot. Readable on clients,
    // which is what greys out the panel's start button.
    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    int32 GetRawRuneCount() const;

    // Whether a full tick of _Recipe's yield would fit in the output slot. A
    // slot holding a different item has no room at all, however empty its stack.
    bool HasRoomForYield(const FRuneInfusionRecipe& _Recipe) const;

    virtual bool CanAcceptItemInSlot(int32 _SlotIndex, const UItemDefinition* _ItemDef) const override;
};
