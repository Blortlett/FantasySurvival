// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InteractableContainer.h"

#include "RuneAltar.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UPointLightComponent;
class URuneAltarInventoryComponent;
class URuneItemData;
struct FRuneInfusionRecipe;

// Fired on every machine when the altar starts or stops working. The panel's
// start button and anything else watching the altar hang off this rather than
// polling.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRuneAltarInfusingChanged, bool, bIsInfusing);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRuneAltarRecipeChanged);

/**
 * An altar that infuses raw rune with an element — any element it has a
 * recipe for, chosen by the player standing at it.
 *
 * Two halves that never mix. The **server** owns everything that changes: it
 * decides whether the altar may start at all, and every InfuseIntervalSeconds
 * spends one recipe's worth of raw rune and hands back the infused runes. The
 * **client** owns nothing — it asks to start through its controller and is told
 * what happened when bIsInfusing replicates back. No client ever writes altar
 * state, and there is no local prediction to reconcile.
 *
 * The altar runs exactly as long as it can finish a whole tick. Running out of
 * raw rune stops it, and so does an output slot with no room left, so the start
 * button being enabled and the altar being able to work are the same question
 * asked once.
 */
UCLASS()
class COOPSURVIVAL_API ARuneAltar : public AInteractableContainer
{
    GENERATED_BODY()

public:
    ARuneAltar(const FObjectInitializer& ObjectInitializer);

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;

    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    bool IsInfusing() const { return bIsInfusing; }

    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    URuneAltarInventoryComponent* GetAltarInventory() const;

    // Whether a whole tick could be completed right now: enough raw rune in,
    // and room for the yield coming out. Answered from the slots, so it's
    // correct on clients too and the panel can grey its button out.
    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    bool CanInfuse() const;

    // The colour of the element this altar is set to make, taken from the rune
    // itself so an altar making fire glows the same orange fire spells do.
    // Falls back to IdleGlowColour on an altar with no recipe.
    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    FLinearColor GetInfusionColour() const;

    // The recipe the altar is set to make, or null on an altar with none
    const FRuneInfusionRecipe* GetSelectedRecipe() const;

    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    int32 GetSelectedRecipeIndex() const { return SelectedRecipeIndex; }

    // The rune the altar is set to make, for the panel to name
    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    URuneItemData* GetSelectedRune() const;

    // How far through the current batch the altar is, 0 to 1, or -1 when it
    // isn't working. Worked out locally from InfuseStartTime, so it's smooth on
    // clients without the server sending progress.
    UFUNCTION(BlueprintPure, Category = "Rune Altar")
    float GetProcessFraction() const;

    // Server only. Starting fails when a tick couldn't be completed; stopping
    // always works. Clients ask for this through APlayerCharacterController.
    void SetInfusing(bool _bNewInfusing);

    // Server only. Sets which recipe the altar makes, stopping it first if it
    // was working — a batch is always of one element from start to finish.
    // Out of range is ignored. Clients ask through APlayerCharacterController.
    void SetSelectedRecipe(int32 _RecipeIndex);

    UPROPERTY(BlueprintAssignable, Category = "Rune Altar")
    FOnRuneAltarInfusingChanged OnInfusingChanged;

    // Fired on every machine when the altar is set to make a different rune
    UPROPERTY(BlueprintAssignable, Category = "Rune Altar")
    FOnRuneAltarRecipeChanged OnRecipeChanged;

protected:
    // How long one batch takes
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar", meta = (ClampMin = "0.1"))
    float InfuseIntervalSeconds = 5.0f;

    UPROPERTY(ReplicatedUsing = OnRep_IsInfusing)
    bool bIsInfusing = false;

    UFUNCTION()
    void OnRep_IsInfusing();

    // Server world time the current batch began, or -1 while stopped. Reset
    // after every batch, so it changes once per InfuseIntervalSeconds at most.
    UPROPERTY(Replicated)
    float InfuseStartTime = -1.0f;

    // Index into the altar inventory's Recipes of the rune being made
    UPROPERTY(ReplicatedUsing = OnRep_SelectedRecipeIndex)
    int32 SelectedRecipeIndex = 0;

    UFUNCTION()
    void OnRep_SelectedRecipeIndex();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rune Altar")
    TObjectPtr<UNiagaraComponent> InfusionEffect;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rune Altar")
    TObjectPtr<UAudioComponent> InfusionAudio;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rune Altar|Light")
    TObjectPtr<UPointLightComponent> InfusionLight;

    // Where the glow sits above the altar's origin, in world units
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar|Light")
    float LightHeight = 90.0f;

    // Brightness while working, in candelas
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar|Light", meta = (ClampMin = "0.0"))
    float LightIntensity = 10.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar|Light", meta = (ClampMin = "0.0"))
    float LightAttenuationRadius = 700.0f;

    // Used when no rune has been picked yet, so a half-configured altar still
    // reads as switched on rather than black
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune Altar|Light")
    FLinearColor IdleGlowColour = FLinearColor(0.6f, 0.6f, 1.0f);

    // Spends one recipe's raw rune and writes the yield. Stops the altar the
    // moment a whole tick can no longer be completed.
    void InfuseTick();

    // Server side. Starts or stops the timer to match bIsInfusing.
    void UpdateInfusionTimer();

    // Switches the glow and the hum to match bIsInfusing, and tells anyone
    // watching. Runs on every machine — the server from SetInfusing, clients
    // from OnRep_IsInfusing.
    void ApplyInfusingState();

    FTimerHandle InfuseTimerHandle;
};
