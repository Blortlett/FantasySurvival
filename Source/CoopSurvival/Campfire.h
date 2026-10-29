// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InteractableContainer.h"

#include "Campfire.generated.h"

class UAudioComponent;
class UCampfireInventoryComponent;
class UItemDefinition;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;

// Fired on every machine when the fire lights or goes out. The panel's on/off
// switch and anything else watching the fire hang off this rather than polling.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCampfireLitChanged, bool, bIsLit);

/**
 * A campfire the players stock and light.
 *
 * Two halves that never mix. The **server** owns everything that changes: it
 * decides whether the fire may light at all, spends one fuel every
 * BurnIntervalSeconds, and turns one input into its cooked result every
 * CookIntervalSeconds, counted from when that item went on the fire. The **client** owns nothing — it asks to light the fire
 * through its controller and is told what happened when bIsLit replicates back.
 * No client ever writes fire state, and there is no local prediction to
 * reconcile.
 *
 * The two intervals are separate timers so the burn rate can be tuned without
 * dragging the cooking rate along with it. The burn timer runs whenever the
 * fire is lit; the cook timer only while there's something it can cook.
 */
UCLASS()
class COOPSURVIVAL_API ACampfire : public AInteractableContainer
{
    GENERATED_BODY()

public:
    ACampfire(const FObjectInitializer& ObjectInitializer);

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void Tick(float _DeltaSeconds) override;

    UFUNCTION(BlueprintPure, Category = "Campfire")
    bool IsLit() const { return bIsLit; }

    UFUNCTION(BlueprintPure, Category = "Campfire")
    UCampfireInventoryComponent* GetFireInventory() const;

    // Whether lighting would succeed right now. Answered from the fuel slot, so
    // it's correct on clients too and the panel can grey its switch out.
    UFUNCTION(BlueprintPure, Category = "Campfire")
    bool CanBeLit() const;

    // Server only. Lighting fails with an empty fuel slot; dousing always
    // works. Clients ask for this through APlayerCharacterController.
    void SetLit(bool _bNewLit);

    // The temperature this fire holds a body at, or nothing when the fire is
    // out or the body is outside WarmthRadius. Read by UVitalsComponent.
    //
    // Distance is measured flat, ignoring height, so a fire warms the floor it
    // sits on rather than a sphere a player can drop out of the bottom of by
    // crouching on sloped ground.
    TOptional<float> GetWarmthAt(const FVector& _Location) const;

    // How far through cooking the current item the fire is, 0 to 1, or -1 when
    // nothing is cooking. Worked out locally from CookStartTime, so it's smooth
    // on clients without the server sending progress.
    UFUNCTION(BlueprintPure, Category = "Campfire")
    float GetProcessFraction() const;

    UPROPERTY(BlueprintAssignable, Category = "Campfire")
    FOnCampfireLitChanged OnLitChanged;

protected:
    // How long one unit of fuel lasts
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire", meta = (ClampMin = "0.1"))
    float BurnIntervalSeconds = 5.0f;

    // How long one item takes to cook
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire", meta = (ClampMin = "0.1"))
    float CookIntervalSeconds = 5.0f;

    // How close a player has to stand to be warmed, in world units
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire", meta = (ClampMin = "0.0"))
    float WarmthRadius = 400.0f;

    // The temperature a player settles at standing in the ring. Flat across the
    // whole radius rather than falling off with distance — a hard edge is what
    // makes "stand by the fire" a thing a player can learn.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire")
    float WarmthTemperature = 15.0f;

    UPROPERTY(ReplicatedUsing = OnRep_IsLit)
    bool bIsLit = false;

    UFUNCTION()
    void OnRep_IsLit();

    // Server world time the item in the input slot started cooking, or -1 when
    // nothing is. Changes once per cook at most.
    UPROPERTY(Replicated)
    float CookStartTime = -1.0f;

    // The input item the running cook timer is for. Server only. A stack
    // topped up with more of the same keeps cooking; anything else restarts.
    UPROPERTY(Transient)
    TObjectPtr<UItemDefinition> CookingItem;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
    TObjectPtr<UNiagaraComponent> FireEffect;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
    TObjectPtr<UAudioComponent> FireAudio;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire|Light")
    TObjectPtr<UPointLightComponent> FireLight;

    // The colour at the bottom of a flicker: the deep orange of settled embers
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light")
    FLinearColor EmberColor = FLinearColor(1.0f, 0.34f, 0.08f);

    // The colour at the top of a flicker, where a flare-up washes out to yellow
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light")
    FLinearColor FlareColor = FLinearColor(1.0f, 0.72f, 0.28f);

    // Brightness at rest, in candelas. The flicker swings either side of this.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light", meta = (ClampMin = "0.0"))
    float LightIntensity = 12.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light", meta = (ClampMin = "0.0"))
    float LightAttenuationRadius = 900.0f;

    // How far the flicker pulls the brightness, as a fraction of LightIntensity.
    // 0 holds it steady, 1 swings between dark and double.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FlickerAmplitude = 0.28f;

    // Flickers per second through the slow noise band
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Campfire|Light", meta = (ClampMin = "0.0"))
    float FlickerSpeed = 3.5f;

    // Walks forward every tick and drives the noise. Seeded to a random point at
    // BeginPlay so two fires in one camp don't pulse in step.
    float FlickerTime = 0.0f;

    // Spends one fuel. An empty fuel slot puts the fire out instead.
    void ConsumeFuelTick();

    // Turns one input item into its cooked result, if there's room for it
    void CookTick();

    // Server side. Starts or stops the burn timer to match bIsLit, then the
    // cook timer through RefreshCooking.
    void UpdateBurnTimers();

    // Server side. Cooking runs while the fire is lit, the input slot holds
    // something with a recipe, and the output has room for the result. Starts
    // the cook timer when that becomes true and clears it when it stops being
    // true; a cook already under way for the same item is left running.
    void RefreshCooking();

    // Server side, bound to the fire's inventory. Any slot can change whether
    // cooking may run: fuel through lighting, input through what's in it,
    // output through room.
    UFUNCTION()
    void HandleInventorySlotChanged(int32 _SlotIndex);

    // Switches the flame and the crackle to match bIsLit, and tells anyone
    // watching. Runs on every machine — the server from SetLit, clients from
    // OnRep_IsLit.
    void ApplyLitState();

    FTimerHandle BurnTimerHandle;
    FTimerHandle CookTimerHandle;
};
