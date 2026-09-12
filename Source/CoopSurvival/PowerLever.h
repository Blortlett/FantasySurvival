#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "InteractionInterface.h"

#include "PowerLever.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimSequenceBase;

// Fired on every machine the once, when the lever is thrown
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLeverPulled);

/**
 * The switch that restores the power, and the last thing the players do.
 *
 * A one-shot: the first interact throws it and every one after is ignored, so
 * the event it reports can only ever be reported once no matter how many
 * players press it in the same second.
 *
 * Ends the game. The lever reports PulledEventTag so the chapter it belongs to
 * ticks its goal, then closes the quest line outright — every chapter still
 * outstanding is skipped and the party wins from wherever they had got to. The
 * win screen itself still hangs off the quest line completing, so it comes up
 * on every machine the one way it always did.
 */
UCLASS()
class COOPSURVIVAL_API APowerLever : public AActor, public IInteractionInterface
{
    GENERATED_BODY()

public:
    APowerLever();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Server only, reached through APlayerCharacter::Server_Interact
    virtual void OnInteract_Implementation(AActor* _Instigator) override;

    UFUNCTION(BlueprintPure, Category = "Lever")
    bool IsPulled() const { return bIsPulled; }

    UPROPERTY(BlueprintAssignable, Category = "Lever")
    FOnLeverPulled OnPulled;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lever")
    TObjectPtr<USceneComponent> LeverRoot;

    // The housing the handle is mounted on. Movable, to match the root it hangs
    // under — a Static component under a Movable parent warns.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lever")
    TObjectPtr<UStaticMeshComponent> LeverMesh;

    // The handle, mounted on the base. The half that animates.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lever")
    TObjectPtr<USkeletalMeshComponent> HandleMesh;

    // Played on HandleMesh the moment the lever is thrown. Left empty when the
    // handle runs an anim blueprint off IsPulled() instead.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lever")
    TObjectPtr<UAnimSequenceBase> PullAnimation;

    // Reported once, the moment the lever is thrown
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lever")
    FGameplayTag PulledEventTag;

    // Whether the throw wins the game on its own. Off makes the lever an
    // ordinary quest event again, ticking its goal and nothing more.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lever")
    bool bEndsGameOnPull = true;

    UPROPERTY(ReplicatedUsing = OnRep_IsPulled)
    bool bIsPulled = false;

    UFUNCTION()
    void OnRep_IsPulled();

    // Runs on every machine — the server from OnInteract, clients from
    // OnRep_IsPulled, since OnRep never runs on the machine that made the
    // change.
    void ApplyPulledState();

    // Throws the handle. Runs PullAnimation once, or snaps the handle to the
    // pose it ends on for a player who was not here to see it.
    void PlayPullAnimation();

    // The throw, the lights coming on, the generator spinning up. Implemented
    // in the Blueprint subclass.
    UFUNCTION(BlueprintImplementableEvent, Category = "Lever")
    void OnLeverPulled();
};
