// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildPrivilegeWidget.h"

#include "BuildingPlanItemData.h"
#include "BuildingSubsystem.h"
#include "HammerItemData.h"
#include "PlayerCharacter.h"

#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

void UBuildPrivilegeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsValid(PrivilegeText))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UBuildPrivilegeWidget: no PrivilegeText. The WBP needs a TextBlock named ")
			TEXT("'PrivilegeText' for the privilege to have anywhere to print."));
		return;
	}

	// Hidden until the first refresh says otherwise
	SetVisibility(ESlateVisibility::Collapsed);

	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimer, this, &UBuildPrivilegeWidget::Refresh, RefreshInterval, /*bLoop=*/ true);

	Refresh();
}

void UBuildPrivilegeWidget::NativeDestruct()
{
	GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);

	Super::NativeDestruct();
}

void UBuildPrivilegeWidget::Refresh()
{
	// The pawn arrives after the HUD on a client and goes away on death, so it
	// is looked up every time rather than cached
	const APawn* Pawn = GetOwningPlayerPawn();
	const UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>();

	const EBuildPrivilege Privilege = (IsValid(Pawn) && Subsystem != nullptr)
		? Subsystem->GetBuildPrivilege(Pawn->GetPlayerState(), Pawn->GetActorLocation())
		: EBuildPrivilege::None;

	const bool bAuthorized = Privilege == EBuildPrivilege::Authorized;

	// Blocked is only news to a player who is holding something to build with
	const bool bShow = bAuthorized
		|| (Privilege == EBuildPrivilege::Blocked && IsHoldingBuildTool(Pawn));

	if (!bShow)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	PrivilegeText->SetText(bAuthorized ? AuthorizedText : BlockedText);
	PrivilegeText->SetColorAndOpacity(bAuthorized ? AuthorizedColor : BlockedColor);

	SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UBuildPrivilegeWidget::IsHoldingBuildTool(const APawn* _Pawn)
{
	const APlayerCharacter* Character = Cast<APlayerCharacter>(_Pawn);
	const UEquippableItemData* Item = Character != nullptr ? Character->GetEquippedItem() : nullptr;

	return Item != nullptr && (Item->IsA<UBuildingPlanItemData>() || Item->IsA<UHammerItemData>());
}
