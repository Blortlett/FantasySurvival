// Fill out your copyright notice in the Description page of Project Settings.


#include "Campfire.h"
#include "CampfireInventoryComponent.h"
#include "InventoryTypes.h"
#include "ItemDefinition.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/GameStateBase.h"
#include "NiagaraComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ACampfire::ACampfire(const FObjectInitializer& ObjectInitializer)
    // Same subobject name as the base's, so everything pointing at Inventory
    // gets the campfire's slot rules without knowing it
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UCampfireInventoryComponent>(TEXT("Inventory")))
{
    FireEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("FireEffect"));
    FireEffect->SetupAttachment(RootComponent);
    FireEffect->bAutoActivate = false;

    FireAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("FireAudio"));
    FireAudio->SetupAttachment(RootComponent);
    FireAudio->bAutoActivate = false;

    FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
    FireLight->SetupAttachment(RootComponent);

    // Sits in the flame rather than in the logs
    FireLight->SetRelativeLocation(FVector(0.0f, 0.0f, 40.0f));

    // Movable, because the flicker rewrites intensity and colour every frame
    FireLight->SetMobility(EComponentMobility::Movable);

    // Candelas, so LightIntensity means the same brightness whatever the
    // project's default light unit is set to
    FireLight->SetIntensityUnits(ELightUnits::Candelas);
    FireLight->SetIntensity(LightIntensity);
    FireLight->SetLightColor(EmberColor);
    FireLight->SetAttenuationRadius(LightAttenuationRadius);
    FireLight->SetVisibility(false);

    // Only ticks while lit, so an unlit fire costs nothing
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ACampfire::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACampfire, bIsLit);
    DOREPLIFETIME(ACampfire, CookStartTime);
}

void ACampfire::BeginPlay()
{
    Super::BeginPlay();

    FlickerTime = FMath::FRandRange(0.0f, 1000.0f);

    if (HasAuthority())
    {
        if (UCampfireInventoryComponent* FireInventory = GetFireInventory())
        {
            FireInventory->OnSlotChanged.AddUniqueDynamic(this, &ACampfire::HandleInventorySlotChanged);
        }
    }

    // A fire placed lit in the editor, or one whose state arrived before this
    // actor finished starting up
    ApplyLitState();
}

void ACampfire::Tick(float _DeltaSeconds)
{
    Super::Tick(_DeltaSeconds);

    if (!bIsLit || !IsValid(FireLight)) { return; }

    FlickerTime += _DeltaSeconds * FlickerSpeed;

    // Two bands of Perlin noise: a slow one for the fire breathing, and a
    // faster, shallower one for the spit and snap on top. Offsetting the fast
    // band keeps it from sampling the same curve as the slow one.
    const float Noise = 0.65f * FMath::PerlinNoise1D(FlickerTime)
                      + 0.35f * FMath::PerlinNoise1D(FlickerTime * 2.7f + 13.1f);

    // Noise arrives in [-1, 1]; Alpha remaps it to [0, 1] to pick a colour, and
    // the same swing scales the brightness either side of its resting value
    const float Alpha = FMath::Clamp(Noise * 0.5f + 0.5f, 0.0f, 1.0f);

    FireLight->SetIntensity(FMath::Max(LightIntensity * (1.0f + FlickerAmplitude * Noise), 0.0f));
    FireLight->SetLightColor(FMath::Lerp(EmberColor, FlareColor, Alpha));
}

UCampfireInventoryComponent* ACampfire::GetFireInventory() const
{
    return Cast<UCampfireInventoryComponent>(GetInventory());
}

bool ACampfire::CanBeLit() const
{
    const UCampfireInventoryComponent* FireInventory = GetFireInventory();
    return IsValid(FireInventory) && FireInventory->GetFuelCount() > 0;
}

TOptional<float> ACampfire::GetWarmthAt(const FVector& _Location) const
{
    if (!bIsLit) { return TOptional<float>(); }

    const FVector Offset = _Location - GetActorLocation();

    if (FVector2D(Offset.X, Offset.Y).SizeSquared() > FMath::Square(WarmthRadius))
    {
        return TOptional<float>();
    }

    return WarmthTemperature;
}

float ACampfire::GetProcessFraction() const
{
    const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
    if (!bIsLit || CookStartTime < 0.0f || !IsValid(GameState)) { return -1.0f; }

    return FMath::Clamp((GameState->GetServerWorldTimeSeconds() - CookStartTime) / CookIntervalSeconds, 0.0f, 1.0f);
}

void ACampfire::SetLit(bool _bNewLit)
{
    if (!HasAuthority() || bIsLit == _bNewLit) { return; }

    // Lighting is the only direction that can be refused. Dousing a fire that
    // has run dry has to keep working.
    if (_bNewLit && !CanBeLit()) { return; }

    bIsLit = _bNewLit;

    UpdateBurnTimers();

    // Replication only reaches the other machines, so the server runs the same
    // visuals itself — a listen server host is watching this fire too
    ApplyLitState();
}

void ACampfire::OnRep_IsLit()
{
    ApplyLitState();
}

