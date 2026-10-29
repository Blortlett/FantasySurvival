// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/OnlineReplStructs.h"

enum class EChatDisplayMode : uint8;

#include "ChatWidget.generated.h"

class UChatMessageWidget;
class UEditableTextBox;
class UScrollBox;
class UTexture2D;

/**
 * One line in the feed and when it arrived, which is what decides whether it
 * is still showing while chat is not focused.
 */
USTRUCT()
struct FChatFeedRow
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UChatMessageWidget> Widget = nullptr;

	// FPlatformTime seconds, so neither pause nor time dilation holds a line up
	double ArrivalTime = 0.0;
};

/**
 * The global chat in the bottom-left: a feed that is always on screen, and an
 * input bar that only shows while the player is typing.
 *
 * Two states. Not focused, the feed shows only lines newer than
 * MessageVisibleSeconds, each fading out over its last MessageFadeSeconds, and
 * nothing here takes the mouse. Focused, the input bar is up with the keyboard
 * in it, and every kept line shows, clipped at the top of the feed and
 * scrollable with the wheel.
 *
 * The controller owns input mode and decides when chat may focus. This widget
 * owns how the two states look, and the Enter and Escape keys while focused —
 * the viewport ignores game input then, so those keys never reach Enhanced
 * Input and are caught here before the text box sees them.
 *
 * Rows are pooled: past MaxFeedRows the oldest is moved to the bottom and
 * refilled, so a busy server allocates nothing once the feed is full.
 *
 * Client side, one per local player. Fed by
 * APlayerCharacterController::Client_ReceiveChatMessage. See
 * Docs/GlobalChatPlan.md.
 */
UCLASS()
class COOPSURVIVAL_API UChatWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Looks the sender's name and avatar up from their id
	void AddPlayerMessage(const FUniqueNetIdRepl& _Sender, const FString& _Message);

	// A line from the game itself, seen by this player alone
	void AddSystemMessage(const FString& _Message);

	// Only the look of the two states — the controller sets the input mode
	// around this
	void SetFocused(bool _bFocused);

	// From the options menu. Off collapses the whole widget; the controller
	// also refuses to open chat then.
	void SetDisplayMode(EChatDisplayMode _Mode);

	bool IsFocused() const { return bFocused; }

	// What the controller hands keyboard focus to when chat opens
	UWidget* GetInputWidget() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& _MyGeometry, float _InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent) override;

	// Put inside a SizeBox with a maximum height, in a VerticalBox anchored
	// bottom-left with alignment (0, 1), so the feed grows upwards from the
	// input bar and is cut off at the size box's top
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> ChatFeed;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEditableTextBox> ChatInput;

	// The bar around ChatInput. Hidden rather than collapsed while not
	// focused, so the feed above it doesn't move when chat opens.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> InputBar;

	// Assign WBP_ChatMessage
	UPROPERTY(EditDefaultsOnly, Category = "Chat")
	TSubclassOf<UChatMessageWidget> MessageWidgetClass;

private:
	// A row for a new line at the bottom of the feed, reusing the oldest once
	// the feed is full
	UChatMessageWidget* AcquireRow();

	// Shows a freshly filled row and scrolls down to it
	void ShowNewRow(UChatMessageWidget* _Row);

	// Sets each row's opacity from its age, and collapses the expired ones.
	// Unfocused only.
	void UpdateFade();

	// The sender's name as this client knows it: their PlayerState if they are
	// still here, Steam's name for them if not
	FString FindSenderName(const FUniqueNetIdRepl& _Sender) const;

	void HandleAvatarReady(uint64 _SteamId, UTexture2D* _Avatar);

	// Keeps the text box at MaxMessageLength, since the server would only cut
	// the rest off
	UFUNCTION()
	void HandleInputChanged(const FText& _Text);

	// A click elsewhere takes the keyboard away from the text box. While
	// focused that would leave nothing listening for Enter or Escape, so the
	// box takes it straight back.
	UFUNCTION()
	void HandleInputCommitted(const FText& _Text, ETextCommit::Type _CommitMethod);

	// Oldest first, matching the order of ChatFeed's children
	UPROPERTY()
	TArray<FChatFeedRow> Rows;

	bool bFocused = false;

	// Always, until the options say otherwise
	EChatDisplayMode DisplayMode{};

	FDelegateHandle AvatarReadyHandle;
};
