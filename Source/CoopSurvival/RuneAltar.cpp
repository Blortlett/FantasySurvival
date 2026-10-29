// Fill out your copyright notice in the Description page of Project Settings.


#include "RuneAltar.h"
#include "InventoryTypes.h"
#include "ItemDefinition.h"
#include "RuneAltarInventoryComponent.h"
#include "RuneItemData.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/GameStateBase.h"
#include "NiagaraComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ARuneAltar::ARuneAltar(const FObjectInitializer& ObjectInitializer)
    // Same subobject name as the base's, so everything pointing at Inventory
    // gets the altar's slot rules without knowing it
    : Super(ObjectInitializer.SetDefaultSubobjectClass<URuneAltarInventoryComponent>(TEXT("Inventory")))
{
    InfusionEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("InfusionEffect"));
    InfusionEffect->SetupAttachment(RootComponent);
    InfusionEffect->bAutoActivate = false;

    InfusionAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("InfusionAudio"));
    InfusionAudio->SetupAttachment(RootComponent);
    InfusionAudio->bAutoActivate = false;

    InfusionLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InfusionLight"));
    InfusionLight->SetupAttachment(RootComponent);

    // Sits above the altar's face rather than inside the stone
    InfusionLight->SetRelativeLocation(FVector(0.0f, 0.0f, LightHeight));

    // Movable, because the colour is picked from the recipe at runtime
    InfusionLight->SetMobility(EComponentMobility::Movable);

    // Candelas, so LightIntensity means the same brightness whatever the
    // project's default light unit is set to
    InfusionLight->SetIntensityUnits(ELightUnits::Candelas);
    InfusionLight->SetIntensity(LightIntensity);
    InfusionLight->SetAttenuationRadius(LightAttenuationRadius);
    InfusionLight->SetVisibility(false);
}

void ARuneAltar::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuneAltar, bIsInfusing);
    DOREPLIFETIME(ARuneAltar, SelectedRecipeIndex);
    DOREPLIFETIME(ARuneAltar, InfuseStartTime);
}

void ARuneAltar::BeginPlay()
{
    Super::BeginPlay();

    // An altar placed running in the editor, or one whose state arrived before
    // this actor finished starting up
    ApplyInfusingState();
}

URuneAltarInventoryComponent* ARuneAltar::GetAltarInventory() const
{
    return Cast<URuneAltarInventoryComponent>(GetInventory());
}

bool ARuneAltar::CanInfuse() const
{
    const URuneAltarInventoryComponent* AltarInventory = GetAltarInventory();
    if (!IsValid(AltarInventory)) { return false; }

    const FRuneInfusionRecipe* Recipe = GetSelectedRecipe();
    if (!Recipe || !Recipe->IsComplete()) { return false; }

    // The input slot takes the raw material of every recipe, so what is in it
    // has to be this recipe's
    const FInventorySlot* InputSlot = AltarInventory->GetSlot(URuneAltarInventoryComponent::InputSlotIndex);
    if (!InputSlot || InputSlot->IsEmpty() || InputSlot->ItemDef != Recipe->RawRune) { return false; }

    return AltarInventory->GetRawRuneCount() >= Recipe->RawRuneCost
        && AltarInventory->HasRoomForYield(*Recipe);
}

FLinearColor ARuneAltar::GetInfusionColour() const
{
    if (const URuneItemData* Rune = GetSelectedRune())
    {
        return Rune->ElementColour;
    }

    return IdleGlowColour;
}

const FRuneInfusionRecipe* ARuneAltar::GetSelectedRecipe() const
{
    const URuneAltarInventoryComponent* AltarInventory = GetAltarInventory();

    return IsValid(AltarInventory) ? AltarInventory->GetRecipe(SelectedRecipeIndex) : nullptr;
}

URuneItemData* ARuneAltar::GetSelectedRune() const
{
    const FRuneInfusionRecipe* Recipe = GetSelectedRecipe();

    return Recipe ? Recipe->InfusedRune.Get() : nullptr;
}

float ARuneAltar::GetProcessFraction() const
{
    const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
    if (!bIsInfusing || InfuseStartTime < 0.0f || !IsValid(GameState)) { return -1.0f; }

    return FMath::Clamp((GameState->GetServerWorldTimeSeconds() - InfuseStartTime) / InfuseIntervalSeconds, 0.0f, 1.0f);
}

