// Fill out your copyright notice in the Description page of Project Settings.


#include "PickupNotificationListWidget.h"

#include "ItemDefinition.h"
#include "PickupNotificationWidget.h"

#include "Components/VerticalBox.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UPickupNotificationListWidget::AddNotification(UItemDefinition* _ItemDef, int32 _Quantity, int32 _NewTotal)
{
	if (!IsValid(_ItemDef) || _Quantity <= 0) { return; }

	if (!IsValid(NotificationBox))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPickupNotificationListWidget: no NotificationBox. The WBP needs a VerticalBox named ")
			TEXT("'NotificationBox' for notifications to have anywhere to go."));
		return;
	}

	// Room is made before the new row is built, so the cap counts what the
	// player ends up looking at rather than what was there a moment ago
	while (ActiveNotifications.Num() >= MaxVisibleNotifications && ActiveNotifications.Num() > 0)
	{
		RetireNotification(0);
	}

	UPickupNotificationWidget* Widget = AcquireWidget();
	if (!IsValid(Widget)) { return; }

	Widget->SetPickupData(_ItemDef->DisplayName, _Quantity, _NewTotal);

	// Appended, so this lands at the bottom of the box and everything already up
	// is pushed towards the top of the screen
	NotificationBox->AddChildToVerticalBox(Widget);

	FPickupNotificationEntry& Entry = ActiveNotifications.AddDefaulted_GetRef();
	Entry.Widget = Widget;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			Entry.ExpiryTimer,
			FTimerDelegate::CreateUObject(this, &UPickupNotificationListWidget::HandleNotificationExpired, Widget),
			DisplayDuration,
			/*bLoop=*/ false);
	}
}

UPickupNotificationWidget* UPickupNotificationListWidget::AcquireWidget()
{
	if (Pool.Num() > 0)
	{
		return Pool.Pop();
	}

	if (!IsValid(NotificationWidgetClass))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPickupNotificationListWidget: NotificationWidgetClass is unset. Set it to ")
			TEXT("WBP_PickupNotification in the list widget's Class Defaults."));
		return nullptr;
	}

	// Owned by the player rather than by this widget, so a row keeps its player
	// context and can be built before this widget is on screen
	APlayerController* OwningPlayer = GetOwningPlayer();
	if (!IsValid(OwningPlayer)) { return nullptr; }

	return CreateWidget<UPickupNotificationWidget>(OwningPlayer, NotificationWidgetClass);
}

void UPickupNotificationListWidget::RetireNotification(int32 _ActiveIndex)
{
	if (!ActiveNotifications.IsValidIndex(_ActiveIndex)) { return; }

	FPickupNotificationEntry& Entry = ActiveNotifications[_ActiveIndex];

	// Cleared explicitly — the expiry path arrives here with its own timer
	// already spent, but being pushed off the bottom does not
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Entry.ExpiryTimer);
	}

	if (IsValid(Entry.Widget))
	{
		Entry.Widget->RemoveFromParent();
		Pool.Add(Entry.Widget);
	}

	ActiveNotifications.RemoveAt(_ActiveIndex);
}

void UPickupNotificationListWidget::HandleNotificationExpired(UPickupNotificationWidget* _Widget)
{
	const int32 Index = ActiveNotifications.IndexOfByPredicate(
		[_Widget](const FPickupNotificationEntry& Entry) { return Entry.Widget == _Widget; });

	if (Index != INDEX_NONE)
	{
		RetireNotification(Index);
	}
}
