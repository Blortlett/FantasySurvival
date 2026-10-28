// Fill out your copyright notice in the Description page of Project Settings.


#include "RuneAmmoWidget.h"

#include "AttackTypeData.h"
#include "MagicTypes.h"
#include "PlayerCharacter.h"
#include "RuneItemData.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

void URuneAmmoWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsValid(RuneIcon) || !IsValid(RuneCountText))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("URuneAmmoWidget: the WBP needs an Image named 'RuneIcon' and a ")
			TEXT("TextBlock named 'RuneCountText'."));
		return;
	}

	// Hidden until the first refresh says otherwise, so an empty-handed player
	// never sees the panel flash up on the frame the HUD is built
	SetVisibility(ESlateVisibility::Collapsed);

	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimer, this, &URuneAmmoWidget::Refresh, RefreshInterval, /*bLoop=*/ true);

	Refresh();
}

void URuneAmmoWidget::NativeDestruct()
{
	GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);

	Super::NativeDestruct();
}

void URuneAmmoWidget::Refresh()
{
	// The pawn arrives after the HUD on a client, so it is looked up every time
	// rather than cached
	const APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwningPlayerPawn());
	const UAttackTypeData* Attack = IsValid(Player) ? Player->GetCastAttack(ECastSlot::Primary) : nullptr;
	const URuneItemData* Rune = IsValid(Attack) ? Attack->CostRune.Get() : nullptr;

	if (!IsValid(Rune))
	{
		ShownRune = nullptr;
		ShownCount = INDEX_NONE;
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const int32 Count = Player->CountCarriedRunes(Rune);

	if (ShownRune.Get() != Rune)
	{
		RuneIcon->SetBrushFromSoftTexture(Rune->Icon);
		ShownRune = Rune;
	}

	if (ShownCount != Count)
	{
		RuneCountText->SetText(FText::AsNumber(Count));
		ShownCount = Count;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
}
