// Fill out your copyright notice in the Description page of Project Settings.


#include "CraftingLevelWidget.h"

#include "BuildingSubsystem.h"

#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

void UCraftingLevelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsValid(LevelText))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UCraftingLevelWidget: no LevelText. The WBP needs a TextBlock named ")
			TEXT("'LevelText' for the level to have anywhere to print."));
		return;
	}

	LevelText->SetColorAndOpacity(LevelColor);

	// Hidden until the first refresh says otherwise
	SetVisibility(ESlateVisibility::Collapsed);

	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimer, this, &UCraftingLevelWidget::Refresh, RefreshInterval, /*bLoop=*/ true);

	Refresh();
}

void UCraftingLevelWidget::NativeDestruct()
{
	GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);

	Super::NativeDestruct();
}

void UCraftingLevelWidget::Refresh()
{
	// The pawn arrives after the HUD on a client and goes away on death, so it
	// is looked up every time rather than cached
	const APawn* Pawn = GetOwningPlayerPawn();
	const UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>();

	const int32 Level = (IsValid(Pawn) && Subsystem != nullptr)
		? Subsystem->GetWorkbenchLevelAt(Pawn->GetActorLocation())
		: 0;

	if (Level <= 0)
	{
		ShownLevel = 0;
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (Level != ShownLevel)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Level"), Level);
		LevelText->SetText(FText::Format(LevelFormat, Args));
		ShownLevel = Level;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
}
