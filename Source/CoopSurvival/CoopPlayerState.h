// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"

#include "Net/VoiceConfig.h"
#include "CoopVOIPTalker.h"
#include "PlayerCharacter.h"

#include "CoopPlayerState.generated.h"

class ABed;

/**
 * 
 */
UCLASS()
class COOPSURVIVAL_API ACoopPlayerState : public APlayerState
{
	GENERATED_BODY()
	
public:
	ACoopPlayerState();

	virtual void BeginPlay() override;

	//
	// Respawning. Server only: the respawn RPC carries no location and
	// APlayerCharacter::Respawn reads the bed off the server's own state, so
	// there is nothing here a client could propose or would gain from knowing.
	//

	// Replaces whatever bed this player had. The old one is left standing and
	// orphaned rather than removed — a player respawns at their latest bed, and
	// an older one is never reinstated, not even when the latest is destroyed.
	void SetHomeBed(ABed* _Bed);

	// Null once the bed is gone, which is what makes destroying a bed fall back
	// to a player start without anything having to be unregistered
	ABed* GetHomeBed() const { return HomeBed.Get(); }

	// Clears the assignment only if this is the bed it names, so a bed that was
	// already orphaned by a newer one cannot take the newer one's claim with it
	// when it dies
	void ClearHomeBedIfCurrent(const ABed* _Bed);

protected:
	// Weak, so every way a bed can leave — raided, removed by the subsystem,
	// level unload — goes stale here for free
	TWeakObjectPtr<ABed> HomeBed;

	// For proximity voice chat
	UPROPERTY(VisibleAnywhere, Category = "Voice")
	TObjectPtr<UCoopVOIPTalker> VOIPTalkerComponent;

	bool bRegistered = false;
public:
	TObjectPtr<UCoopVOIPTalker> GetVOIPTalker();

	void SetupVoiceComponent(APlayerCharacter* _Character);
};
