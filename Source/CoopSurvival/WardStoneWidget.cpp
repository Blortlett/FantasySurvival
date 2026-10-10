// Fill out your copyright notice in the Description page of Project Settings.


#include "WardStoneWidget.h"
#include "PlayerCharacterController.h"
#include "WardStone.h"

#include "Components/Button.h"

void UWardStoneWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (IsValid(ClearButton))
    {
        ClearButton->OnClicked.AddUniqueDynamic(this, &UWardStoneWidget::HandleClearClicked);
    }

    if (IsValid(DeauthorizeButton))
    {
        DeauthorizeButton->OnClicked.AddUniqueDynamic(this, &UWardStoneWidget::HandleDeauthorizeClicked);
    }
}

void UWardStoneWidget::SetContainerActor(AActor* _Container)
{
    WardStone = Cast<AWardStone>(_Container);
}

void UWardStoneWidget::HandleClearClicked()
{
    APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
    if (!WardStone.IsValid() || !IsValid(Controller)) { return; }

    Controller->Server_ClearWardAuthorization(WardStone.Get());
}

void UWardStoneWidget::HandleDeauthorizeClicked()
{
    APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
    if (!WardStone.IsValid() || !IsValid(Controller)) { return; }

    Controller->Server_DeauthorizeWard(WardStone.Get());
}
