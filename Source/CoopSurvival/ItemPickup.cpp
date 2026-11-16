// Fill out your copyright notice in the Description page of Project Settings.


#include "ItemPickup.h"
#include "InventorySettings.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AItemPickup::AItemPickup()
{
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Root);
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);

    bReplicates = true;
    SetReplicateMovement(false);

    // Nothing changes after landing except the quantity, which flushes
    NetDormancy = DORM_Initial;
    SetNetCullDistanceSquared(FMath::Square(UInventorySettings::Get().PickupNetCullDistance));

    // Only ticks while the throw is in the air, on machines that draw it
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void AItemPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AItemPickup, Item);
    DOREPLIFETIME(AItemPickup, Quantity);
    DOREPLIFETIME_CONDITION(AItemPickup, ThrowOrigin, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AItemPickup, ThrowVelocity, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AItemPickup, ThrowStartTime, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AItemPickup, FlightSeconds, COND_InitialOnly);
}

void AItemPickup::Initialise(UItemDefinition* _Item, int32 _Quantity,
                             const FVector& _ThrowOrigin, const FVector& _ThrowVelocity, float _FlightSeconds)
{
    Item = _Item;
    Quantity = _Quantity;
    ThrowOrigin = _ThrowOrigin;
    ThrowVelocity = _ThrowVelocity;
    FlightSeconds = _FlightSeconds;
    ThrowStartTime = static_cast<float>(GetServerTime());
}

void AItemPickup::BeginPlay()
{
    Super::BeginPlay();

    LandingLocation = GetActorLocation();

    // Replicated properties arrive before BeginPlay on a client, so the item is
    // already here; OnRep_Item covers it changing later
    ApplyItemMesh();

    if (HasAuthority())
    {
        const float Lifetime = UInventorySettings::Get().PickupLifetime;

        if (Lifetime > 0.0f)
        {
            FTimerDelegate Expire = FTimerDelegate::CreateWeakLambda(this, [this]() { Destroy(); });
            GetWorldTimerManager().SetTimer(LifetimeTimer, Expire, Lifetime, /*bLoop=*/ false);
        }
    }

    // A late joiner arrives after the throw has landed and sees no flight
    if (GetNetMode() != NM_DedicatedServer && IsInFlight())
    {
        SetActorTickEnabled(true);
    }
}

void AItemPickup::Tick(float _DeltaSeconds)
{
    Super::Tick(_DeltaSeconds);

    if (!IsValid(Mesh)) { return; }

    const FTransform Rest = IsValid(Item) ? Item->PickupMeshTransform : FTransform::Identity;

    if (!IsInFlight())
    {
        Mesh->SetRelativeTransform(Rest);
        SetActorTickEnabled(false);
        return;
    }

    // The same arc the server traced, under the same gravity. Only the mesh
    // moves, so the actor the server measures reach against stays where it
    // landed.
    const float T = static_cast<float>(GetServerTime() - ThrowStartTime);
    const FVector GravityAccel(0.0f, 0.0f, GetWorld()->GetGravityZ());
    const FVector Position = FVector(ThrowOrigin) + FVector(ThrowVelocity) * T + 0.5f * GravityAccel * T * T;

    // A tumble on the way down, so it reads as thrown rather than sliding
    const FRotator Spin(0.0f, T * 540.0f, T * 360.0f);

    Mesh->SetWorldLocationAndRotation(Position, GetActorRotation() + Spin + Rest.Rotator());
}

FText AItemPickup::GetInteractPrompt_Implementation() const
{
    // Item is replicated, so a client sees the name as soon as the pickup is
    // relevant. Before then the default prompt stands in.
    return IsValid(Item) ? Item->DisplayName : FText::GetEmpty();
}

void AItemPickup::OnInteract_Implementation(AActor* _Instigator)
{
    if (!HasAuthority() || !IsValid(Item) || Quantity <= 0) { return; }

    APlayerCharacter* Player = Cast<APlayerCharacter>(_Instigator);
    if (!IsValid(Player)) { return; }

    const int32 Remainder = Player->StowItem(Item, Quantity, /*_bAnnounce=*/ true);

    if (Remainder <= 0)
    {
        Destroy();
        return;
    }

    // A full pack takes what it can and leaves the rest lying here
    if (Remainder != Quantity)
    {
        Quantity = Remainder;
        FlushNetDormancy();
    }
}

void AItemPickup::AddQuantity(int32 _Amount)
{
    if (!HasAuthority() || _Amount <= 0) { return; }

    Quantity += _Amount;
    FlushNetDormancy();
}

void AItemPickup::OnRep_Item()
{
    ApplyItemMesh();
}

void AItemPickup::ApplyItemMesh()
{
    if (!IsValid(Mesh)) { return; }

    // A dedicated server still needs the mesh: its collision is what the
    // interact trace and the merge query hit
    UStaticMesh* ItemMesh = IsValid(Item) ? Item->GetPickupMesh() : nullptr;

    if (ItemMesh)
    {
        Mesh->SetStaticMesh(ItemMesh);
        Mesh->SetRelativeTransform(Item->PickupMeshTransform);
    }
    else
    {
        Mesh->SetStaticMesh(UInventorySettings::Get().PickupFallbackMesh.LoadSynchronous());
        Mesh->SetRelativeTransform(FTransform::Identity);
    }
}

bool AItemPickup::IsInFlight() const
{
    return ThrowStartTime >= 0.0f && GetServerTime() - ThrowStartTime < FlightSeconds;
}

double AItemPickup::GetServerTime() const
{
    const UWorld* World = GetWorld();
    if (!World) { return 0.0; }

    const AGameStateBase* GameState = World->GetGameState();
    return IsValid(GameState) ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}
