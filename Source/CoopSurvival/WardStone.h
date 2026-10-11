// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "InteractableContainer.h"

#include "WardStone.generated.h"

class ACoopPlayerState;
class APlayerState;
class UDeployableComponent;
class UHealthComponent;
class USoundBase;

/**
 * A stone that claims the ground around it for building.
 *
 * Inside its radius, only players on its authorisation list may place or upgrade
 * anything. A player not on the list joins it by interacting with the stone; a
 * player already on it opens the stone's panel instead, which holds a few slots
 * of storage and the controls to clear the list or leave it.
 *
 * The list lives on the server alone and is never replicated: sent to every
 * client, it would tell a cheater whose base is whose. Each player is told only
 * which stones they themselves are on, through
 * ACoopPlayerState::AuthorizedWardStones, which is everything a client needs to
 * draw the ghost red and the HUD's privilege line.
 *
 * Players are named on the list by their Steam id, so a player who disconnects
 * and comes back is still on it.
 */
UCLASS()
class COOPSURVIVAL_API AWardStone : public AInteractableContainer
{
	GENERATED_BODY()

public:
	AWardStone(const FObjectInitializer& ObjectInitializer);

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;

	// IInteractionInterface. Joins the list, or opens the panel for a player
	// already on it.
	virtual void OnInteract_Implementation(AActor* _Instigator) override;

	// Whether the point lies inside this stone's claim. Flat distance, so height
	// never takes a point out of it.
	bool CoversLocation(const FVector& _Location) const;

	// On the server, read off the list. On a client, read off the player's own
	// AuthorizedWardStones, which is the only copy of the answer a client has.
	bool IsAuthorized(const APlayerState* _Player) const;

	//
	// Server only
	//

	void Authorize(APlayerState* _Player);

	void Deauthorize(APlayerState* _Player);

	// Empties the list, including whoever asked, and closes the panel on every
	// screen it is open on
	void ClearAuthorization();

	// Adds this stone to the player's own copy if their id is on the list. Run
	// once their id is known, which is how a returning player gets back the
	// stones they were already on.
	void SyncAuthorizationTo(ACoopPlayerState* _Player);

	// The name a player is listed under: their Steam id, or their session id when
	// there is no online id at all
	static FString GetAuthorizationId(const APlayerState* _Player);

	// Writes and reads the list, for the deployable save path
	void SaveAuthorization(TArray<uint8>& _OutState) const;
	void LoadAuthorization(const TArray<uint8>& _State);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ward Stone")
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ward Stone")
	TObjectPtr<UDeployableComponent> DeployableComponent;

	// Played where the stone stands when a player joins its list
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ward Stone")
	TObjectPtr<USoundBase> AuthorizeSound;

	// Reported to the quest component when the stone is placed
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ward Stone")
	FGameplayTag PlacedEventTag;

	// Server only, never replicated
	TArray<FString> AuthorizedIds;

	// Puts the placer on the list
	UFUNCTION()
	void HandlePlaced(int32 _OwnerPlayerId);

	// Closes the panel for a viewer who is no longer on the list, on the server
	// and on their screen
	void EvictViewer(AActor* _Viewer);

	// Every connected player state whose id is on the list
	void GatherAuthorizedStates(TArray<ACoopPlayerState*>& _OutStates) const;
};
