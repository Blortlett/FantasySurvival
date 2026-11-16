// Fill out your copyright notice in the Description page of Project Settings.


#include "RadialMenuComponent.h"

#include "GameFramework/PlayerController.h"

URadialMenuComponent::URadialMenuComponent()
{
    // Nothing here runs per frame. The pointer moves on input and the ring is
    // rebuilt on open.
    PrimaryComponentTick.bCanEverTick = false;
}

void URadialMenuComponent::EndPlay(const EEndPlayReason::Type _Reason)
{
    // A controller torn down with the ring up would otherwise leave the widget
    // in the viewport
    if (bIsOpen)
    {
        CloseMenu(false);
    }

    Super::EndPlay(_Reason);
}

APlayerController* URadialMenuComponent::GetOwningController() const
{
    return Cast<APlayerController>(GetOwner());
}

URadialMenuWidget* URadialMenuComponent::GetOrCreateMenuWidget()
{
    if (IsValid(MenuWidget)) { return MenuWidget; }

    if (!IsValid(MenuWidgetClass))
    {
        UE_LOG(LogTemp, Warning, TEXT("URadialMenuComponent on %s has no MenuWidgetClass set."),
            *GetNameSafe(GetOwner()));

        return nullptr;
    }

    // A listen server owns a controller for every remote client, and those have
    // no viewport of their own to draw into
    APlayerController* OwningController = GetOwningController();
    if (!IsValid(OwningController) || !OwningController->IsLocalController()) { return nullptr; }

    MenuWidget = CreateWidget<URadialMenuWidget>(OwningController, MenuWidgetClass);
    if (!IsValid(MenuWidget)) { return nullptr; }

    MenuWidget->OnOptionChosen.AddUniqueDynamic(this, &URadialMenuComponent::HandleOptionChosen);

    // In the viewport for the rest of the session and collapsed until it is
    // wanted, so opening the ring costs a visibility change and nothing else
    MenuWidget->AddToViewport(WidgetZOrder);
    MenuWidget->SetVisibility(ESlateVisibility::Collapsed);

    return MenuWidget;
}

bool URadialMenuComponent::OpenMenu(const TArray<FRadialMenuOption>& _Options)
{
    if (bIsOpen) { return false; }

    if (_Options.Num() == 0) { return false; }

    URadialMenuWidget* Widget = GetOrCreateMenuWidget();
    if (!IsValid(Widget)) { return false; }

    // Set before the pointer is centred — SetOptions re-centres it anyway, and
    // this is the only place the ring's contents are decided
    Widget->SetOptions(_Options);

    // HitTestInvisible: the ring is driven by the virtual pointer, so taking
    // the mouse would only fight whatever else is on screen
    Widget->SetVisibility(ESlateVisibility::HitTestInvisible);

    bIsOpen = true;

    return true;
}

void URadialMenuComponent::CloseMenu(bool _bCommitSelection)
{
    if (!bIsOpen) { return; }

    // Cleared first so that anything the choice triggers — another menu, a
    // panel, a pawn swap — sees the ring already down
    bIsOpen = false;

    if (IsValid(MenuWidget))
    {
        MenuWidget->SetVisibility(ESlateVisibility::Collapsed);

        if (_bCommitSelection)
        {
            MenuWidget->CommitSelection();
        }
    }
}

bool URadialMenuComponent::ConfirmSelection()
{
    if (!bIsOpen || !IsValid(MenuWidget)) { return false; }

    if (MenuWidget->GetSelectedIndex() == INDEX_NONE) { return false; }

    CloseMenu(true);

    return true;
}

bool URadialMenuComponent::ConsumeLookInput(const FVector2D& _LookDelta)
{
    if (!bIsOpen || !IsValid(MenuWidget)) { return false; }

    const float YScale = bInvertPointerY ? -PointerSensitivity : PointerSensitivity;

    MenuWidget->AddPointerDelta(FVector2D(_LookDelta.X * PointerSensitivity, _LookDelta.Y * YScale));

    return true;
}

bool URadialMenuComponent::ConsumeAnalogInput(const FVector2D& _Axes)
{
    if (!bIsOpen || !IsValid(MenuWidget)) { return false; }

    const float YScale = bInvertPointerY ? -1.f : 1.f;

    // Scaled to the ring so that a stick pushed to its edge reaches the options
    // and a centred one sits in the dead zone
    const float Radius = MenuWidget->GetLayout().Radius;

    MenuWidget->SetPointerOffset(FVector2D(_Axes.X * Radius, _Axes.Y * Radius * YScale));

    return true;
}

void URadialMenuComponent::HandleOptionChosen(int32 _OptionIndex, const FRadialMenuOption& _Option)
{
    OnOptionChosen.Broadcast(_OptionIndex, _Option);
}