void ACampfire::UpdateBurnTimers()
{
    FTimerManager& Timers = GetWorldTimerManager();

    if (bIsLit)
    {
        Timers.SetTimer(BurnTimerHandle, this, &ACampfire::ConsumeFuelTick, BurnIntervalSeconds, /*bLoop=*/ true);
    }
    else
    {
        Timers.ClearTimer(BurnTimerHandle);
    }

    RefreshCooking();
}

void ACampfire::RefreshCooking()
{
    if (!HasAuthority()) { return; }

    UCampfireInventoryComponent* FireInventory = GetFireInventory();
    const FInventorySlot* InputSlot = IsValid(FireInventory)
        ? FireInventory->GetSlot(UCampfireInventoryComponent::InputSlotIndex)
        : nullptr;

    UItemDefinition* Input = (InputSlot && !InputSlot->IsEmpty()) ? InputSlot->ItemDef.Get() : nullptr;
    const FCookingRecipe* Recipe = Input ? FireInventory->FindRecipe(Input) : nullptr;

    FTimerManager& Timers = GetWorldTimerManager();

    if (!bIsLit || !Recipe || !FireInventory->HasRoomForOutput(*Recipe))
    {
        Timers.ClearTimer(CookTimerHandle);
        CookingItem = nullptr;
        CookStartTime = -1.0f;
        return;
    }

    if (Input == CookingItem && Timers.IsTimerActive(CookTimerHandle)) { return; }

    CookingItem = Input;
    Timers.SetTimer(CookTimerHandle, this, &ACampfire::CookTick, CookIntervalSeconds, /*bLoop=*/ true);
    CookStartTime = GetWorld()->GetTimeSeconds();
}

void ACampfire::HandleInventorySlotChanged(int32 _SlotIndex)
{
    RefreshCooking();
}

void ACampfire::ConsumeFuelTick()
{
    if (!HasAuthority()) { return; }

    UCampfireInventoryComponent* FireInventory = GetFireInventory();
    if (!IsValid(FireInventory)) { return; }

    // Lighting doesn't spend anything, so one unit of fuel buys exactly one
    // interval of burning rather than one interval minus whatever the light
    // cost
    if (!FireInventory->RemoveItem(UCampfireInventoryComponent::FuelSlotIndex, 1))
    {
        SetLit(false);
    }
}

void ACampfire::CookTick()
{
    if (!HasAuthority()) { return; }

    // Both timers can land on the same interval boundary, and the burn tick may
    // have just put the fire out under us
    if (!bIsLit) { return; }

    UCampfireInventoryComponent* FireInventory = GetFireInventory();
    if (!IsValid(FireInventory)) { return; }

    const FInventorySlot* InputSlot = FireInventory->GetSlot(UCampfireInventoryComponent::InputSlotIndex);
    if (!InputSlot || InputSlot->IsEmpty()) { return; }

    const FCookingRecipe* Recipe = FireInventory->FindRecipe(InputSlot->ItemDef);
    if (!Recipe) { return; }

    // Placed before the input is spent, so an output with no room leaves the
    // raw item sitting there rather than eating it
    int32 Placed = 0;

    for (int32 SlotIndex = UCampfireInventoryComponent::FirstOutputSlotIndex;
         SlotIndex <= FireInventory->GetLastOutputSlotIndex() && Placed < Recipe->OutputQuantity;
         ++SlotIndex)
    {
        Placed += FireInventory->AddItemToSlot(SlotIndex, Recipe->Output, Recipe->OutputQuantity - Placed);
    }

    if (Placed <= 0) { return; }

    // Both writes above have already been through RefreshCooking, which clears
    // the timer if the input ran out or the output filled. Still running means
    // the looping timer has started the next item.
    FireInventory->RemoveItem(UCampfireInventoryComponent::InputSlotIndex, 1);

    if (GetWorldTimerManager().IsTimerActive(CookTimerHandle))
    {
        CookStartTime = GetWorld()->GetTimeSeconds();
    }
}

void ACampfire::ApplyLitState()
{
    if (IsValid(FireEffect))
    {
        if (bIsLit) { FireEffect->Activate(/*bReset=*/ true); }
        else        { FireEffect->Deactivate(); }
    }

    if (IsValid(FireAudio))
    {
        if (bIsLit) { FireAudio->Play(); }
        else        { FireAudio->Stop(); }
    }

    if (IsValid(FireLight))
    {
        // Lighting starts from the resting values, so the first frame is a lit
        // fire even though Tick hasn't shaped the flicker yet
        if (bIsLit)
        {
            FireLight->SetIntensity(LightIntensity);
            FireLight->SetLightColor(EmberColor);
            FireLight->SetAttenuationRadius(LightAttenuationRadius);
        }

        FireLight->SetVisibility(bIsLit);
    }

    // A dedicated server draws nothing, so it never runs the flicker
    SetActorTickEnabled(bIsLit && GetNetMode() != NM_DedicatedServer);

    OnLitChanged.Broadcast(bIsLit);
}
