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

    InfusionStartAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("InfusionStartAudio"));
    InfusionStartAudio->SetupAttachment(RootComponent);
    InfusionStartAudio->bAutoActivate = false;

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
    DOREPLIFETIME(ARuneAltar, InfuseRunStartTime);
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

float ARuneAltar::GetTickInterval(int32 _TickIndex) const
{
    const float Start = StartIntervalSeconds;
    const float Min = FMath::Min(MinIntervalSeconds, Start);

    return Min + (Start - Min) * FMath::Pow(IntervalDecay, static_cast<float>(FMath::Max(_TickIndex, 0)));
}

float ARuneAltar::GetRunDuration(int32 _TickCount) const
{
    if (_TickCount <= 0) { return 0.0f; }

    const float Start = StartIntervalSeconds;
    const float Min = FMath::Min(MinIntervalSeconds, Start);

    // A decay of 1 never ramps, and the geometric sum below divides by zero
    if (IntervalDecay >= 1.0f) { return Start * _TickCount; }

    // Every tick pays the floor, plus a geometric series of the gap above it:
    // Gap * (1 + d + d^2 + ... + d^(n-1))
    const float Gap = Start - Min;

    return Min * _TickCount + Gap * (1.0f - FMath::Pow(IntervalDecay, static_cast<float>(_TickCount))) / (1.0f - IntervalDecay);
}

int32 ARuneAltar::GetTicksCompletedBy(float _Elapsed) const
{
    if (_Elapsed <= 0.0f) { return 0; }

    // No tick is shorter than the floor, so this many can't all have finished
    const float Floor = FMath::Max(FMath::Min(MinIntervalSeconds, StartIntervalSeconds), KINDA_SMALL_NUMBER);
    int32 High = FMath::Min(FMath::FloorToInt(_Elapsed / Floor) + 1, MAX_int32 - 1);
    int32 Low = 0;

    // The largest count whose run duration still fits in _Elapsed
    while (Low < High)
    {
        const int32 Mid = Low + (High - Low + 1) / 2;

        if (GetRunDuration(Mid) <= _Elapsed) { Low = Mid; }
        else                                 { High = Mid - 1; }
    }

    return Low;
}

float ARuneAltar::GetServerTime() const
{
    const UWorld* World = GetWorld();
    if (!World) { return 0.0f; }

    const AGameStateBase* GameState = World->GetGameState();

    return IsValid(GameState) ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : static_cast<float>(World->GetTimeSeconds());
}

float ARuneAltar::GetProcessFraction() const
{
    if (!bIsInfusing || InfuseRunStartTime < 0.0f) { return -1.0f; }

    const float Elapsed = FMath::Max(GetServerTime() - InfuseRunStartTime, 0.0f);
    const int32 TickIndex = GetTicksCompletedBy(Elapsed);
    const float IntoTick = Elapsed - GetRunDuration(TickIndex);

    return FMath::Clamp(IntoTick / GetTickInterval(TickIndex), 0.0f, 1.0f);
}

float ARuneAltar::GetSpeedMultiplier() const
{
    if (!bIsInfusing || InfuseRunStartTime < 0.0f) { return 1.0f; }

    const float Elapsed = FMath::Max(GetServerTime() - InfuseRunStartTime, 0.0f);

    return StartIntervalSeconds / GetTickInterval(GetTicksCompletedBy(Elapsed));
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

    // Every start is a fresh run from the slow end of the ramp
    TicksThisRun = 0;

    if (!bIsInfusing)
    {
        Timers.ClearTimer(InfuseTimerHandle);
        InfuseRunStartTime = -1.0f;
        return;
    }

    InfuseRunStartTime = GetServerTime();
    ScheduleNextTick();
}

void ARuneAltar::ScheduleNextTick()
{
    const float TickDue = InfuseRunStartTime + GetRunDuration(TicksThisRun + 1);

    // A zero or negative rate clears the timer instead of setting it, so a
    // tick already overdue is set for the next frame
    const float Delay = FMath::Max(TickDue - GetServerTime(), KINDA_SMALL_NUMBER);

    GetWorldTimerManager().SetTimer(InfuseTimerHandle, this, &ARuneAltar::InfuseTick, Delay, /*bLoop=*/ false);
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

    ++TicksThisRun;
    ScheduleNextTick();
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
        if (bIsInfusing) { InfusionAudio->FadeIn(HumFadeSeconds); }
        else             { InfusionAudio->FadeOut(HumFadeSeconds, 0.0f); }
    }

    // Only for a run that has just begun. bIsInfusing and InfuseRunStartTime
    // arrive in the same update, so a late joiner sees an old start time here.
    if (bIsInfusing && IsValid(InfusionStartAudio) && InfuseRunStartTime >= 0.0f
        && GetServerTime() - InfuseRunStartTime <= StartSoundMaxAgeSeconds)
    {
        InfusionStartAudio->Play();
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