void ARuneAltar::SetSelectedRecipe(int32 _RecipeIndex)
{
    if (!HasAuthority() || _RecipeIndex == SelectedRecipeIndex) { return; }

    const URuneAltarInventoryComponent* AltarInventory = GetAltarInventory();
    if (!IsValid(AltarInventory) || !AltarInventory->GetRecipe(_RecipeIndex)) { return; }

    SetInfusing(false);

    SelectedRecipeIndex = _RecipeIndex;

    // An OnRep never runs on the machine that made the change
    OnRecipeChanged.Broadcast();
}

void ARuneAltar::OnRep_SelectedRecipeIndex()
{
    OnRecipeChanged.Broadcast();
}

void ARuneAltar::SetInfusing(bool _bNewInfusing)
{
    if (!HasAuthority() || bIsInfusing == _bNewInfusing) { return; }

    // Starting is the only direction that can be refused. Stopping an altar
    // that has run dry has to keep working.
    if (_bNewInfusing && !CanInfuse()) { return; }

    bIsInfusing = _bNewInfusing;

    UpdateInfusionTimer();

    // Replication only reaches the other machines, so the server runs the same
    // visuals itself — a listen server host is standing at this altar too
    ApplyInfusingState();
}

void ARuneAltar::OnRep_IsInfusing()
{
    ApplyInfusingState();
}

void ARuneAltar::UpdateInfusionTimer()
{
    FTimerManager& Timers = GetWorldTimerManager();

    if (!bIsInfusing)
    {
        Timers.ClearTimer(InfuseTimerHandle);
        InfuseStartTime = -1.0f;
        return;
    }

    Timers.SetTimer(InfuseTimerHandle, this, &ARuneAltar::InfuseTick, InfuseIntervalSeconds, /*bLoop=*/ true);
    InfuseStartTime = GetWorld()->GetTimeSeconds();
}

void ARuneAltar::InfuseTick()
{
    if (!HasAuthority() || !bIsInfusing) { return; }

    URuneAltarInventoryComponent* AltarInventory = GetAltarInventory();
    if (!IsValid(AltarInventory)) { return; }

    // The same question the start button asked. Out of raw rune, or nowhere to
    // put the yield, and the altar switches itself off rather than spinning on
    // a tick it can't finish.
    if (!CanInfuse())
    {
        SetInfusing(false);
        return;
    }

    // CanInfuse has already found a complete recipe at this index
    const FRuneInfusionRecipe& Recipe = *GetSelectedRecipe();

    // Taken before the yield is written. CanInfuse has already established
    // there's enough of it, so a failure here means the slot moved under us and
    // nothing should be created.
    if (!AltarInventory->RemoveItem(URuneAltarInventoryComponent::InputSlotIndex, Recipe.RawRuneCost))
    {
        SetInfusing(false);
        return;
    }

    AltarInventory->AddItemToSlot(URuneAltarInventoryComponent::OutputSlotIndex, Recipe.InfusedRune, Recipe.InfusedRuneYield);

    // The looping timer has already started the next batch
    InfuseStartTime = GetWorld()->GetTimeSeconds();
}

void ARuneAltar::ApplyInfusingState()
{
    if (IsValid(InfusionEffect))
    {
        if (bIsInfusing) { InfusionEffect->Activate(/*bReset=*/ true); }
        else             { InfusionEffect->Deactivate(); }
    }

    if (IsValid(InfusionAudio))
    {
        if (bIsInfusing) { InfusionAudio->Play(); }
        else             { InfusionAudio->Stop(); }
    }

    if (IsValid(InfusionLight))
    {
        // The recipe can be read on clients, so the glow is the element's own
        // colour on every machine rather than a server-side guess
        if (bIsInfusing)
        {
            InfusionLight->SetRelativeLocation(FVector(0.0f, 0.0f, LightHeight));
            InfusionLight->SetIntensity(LightIntensity);
            InfusionLight->SetAttenuationRadius(LightAttenuationRadius);
            InfusionLight->SetLightColor(GetInfusionColour());
        }

        InfusionLight->SetVisibility(bIsInfusing);
    }

    OnInfusingChanged.Broadcast(bIsInfusing);
}
