// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "ChatSettings.generated.h"

/**
 * Project-wide tuning for global chat, under Project Settings → Game → Chat.
 *
 * The server reads the length and rate limits when it accepts a message; the
 * client reads the length to cap its text box, and everything else to drive
 * the feed. Both sides read the same config, so the client never lets the
 * player type something the server would cut. See Docs/GlobalChatPlan.md.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Chat"))
class COOPSURVIVAL_API UChatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UChatSettings& Get() { return *GetDefault<UChatSettings>(); }

	// Characters, after trimming. The server truncates anything longer, and
	// kicks a client that sends more than four times this, since the text box
	// never allows it.
	UPROPERTY(EditAnywhere, Config, Category = "Server", meta = (ClampMin = "1"))
	int32 MaxMessageLength = 256;

	// At most this many messages per player in any RateLimitWindowSeconds.
	// Anything past it is dropped and the sender is told.
	UPROPERTY(EditAnywhere, Config, Category = "Server", meta = (ClampMin = "1"))
	int32 RateLimitCount = 5;

	UPROPERTY(EditAnywhere, Config, Category = "Server", meta = (ClampMin = "0.1"))
	float RateLimitWindowSeconds = 5.f;

	// How long a line stays on screen while chat is not focused, including
	// its fade
	UPROPERTY(EditAnywhere, Config, Category = "Feed", meta = (ClampMin = "0.1"))
	float MessageVisibleSeconds = 7.f;

	// The tail end of MessageVisibleSeconds over which a line fades out
	UPROPERTY(EditAnywhere, Config, Category = "Feed", meta = (ClampMin = "0"))
	float MessageFadeSeconds = 0.5f;

	// Lines kept in the feed. The oldest is reused for the newest past this.
	UPROPERTY(EditAnywhere, Config, Category = "Feed", meta = (ClampMin = "1"))
	int32 MaxFeedRows = 50;

	// How often pending Steam avatars are asked for again
	UPROPERTY(EditAnywhere, Config, Category = "Avatars", meta = (ClampMin = "0.1"))
	float AvatarPollSeconds = 0.5f;

	// After this long without an image, an id is given up on for the session
	// and keeps the placeholder
	UPROPERTY(EditAnywhere, Config, Category = "Avatars", meta = (ClampMin = "1"))
	float AvatarGiveUpSeconds = 30.f;
};
