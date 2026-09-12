// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PickupNotificationListWidget.generated.h"

class UPickupNotificationWidget;
class UVerticalBox;
class UItemDefinition;

/**
 * One notification currently on screen, and the timer that takes it away again.
 *
 * A struct rather than two parallel arrays so an entry can only ever be retired
 * with its own timer.
 */
USTRUCT()
struct FPickupNotificationEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UPickupNotificationWidget> Widget = nullptr;

	FTimerHandle ExpiryTimer;
};

/**
 * The stack of pickup notifications in the bottom-right corner, and the pool the
 * rows come out of.
 *
 * Notifications are appended to a vertical box anchored to the bottom of the
 * screen, so the newest is the bottom child and the older ones are pushed up by
 * the layout rather than by any positioning code here.
 *
 * Rows are never destroyed. A retired one is unparented and dropped back in the
 * pool, so the pool tops out at MaxVisibleNotifications widgets for the whole
 * session and a burst of pickups allocates nothing.
 *
 * Client side, one per local player. Fed by
 * APlayerCharacterController::Client_ShowPickupNotification.
 */
UCLASS()
class COOPSURVIVAL_API UPickupNotificationListWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Puts a new notification at the bottom of the stack, retiring the oldest
	// first if the screen is already full. Ignores a grant of nothing.
	UFUNCTION(BlueprintCallable, Category = "Pickup Notification")
	void AddNotification(UItemDefinition* _ItemDef, int32 _Quantity, int32 _NewTotal);

protected:
	// Anchor this bottom-right with alignment (1, 1) and size-to-content on.
	// Appending to it is what puts the newest entry at the bottom.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> NotificationBox;

	// Assign WBP_PickupNotification here
	UPROPERTY(EditDefaultsOnly, Category = "Pickup Notification")
	TSubclassOf<UPickupNotificationWidget> NotificationWidgetClass;

	// How long one notification stays up, measured from when it appears
	UPROPERTY(EditDefaultsOnly, Category = "Pickup Notification", meta = (ClampMin = "0.1"))
	float DisplayDuration = 4.0f;

	// A pickup arriving with this many already up retires the oldest
	UPROPERTY(EditDefaultsOnly, Category = "Pickup Notification", meta = (ClampMin = "1"))
	int32 MaxVisibleNotifications = 3;

private:
	// Oldest first, so the one to push out is always element 0
	UPROPERTY()
	TArray<FPickupNotificationEntry> ActiveNotifications;

	// Retired rows, waiting to be used again
	UPROPERTY()
	TArray<TObjectPtr<UPickupNotificationWidget>> Pool;

	// Takes a row from the pool, or builds one if the pool is empty
	UPickupNotificationWidget* AcquireWidget();

	// Unparents the entry, clears its timer and returns the row to the pool.
	// The single exit for both expiry and being pushed off the bottom.
	void RetireNotification(int32 _ActiveIndex);

	// Bound to each entry's expiry timer. Takes the widget rather than an index
	// because the array shifts every time something ahead of it retires.
	void HandleNotificationExpired(UPickupNotificationWidget* _Widget);
};
