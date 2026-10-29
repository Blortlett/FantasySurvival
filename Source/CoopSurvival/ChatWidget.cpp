// Fill out your copyright notice in the Description page of Project Settings.


#include "ChatWidget.h"

#include "ChatAvatarSubsystem.h"
#include "ChatMessageWidget.h"
#include "ChatSettings.h"
#include "CoopGameUserSettings.h"
#include "PlayerCharacterController.h"

#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "TimerManager.h"

void UChatWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The root covers the whole screen. Only the feed and the text box inside
	// it ever take the mouse, and only while focused.
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	if (IsValid(ChatInput))
	{
		ChatInput->OnTextChanged.AddUniqueDynamic(this, &UChatWidget::HandleInputChanged);
		ChatInput->OnTextCommitted.AddUniqueDynamic(this, &UChatWidget::HandleInputCommitted);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UChatAvatarSubsystem* Avatars = GameInstance->GetSubsystem<UChatAvatarSubsystem>())
		{
			AvatarReadyHandle = Avatars->OnAvatarReady.AddUObject(this, &UChatWidget::HandleAvatarReady);
		}
	}

	SetFocused(false);
}

void UChatWidget::NativeDestruct()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UChatAvatarSubsystem* Avatars = GameInstance->GetSubsystem<UChatAvatarSubsystem>())
		{
			Avatars->OnAvatarReady.Remove(AvatarReadyHandle);
		}
	}
	AvatarReadyHandle.Reset();

	Super::NativeDestruct();
}

void UChatWidget::NativeTick(const FGeometry& _MyGeometry, float _InDeltaTime)
{
	Super::NativeTick(_MyGeometry, _InDeltaTime);

	if (!bFocused)
	{
		UpdateFade();
	}
}

FReply UChatWidget::NativeOnPreviewKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent)
{
	if (!bFocused) { return Super::NativeOnPreviewKeyDown(_InGeometry, _InKeyEvent); }

	APlayerCharacterController* Controller = GetOwningPlayer<APlayerCharacterController>();
	const FKey Key = _InKeyEvent.GetKey();

	if (Key == EKeys::Enter)
	{
		if (IsValid(ChatInput))
		{
			const FString Text = ChatInput->GetText().ToString();
			ChatInput->SetText(FText::GetEmpty());

			if (IsValid(Controller) && !Text.TrimStartAndEnd().IsEmpty())
			{
				Controller->SendChatMessage(Text);
			}
		}

		if (IsValid(Controller)) { Controller->CloseChat(); }
		return FReply::Handled();
	}

	// Leaves the text where it is, for the next time chat opens
	if (Key == EKeys::Escape)
	{
		if (IsValid(Controller)) { Controller->CloseChat(); }
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(_InGeometry, _InKeyEvent);
}

void UChatWidget::AddPlayerMessage(const FUniqueNetIdRepl& _Sender, const FString& _Message)
{
	UChatMessageWidget* Row = AcquireRow();
	if (!IsValid(Row)) { return; }

	uint64 SteamId = 0;
	UChatAvatarSubsystem::GetSteamId64(_Sender, SteamId);

	UTexture2D* Avatar = nullptr;
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UChatAvatarSubsystem* Avatars = GameInstance->GetSubsystem<UChatAvatarSubsystem>())
		{
			Avatar = Avatars->FindOrRequestAvatar(_Sender);
		}
	}

	Row->SetPlayerMessage(SteamId, FindSenderName(_Sender), _Message, Avatar);
	ShowNewRow(Row);
}

void UChatWidget::AddSystemMessage(const FString& _Message)
{
	UChatMessageWidget* Row = AcquireRow();
	if (!IsValid(Row)) { return; }

	Row->SetSystemMessage(_Message);
	ShowNewRow(Row);
}

