// Fill out your copyright notice in the Description page of Project Settings.


#include "ChatMessageWidget.h"

#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Engine/Texture2D.h"

void UChatMessageWidget::SetPlayerMessage(uint64 _SenderSteamId, const FString& _SenderName, const FString& _Message, UTexture2D* _Avatar)
{
	SenderSteamId = _SenderSteamId;

	if (IsValid(AvatarImage))
	{
		AvatarImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	SetAvatar(_Avatar);

	if (IsValid(MessageText))
	{
		const FString Markup = FString::Printf(TEXT("<Name>%s</>: %s"),
			*EscapeRichText(_SenderName), *EscapeRichText(_Message));
		MessageText->SetText(FText::FromString(Markup));
	}
}

void UChatMessageWidget::SetSystemMessage(const FString& _Message)
{
	SenderSteamId = 0;

	// Hidden rather than collapsed, so a system line's text starts where every
	// other line's does
	if (IsValid(AvatarImage))
	{
		AvatarImage->SetVisibility(ESlateVisibility::Hidden);
	}

	if (IsValid(MessageText))
	{
		MessageText->SetText(FText::FromString(FString::Printf(TEXT("<System>%s</>"), *EscapeRichText(_Message))));
	}
}

void UChatMessageWidget::SetAvatar(UTexture2D* _Avatar)
{
	if (!IsValid(AvatarImage)) { return; }

	UTexture2D* Texture = IsValid(_Avatar) ? _Avatar : PlaceholderAvatar.Get();

	// The size is kept from the WBP, so a 64px Steam avatar and a placeholder
	// of any size draw the same
	if (IsValid(Texture))
	{
		AvatarImage->SetBrushFromTexture(Texture, /*bMatchSize=*/ false);
		AvatarImage->SetColorAndOpacity(FLinearColor::White);
	}
	else
	{
		// No placeholder set: a plain grey square, rather than keeping the
		// last sender's avatar on a reused row
		AvatarImage->SetBrushResourceObject(nullptr);
		AvatarImage->SetColorAndOpacity(FLinearColor(0.2f, 0.2f, 0.2f, 0.8f));
	}
}

FString UChatMessageWidget::EscapeRichText(const FString& _Text)
{
	FString Escaped;
	Escaped.Reserve(_Text.Len());

	// The same four sequences FDefaultRichTextMarkupParser turns back into
	// characters. Ampersand has to be among them, or a typed "&lt;" would come
	// out as "<".
	for (const TCHAR Char : _Text)
	{
		switch (Char)
		{
		case TCHAR('&'): Escaped += TEXT("&amp;"); break;
		case TCHAR('"'): Escaped += TEXT("&quot;"); break;
		case TCHAR('<'): Escaped += TEXT("&lt;"); break;
		case TCHAR('>'): Escaped += TEXT("&gt;"); break;
		default: Escaped.AppendChar(Char); break;
		}
	}

	return Escaped;
}
