// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "ChatMessageWidget.generated.h"

class UImage;
class URichTextBlock;
class UTexture2D;

/**
 * One line of the chat feed: the sender's avatar, then their name and the
 * message in a single rich text block, so a long message wraps under the name
 * rather than under the avatar.
 *
 * Rows are pooled by UChatWidget and refilled rather than rebuilt, so every
 * setter here overwrites the whole row.
 *
 * The rich text block's style table needs three rows: Default (the message),
 * Name and System. Text from players is escaped before it gets here, so the
 * only tags in it are the ones this class writes.
 */
UCLASS()
class COOPSURVIVAL_API UChatMessageWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// _Avatar may be null, which shows the placeholder until SetAvatar is
	// called with the real one
	void SetPlayerMessage(uint64 _SenderSteamId, const FString& _SenderName, const FString& _Message, UTexture2D* _Avatar);

	// A line from the game rather than a player. No avatar, System style.
	void SetSystemMessage(const FString& _Message);

	void SetAvatar(UTexture2D* _Avatar);

	// Zero for a system line, or a sender with no Steam id
	uint64 GetSenderSteamId() const { return SenderSteamId; }

	// Escapes the characters the rich text parser reads as markup
	static FString EscapeRichText(const FString& _Text);

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> AvatarImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URichTextBlock> MessageText;

	// Shown for a sender whose avatar hasn't arrived, or who has none. Left
	// unset, a plain grey square shows instead.
	UPROPERTY(EditDefaultsOnly, Category = "Chat")
	TObjectPtr<UTexture2D> PlaceholderAvatar;

	uint64 SenderSteamId = 0;
};
