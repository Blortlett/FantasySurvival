// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingHealthWidget.h"

#include "BuildingPiece.h"
#include "BuildingPieceAsset.h"
#include "BuildingSettings.h"
#include "HammerItemData.h"
#include "HealthComponent.h"
#include "PlayerCharacter.h"
#include "PlayerCharacterController.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UBuildingHealthWidget::ApplyViewportLayout()
{
	// Size first: SetDesiredSizeInViewport also resets the anchors to the
	// top-left corner, so the anchors are set after it
	SetDesiredSizeInViewport(PanelSize);
	SetAnchorsInViewport(FAnchors(ScreenPosition.X, ScreenPosition.Y));
	SetAlignmentInViewport(FVector2D(0.5, 0.5));
}

void UBuildingHealthWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// One line, cut off with an ellipsis at the panel's edge. Set here rather
	// than in NativeConstruct so the designer preview shows the same.
	if (IsValid(PieceNameText))
	{
		PieceNameText->SetAutoWrapText(false);
		PieceNameText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	}
}

void UBuildingHealthWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsValid(PieceNameText) || !IsValid(HealthBar))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UBuildingHealthWidget: the WBP needs a TextBlock named 'PieceNameText' ")
			TEXT("and a ProgressBar named 'HealthBar'."));
		return;
	}

	SetVisibility(ESlateVisibility::Collapsed);

	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimer, this, &UBuildingHealthWidget::Refresh, RefreshInterval, /*bLoop=*/ true);

	Refresh();
}

void UBuildingHealthWidget::NativeDestruct()
{
	GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);

	Super::NativeDestruct();
}

void UBuildingHealthWidget::Refresh()
{
	ABuildingPiece* Piece = FindPieceInView();
	UHealthComponent* Health = IsValid(Piece) ? Piece->GetHealthComponent() : nullptr;

	if (!IsValid(Health))
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const float Current = FMath::Max(Health->GetHealth(), 0.0f);
	const float Max = Health->GetMaxHealth();

	PieceNameText->SetText(MakePieceName(Piece));
	HealthBar->SetPercent(Max > 0.0f ? FMath::Clamp(Current / Max, 0.0f, 1.0f) : 0.0f);

	if (IsValid(HealthText))
	{
		HealthText->SetText(FText::Format(
			NSLOCTEXT("BuildingHealth", "HealthFormat", "{0} / {1}"),
			FText::AsNumber(FMath::CeilToInt(Current)),
			FText::AsNumber(FMath::RoundToInt(Max))));
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
}

ABuildingPiece* UBuildingHealthWidget::FindPieceInView() const
{
	const APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
	if (!IsValid(Controller) || Controller->IsAnyPanelOpen()) { return nullptr; }

	// The pawn arrives after the HUD on a client and goes away on death, so it
	// is looked up every time rather than cached
	const APlayerCharacter* Character = Cast<APlayerCharacter>(Controller->GetPawn());
	if (!IsValid(Character) || Character->IsDead()) { return nullptr; }

	const UEquippableItemData* Item = Character->GetEquippedItem();
	if (Item == nullptr || !Item->IsA<UHammerItemData>()) { return nullptr; }

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);

	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * UBuildingSettings::Get().HealthReadoutRange;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BuildingHealthTrace), /*bTraceComplex=*/ false, Character);

	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, TraceEnd, ECC_Visibility, QueryParams))
	{
		return nullptr;
	}

	return Cast<ABuildingPiece>(Hit.GetActor());
}

FText UBuildingHealthWidget::MakePieceName(const ABuildingPiece* _Piece)
{
	const UBuildingPieceAsset* Asset = _Piece->GetAsset();
	if (!IsValid(Asset)) { return FText::GetEmpty(); }

	const int32 Tier = _Piece->GetTier();
	const FText TierName = Asset->Tiers.IsValidIndex(Tier) ? Asset->Tiers[Tier].DisplayName : FText::GetEmpty();

	if (TierName.IsEmpty()) { return Asset->DisplayName; }

	return FText::Format(NSLOCTEXT("BuildingHealth", "PieceNameFormat", "{0} {1}"), TierName, Asset->DisplayName);
}
