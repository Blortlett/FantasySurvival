// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingComponent.h"
#include "BuildingSubsystem.h"
#include "CraftingCatalog.h"
#include "CraftingRecipe.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

UCraftingComponent::UCraftingComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = false;
}

void UCraftingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UCraftingComponent, Queue, COND_OwnerOnly);
}

void UCraftingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(UnitTimer);
    }

    Super::EndPlay(EndPlayReason);
}

APlayerCharacter* UCraftingComponent::GetPlayer() const
{
    return Cast<APlayerCharacter>(GetOwner());
}

double UCraftingComponent::GetServerTime() const
{
    const UWorld* World = GetWorld();
    if (!World) { return 0.0; }

    const AGameStateBase* GameState = World->GetGameState();
    return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

TMap<UItemDefinition*, int32> UCraftingComponent::GetTotalCost(const UCraftingRecipe& _Recipe, int32 _Amount)
{
    TMap<UItemDefinition*, int32> Cost;

    for (const FCraftingIngredient& Ingredient : _Recipe.Ingredients)
    {
        if (!Ingredient.Item || Ingredient.Quantity <= 0) { continue; }

        Cost.FindOrAdd(Ingredient.Item) += Ingredient.Quantity * _Amount;
    }

    return Cost;
}

int32 UCraftingComponent::CountCarried(const UItemDefinition* _ItemDef) const
{
    const APlayerCharacter* Player = GetPlayer();
    return Player ? Player->CountCarriedItem(_ItemDef) : 0;
}

int32 UCraftingComponent::GetMaxAffordable(const UCraftingRecipe* _Recipe) const
{
    if (!_Recipe || !_Recipe->IsValidRecipe()) { return 0; }

    int32 Affordable = MaxCraftAmount;

    for (const TPair<UItemDefinition*, int32>& Cost : GetTotalCost(*_Recipe, 1))
    {
        Affordable = FMath::Min(Affordable, CountCarried(Cost.Key) / Cost.Value);
    }

    return Affordable;
}

int32 UCraftingComponent::GetAvailableWorkbenchLevel() const
{
    const AActor* Owner = GetOwner();
    const UWorld* World = GetWorld();
    if (!Owner || !World) { return 0; }

    const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
    return Subsystem ? Subsystem->GetWorkbenchLevelAt(Owner->GetActorLocation()) : 0;
}

bool UCraftingComponent::MeetsWorkbenchRequirement(const UCraftingRecipe* _Recipe) const
{
    if (!_Recipe) { return false; }

    // Only levels 1 to 3 ask for a workbench
    if (_Recipe->WorkbenchLevel <= 0) { return true; }

    return GetAvailableWorkbenchLevel() >= _Recipe->WorkbenchLevel;
}

float UCraftingComponent::GetUnitTimeRemaining(const FCraftingQueueEntry& _Entry) const
{
    if (_Entry.UnitEndTime <= 0.0) { return 0.0f; }

    return static_cast<float>(FMath::Max(0.0, _Entry.UnitEndTime - GetServerTime()));
}

bool UCraftingComponent::Server_QueueCraft_Validate(int32 RecipeIndex, int32 Amount)
{
    return RecipeIndex >= 0 && Amount > 0;
}

void UCraftingComponent::Server_QueueCraft_Implementation(int32 RecipeIndex, int32 Amount)
{
    APlayerCharacter* Player = GetPlayer();
    if (!Player || Player->IsDead() || !Catalog) { return; }

    UCraftingRecipe* Recipe = Catalog->Get(RecipeIndex);
    if (!Recipe || !Recipe->IsValidRecipe()) { return; }

    if (IsQueueFull()) { return; }

    // Checked once, here. A craft already queued keeps running if the player
    // walks away from the bench or the bench is destroyed.
    if (!MeetsWorkbenchRequirement(Recipe)) { return; }

    Amount = FMath::Clamp(Amount, 1, MaxCraftAmount);

    const TMap<UItemDefinition*, int32> Cost = GetTotalCost(*Recipe, Amount);

    // Every ingredient is checked before any is spent
    for (const TPair<UItemDefinition*, int32>& Ingredient : Cost)
    {
        if (Player->CountCarriedItem(Ingredient.Key) < Ingredient.Value) { return; }
    }

    for (const TPair<UItemDefinition*, int32>& Ingredient : Cost)
    {
        Player->SpendCarriedItem(Ingredient.Key, Ingredient.Value);
    }

    FCraftingQueueEntry& Entry = Queue.AddDefaulted_GetRef();
    Entry.EntryId = NextEntryId++;
    Entry.Recipe = Recipe;
    Entry.UnitsRemaining = Amount;

    if (Queue.Num() == 1)
    {
        StartNextUnit();
    }

    BroadcastQueueChanged();
}

bool UCraftingComponent::Server_CancelCraft_Validate(int32 EntryId)
{
    return true;
}

void UCraftingComponent::Server_CancelCraft_Implementation(int32 EntryId)
{
    APlayerCharacter* Player = GetPlayer();
    if (!Player) { return; }

    const int32 Index = Queue.IndexOfByPredicate(
        [EntryId](const FCraftingQueueEntry& _Entry) { return _Entry.EntryId == EntryId; });

    if (Index == INDEX_NONE) { return; }

    const FCraftingQueueEntry Cancelled = Queue[Index];
    Queue.RemoveAt(Index);

    TArray<TPair<UItemDefinition*, int32>> Overflow;
    RefundEntry(Cancelled, Overflow);
    Player->DropItemsAtFeet(Overflow);

    if (Index == 0)
    {
        StartNextUnit();
    }

    BroadcastQueueChanged();
}

void UCraftingComponent::CancelAll()
{
    APlayerCharacter* Player = GetPlayer();
    if (!Player || !Player->HasAuthority() || Queue.Num() == 0) { return; }

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(UnitTimer);
    }

    const TArray<FCraftingQueueEntry> Cancelled = MoveTemp(Queue);
    Queue.Reset();

    TArray<TPair<UItemDefinition*, int32>> Overflow;

    for (const FCraftingQueueEntry& Entry : Cancelled)
    {
        RefundEntry(Entry, Overflow);
    }

    Player->DropItemsAtFeet(Overflow);

    BroadcastQueueChanged();
}

