// Fill out your copyright notice in the Description page of Project Settings.


#include "ContainerInventoryComponent.h"

UContainerInventoryComponent::UContainerInventoryComponent()
{
    // Half a player's backpack. Chests that want a different size override this
    // in their own Blueprint defaults.
    NumSlots = 12;
}

bool UContainerInventoryComponent::CanBeAccessedBy(const AActor* _Requester) const
{
    const AActor* ContainerActor = GetOwner();
    if (!IsValid(_Requester) || !IsValid(ContainerActor)) { return false; }

    const bool bIsViewer = Viewers.ContainsByPredicate([_Requester](const TWeakObjectPtr<AActor>& Viewer)
    {
        return Viewer.Get() == _Requester;
    });

    if (!bIsViewer) { return false; }

    // Registered, but wandered off since. The panel can still be up on their
    // screen, so distance is what actually ends the transaction.
    const float ReachSquared = FMath::Square(MaxUseDistance);
    return FVector::DistSquared(ContainerActor->GetActorLocation(), _Requester->GetActorLocation()) <= ReachSquared;
}

bool UContainerInventoryComponent::CanTransferFrom(const UInventoryComponent* SourceInventory) const
{
    // Covers anything sharing our owner, which for a container means one of its
    // own inventories rather than a player's
    if (Super::CanTransferFrom(SourceInventory)) { return true; }

    if (!bAcceptsDeposits || !IsValid(SourceInventory)) { return false; }

    // Distance check the inventory ensure transfer is legal
    return CanBeAccessedBy(SourceInventory->GetOwner());
}

void UContainerInventoryComponent::AddViewer(AActor* _Viewer)
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(_Viewer)) { return; }

    // Clears this viewer's old entry along with anything that has since been
    // destroyed, so the list doesn't grow across a session
    Viewers.RemoveAll([_Viewer](const TWeakObjectPtr<AActor>& Viewer)
    {
        return !Viewer.IsValid() || Viewer.Get() == _Viewer;
    });

    Viewers.Add(_Viewer);
}

void UContainerInventoryComponent::RemoveViewer(AActor* _Viewer)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }

    Viewers.RemoveAll([_Viewer](const TWeakObjectPtr<AActor>& Viewer)
    {
        return !Viewer.IsValid() || Viewer.Get() == _Viewer;
    });
}

bool UContainerInventoryComponent::HasViewers() const
{
    return Viewers.ContainsByPredicate([](const TWeakObjectPtr<AActor>& Viewer)
    {
        return Viewer.IsValid();
    });
}
