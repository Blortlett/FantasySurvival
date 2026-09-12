// Fill out your copyright notice in the Description page of Project Settings.


#include "ColdIndicatorWidget.h"

#include "PlayerCharacter.h"
#include "VitalsComponent.h"

#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UColdIndicatorWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsValid(ColdText))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UColdIndicatorWidget: no ColdText. The WBP needs a TextBlock named ")
			TEXT("'ColdText' for the warning to have anywhere to print."));
		return;
	}

	// Hidden until the first refresh says otherwise, so a warm player never sees
	// the panel flash up on the frame the HUD is built
	SetVisibility(ESlateVisibility::Collapsed);

	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimer, this, &UColdIndicatorWidget::Refresh, RefreshInterval, /*bLoop=*/ true);

	Refresh();
}

void UColdIndicatorWidget::NativeDestruct()
{
	GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);

	Super::NativeDestruct();
}

void UColdIndicatorWidget::Refresh()
{
	// The pawn arrives after the HUD on a client, and goes away again on death,
	// so it is looked up every time rather than cached
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwningPlayerPawn());
	UVitalsComponent* Vitals = IsValid(Player) ? Player->GetVitalsComponent() : nullptr;

	if (!IsValid(Vitals) || !Vitals->IsCold())
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// Rounded rather than truncated, so the reading crosses to the next degree
	// halfway through it instead of sitting on the warmer number the whole way
	const int32 Degrees = FMath::RoundToInt(Vitals->GetTemperature());

	ColdText->SetText(FText::Format(ColdFormat, FText::AsNumber(Degrees)));

	SetVisibility(ESlateVisibility::HitTestInvisible);
}