void UCraftingComponent::RefundEntry(const FCraftingQueueEntry& _Entry, TArray<TPair<UItemDefinition*, int32>>& _OutOverflow)
{
    APlayerCharacter* Player = GetPlayer();
    if (!Player || !_Entry.Recipe || _Entry.UnitsRemaining <= 0) { return; }

    for (const TPair<UItemDefinition*, int32>& Ingredient : GetTotalCost(*_Entry.Recipe, _Entry.UnitsRemaining))
    {
        const int32 Remainder = Player->StowItem(Ingredient.Key, Ingredient.Value, /*_bAnnounce=*/ false);

        if (Remainder > 0)
        {
            _OutOverflow.Emplace(Ingredient.Key, Remainder);
        }
    }
}

void UCraftingComponent::StartNextUnit()
{
    UWorld* World = GetWorld();
    if (!World) { return; }

    if (Queue.Num() == 0 || !Queue[0].Recipe)
    {
        World->GetTimerManager().ClearTimer(UnitTimer);
        return;
    }

    // A zero-length craft still waits a frame, since a timer of zero is no timer
    const float Duration = FMath::Max(Queue[0].Recipe->CraftTime, KINDA_SMALL_NUMBER);

    Queue[0].UnitEndTime = GetServerTime() + Duration;

    World->GetTimerManager().SetTimer(UnitTimer, this, &UCraftingComponent::FinishUnit, Duration, false);
}

void UCraftingComponent::FinishUnit()
{
    APlayerCharacter* Player = GetPlayer();
    if (!Player || Queue.Num() == 0) { return; }

    FCraftingQueueEntry& Entry = Queue[0];
    UCraftingRecipe* Recipe = Entry.Recipe;

    --Entry.UnitsRemaining;

    if (Entry.UnitsRemaining <= 0)
    {
        Queue.RemoveAt(0);
    }

    if (Recipe && Recipe->Output)
    {
        const int32 Remainder = Player->StowItem(Recipe->Output, Recipe->OutputQuantity, /*_bAnnounce=*/ true);

        if (Remainder > 0)
        {
            Player->DropItemsAtFeet({ TPair<UItemDefinition*, int32>(Recipe->Output, Remainder) });
        }
    }

    StartNextUnit();

    BroadcastQueueChanged();
}

void UCraftingComponent::OnRep_Queue()
{
    OnQueueChanged.Broadcast();
}

void UCraftingComponent::BroadcastQueueChanged()
{
    OnQueueChanged.Broadcast();
}