void UChatWidget::SetFocused(bool _bFocused)
{
	bFocused = _bFocused;

	if (IsValid(InputBar))
	{
		InputBar->SetVisibility(bFocused ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}

	if (IsValid(ChatFeed))
	{
		// Visible while focused so the wheel can scroll it; otherwise the mouse
		// goes straight through to the game
		ChatFeed->SetVisibility(bFocused ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
		ChatFeed->SetScrollBarVisibility(bFocused ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		ChatFeed->ScrollToEnd();
	}

	if (bFocused)
	{
		for (const FChatFeedRow& Row : Rows)
		{
			if (!IsValid(Row.Widget)) { continue; }

			Row.Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
			Row.Widget->SetRenderOpacity(1.f);
		}
	}
	else
	{
		// Straight away rather than on the next tick, so lines older than the
		// limit vanish as chat closes instead of flashing for a frame
		UpdateFade();
	}
}

UWidget* UChatWidget::GetInputWidget() const
{
	return ChatInput;
}

UChatMessageWidget* UChatWidget::AcquireRow()
{
	if (!IsValid(ChatFeed))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UChatWidget: no ChatFeed. The WBP needs a ScrollBox named 'ChatFeed'."));
		return nullptr;
	}

	const int32 MaxRows = UChatSettings::Get().MaxFeedRows;

	if (Rows.Num() >= MaxRows && Rows.Num() > 0)
	{
		UChatMessageWidget* Oldest = Rows[0].Widget;
		Rows.RemoveAt(0);

		if (IsValid(Oldest))
		{
			ChatFeed->RemoveChild(Oldest);
			return Oldest;
		}
	}

	if (!IsValid(MessageWidgetClass))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UChatWidget: MessageWidgetClass is unset. Set it to WBP_ChatMessage in WBP_Chat's Class Defaults."));
		return nullptr;
	}

	APlayerController* OwningPlayer = GetOwningPlayer();
	if (!IsValid(OwningPlayer)) { return nullptr; }

	return CreateWidget<UChatMessageWidget>(OwningPlayer, MessageWidgetClass);
}

void UChatWidget::ShowNewRow(UChatMessageWidget* _Row)
{
	// Appended, so the newest line is at the bottom and the rest are pushed up
	ChatFeed->AddChild(_Row);

	FChatFeedRow& Entry = Rows.AddDefaulted_GetRef();
	Entry.Widget = _Row;
	Entry.ArrivalTime = FPlatformTime::Seconds();

	const bool bHidden = DisplayMode == EChatDisplayMode::WhileTyping && !bFocused;
	_Row->SetVisibility(bHidden ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	_Row->SetRenderOpacity(1.f);

	ChatFeed->ScrollToEnd();
}

void UChatWidget::SetDisplayMode(EChatDisplayMode _Mode)
{
	DisplayMode = _Mode;

	SetVisibility(DisplayMode == EChatDisplayMode::Off ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);

	if (!bFocused)
	{
		UpdateFade();
	}
}

void UChatWidget::UpdateFade()
{
	// Lines only show while typing, so unfocused every row stays down
	if (DisplayMode == EChatDisplayMode::WhileTyping)
	{
		for (const FChatFeedRow& Row : Rows)
		{
			if (IsValid(Row.Widget) && Row.Widget->GetVisibility() != ESlateVisibility::Collapsed)
			{
				Row.Widget->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		return;
	}

	const UChatSettings& Settings = UChatSettings::Get();
	const double Now = FPlatformTime::Seconds();

	// Newest first. Rows arrive in order, so the first one found already
	// expired and collapsed means every older one is too.
	for (int32 Index = Rows.Num() - 1; Index >= 0; --Index)
	{
		UChatMessageWidget* Row = Rows[Index].Widget;
		if (!IsValid(Row)) { continue; }

		const double Age = Now - Rows[Index].ArrivalTime;

		if (Age >= Settings.MessageVisibleSeconds)
		{
			if (Row->GetVisibility() == ESlateVisibility::Collapsed) { break; }

			Row->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const double Remaining = Settings.MessageVisibleSeconds - Age;
		const float Opacity = Settings.MessageFadeSeconds > 0.f
			? FMath::Clamp(static_cast<float>(Remaining / Settings.MessageFadeSeconds), 0.f, 1.f)
			: 1.f;

		Row->SetVisibility(ESlateVisibility::HitTestInvisible);
		Row->SetRenderOpacity(Opacity);
	}
}

FString UChatWidget::FindSenderName(const FUniqueNetIdRepl& _Sender) const
{
	if (const UWorld* World = GetWorld())
	{
		if (const AGameStateBase* GameState = World->GetGameState())
		{
			for (const APlayerState* PlayerState : GameState->PlayerArray)
			{
				if (IsValid(PlayerState) && PlayerState->GetUniqueId() == _Sender)
				{
					return PlayerState->GetPlayerName();
				}
			}
		}
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UChatAvatarSubsystem* Avatars = GameInstance->GetSubsystem<UChatAvatarSubsystem>())
		{
			const FString SteamName = Avatars->FindSteamName(_Sender);
			if (!SteamName.IsEmpty()) { return SteamName; }
		}
	}

	return TEXT("Unknown");
}

void UChatWidget::HandleAvatarReady(uint64 _SteamId, UTexture2D* _Avatar)
{
	for (const FChatFeedRow& Row : Rows)
	{
		if (IsValid(Row.Widget) && Row.Widget->GetSenderSteamId() == _SteamId)
		{
			Row.Widget->SetAvatar(_Avatar);
		}
	}
}

void UChatWidget::HandleInputChanged(const FText& _Text)
{
	const int32 MaxLength = UChatSettings::Get().MaxMessageLength;

	const FString& Text = _Text.ToString();
	if (Text.Len() > MaxLength && IsValid(ChatInput))
	{
		ChatInput->SetText(FText::FromString(Text.Left(MaxLength)));
	}
}

void UChatWidget::HandleInputCommitted(const FText& _Text, ETextCommit::Type _CommitMethod)
{
	if (!bFocused || _CommitMethod != ETextCommit::OnUserMovedFocus) { return; }

	// Next tick, since the focus change that caused this is still under way
	UWorld* World = GetWorld();
	if (World == nullptr) { return; }

	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (bFocused && IsValid(ChatInput))
		{
			ChatInput->SetKeyboardFocus();
		}
	}));
}
