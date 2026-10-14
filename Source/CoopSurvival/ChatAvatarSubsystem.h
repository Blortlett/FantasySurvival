// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/OnlineReplStructs.h"
#include "TimerManager.h"

#include "ChatAvatarSubsystem.generated.h"

class UTexture2D;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnChatAvatarReady, uint64 /*SteamId*/, UTexture2D* /*Avatar*/);

/**
 * Steam avatars and names for the chat feed, looked up on the client from a
 * sender's Steam id. Neither travels in a chat message.
 *
 * One texture per Steam id for the whole session, so a player who talks a lot
 * is fetched once. Steam rarely has a non-friend's avatar to hand on the first
 * ask, so ids that are still loading sit in a pending list that a timer asks
 * Steam about again until the image arrives or the id is given up on. The
 * timer only runs while something is pending.
 *
 * Polled rather than driven by Steam's AvatarImageLoaded_t callback, because
 * STEAM_CALLBACK members don't belong inside a UObject.
 *
 * Client only — never created on a dedicated server. Without Steam (PIE on the
 * Null subsystem) every lookup answers nothing and the feed shows placeholders.
 */
UCLASS()
class COOPSURVIVAL_API UChatAvatarSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* _Outer) const override;
	virtual void Deinitialize() override;

	// The avatar if it is already cached, otherwise null — and the fetch is
	// started, with OnAvatarReady fired once it lands. Null for good for an id
	// that isn't a Steam id or has been given up on.
	UTexture2D* FindOrRequestAvatar(const FUniqueNetIdRepl& _Id);

	// Steam's persona name for the id, for a sender who has already left and
	// so is no longer in the PlayerArray. Empty without Steam.
	FString FindSteamName(const FUniqueNetIdRepl& _Id) const;

	// The 64-bit Steam id inside a unique id. False for any other subsystem's
	// ids, which is what PIE hands out.
	static bool GetSteamId64(const FUniqueNetIdRepl& _Id, uint64& _OutSteamId);

	FOnChatAvatarReady OnAvatarReady;

private:
	// Asks Steam for every pending id, and stops the timer once none are left
	void PollPendingAvatars();

	// Asks Steam for one id's medium avatar. The texture, or null while Steam
	// is still loading it or has nothing.
	UTexture2D* TryBuildAvatar(uint64 _SteamId);

	UPROPERTY(Transient)
	TMap<uint64, TObjectPtr<UTexture2D>> Avatars;

	// Steam id to the real time it was first asked for
	TMap<uint64, double> Pending;

	// Ids given up on, so they are not asked for again this session
	TSet<uint64> GivenUp;

	FTimerHandle PollTimer;
};
