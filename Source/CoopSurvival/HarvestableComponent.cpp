// Fill out your copyright notice in the Description page of Project Settings.


#include "HarvestableComponent.h"

#include "HealthComponent.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"

UHarvestableComponent::UHarvestableComponent()
{
	// Nothing here runs per frame — it only wakes up when something hits the
	// actor it is on
	PrimaryComponentTick.bCanEverTick = false;
}

void UHarvestableComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) { return; }

	// One slot per entry, so a payout can add to a running total without
	// checking whether it has one yet
	TakenYields.SetNumZeroed(Yields.Num());

	TotalUnits = 0;
	for (const FHarvestYield& Yield : Yields)
	{
		if (IsValid(Yield.Item) && Yield.Quantity > 0)
		{
			TotalUnits += Yield.Quantity;
		}
	}

	// The pool this pays out of. Both of the mistakes below fail identically
	// from inside the game: the player swings, the hit lands, and nothing
	// arrives in their pack.
	HealthComponent = Owner->FindComponentByClass<UHealthComponent>();

	if (!IsValid(HealthComponent))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has a HarvestableComponent but no HealthComponent. There is no pool to measure ")
			TEXT("progress against, so it pays out nothing."),
			*Owner->GetName());
		return;
	}

	if (TotalUnits <= 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has a HarvestableComponent with nothing in its Yields. It can be worked down, but ")
			TEXT("it pays out nothing."),
			*Owner->GetName());
	}

	// Named separately from the empty case above, because an entry with an item
	// and no quantity, or a quantity and no item, looks filled in from the
	// details panel and pays out exactly as much as an empty list
	for (int32 Index = 0; Index < Yields.Num(); ++Index)
	{
		const FHarvestYield& Yield = Yields[Index];

		if (!IsValid(Yield.Item) || Yield.Quantity <= 0)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("'%s' has a HarvestableComponent whose Yields entry %d is incomplete (item '%s', ")
				TEXT("quantity %d). That entry pays out nothing; the rest still do."),
				*Owner->GetName(), Index, *GetNameSafe(Yield.Item), Yield.Quantity);
		}
	}

	// Two separate defaults on the health component, and the progress fraction
	// is only meaningful if the pool starts full
	if (HealthComponent->GetHealth() > HealthComponent->GetMaxHealth())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' starts with Health (%.0f) above MaxHealth (%.0f). Harvest progress is measured as a ")
			TEXT("fraction of MaxHealth, so the first blows will pay out nothing."),
			*Owner->GetName(), HealthComponent->GetHealth(), HealthComponent->GetMaxHealth());
	}

	// Both ends of the same event. OnDeath is the last blow rather than a
	// different kind of blow, and it still owes the harvester the remainder.
	HealthComponent->OnHit.AddDynamic(this, &UHarvestableComponent::HandleDamaged);
	HealthComponent->OnDeath.AddDynamic(this, &UHarvestableComponent::HandleDamaged);
}

int32 UHarvestableComponent::GetRemainingFor(int32 _Index) const
{
	if (!Yields.IsValidIndex(_Index) || !TakenYields.IsValidIndex(_Index)) { return 0; }

	const FHarvestYield& Yield = Yields[_Index];
	if (!IsValid(Yield.Item)) { return 0; }

	return FMath::Max(0, Yield.Quantity - TakenYields[_Index]);
}

int32 UHarvestableComponent::GetRemainingYield() const
{
	int32 Remaining = 0;

	for (int32 Index = 0; Index < Yields.Num(); ++Index)
	{
		Remaining += GetRemainingFor(Index);
	}

	return Remaining;
}

void UHarvestableComponent::ApplyHarvestHit(float _Damage, APlayerCharacter* _Harvester)
{
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	if (!IsValid(HealthComponent)) { return; }

	// Restored on the way out, so damage arriving any other way afterwards is
	// not mistaken for this harvester's
	TGuardValue<APlayerCharacter*> HarvesterScope(PendingHarvester, _Harvester);

	HealthComponent->DamageActor(_Damage, _Harvester);
}

void UHarvestableComponent::HandleDamaged(AActor* _Attacker)
{
	// The attacker is not who gets paid. A player's fireball names the player
	// as the attacker just as their axe does; only a hit that came through
	// ApplyHarvestHit has a harvester.
	Settle(PendingHarvester);
}

void UHarvestableComponent::Settle(APlayerCharacter* _Harvester)
{
	// The yield is the server's to hand out. A client running this would only
	// move its own copy of numbers nobody replicates.
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	if (!IsValid(HealthComponent) || TotalUnits <= 0) { return; }

	const float MaxHealth = HealthComponent->GetMaxHealth();
	if (MaxHealth <= 0.0f) { return; }

	const float Progress = 1.0f - (HealthComponent->GetHealth() / MaxHealth);
	const int32 TargetUnits = FMath::FloorToInt(TotalUnits * FMath::Clamp(Progress, 0.0f, 1.0f));

	int32 UnitsTaken = 0;
	for (const int32 Taken : TakenYields)
	{
		UnitsTaken += Taken;
	}

	const int32 UnitsOwed = TargetUnits - UnitsTaken;
	if (UnitsOwed <= 0) { return; }

	// Drawn whether or not anyone is paid, so damage that is not harvesting
	// uses up its share of the node rather than leaving it for the next swing.
	// Drawing rather than subtracting a flat count keeps the mix of what is
	// left in proportion.
	const TArray<int32> Shares = Draw(UnitsOwed);

	// Only a player collects. An animal or a falling trunk never comes through
	// ApplyHarvestHit, so it arrives here with no harvester.
	if (IsValid(_Harvester))
	{
		Grant(Shares, _Harvester);
	}
}

TArray<int32> UHarvestableComponent::Draw(int32 _Units)
{
	const int32 EntryCount = Yields.Num();

	TArray<int32> Shares;
	Shares.SetNumZeroed(EntryCount);

	if (EntryCount == 0) { return Shares; }

	const int32 RemainingTotal = GetRemainingYield();
	if (RemainingTotal <= 0) { return Shares; }

	// Never more than is in there. The blow that empties the node asks for
	// exactly this much anyway; anything above it would be a rounding artefact.
	_Units = FMath::Min(_Units, RemainingTotal);
	if (_Units <= 0) { return Shares; }

	// Each resource's pull on the draw: how much of it is left, nudged by
	// chance. Weighting by what remains is what makes the mix correct itself —
	// a blow that took more rune than its share leaves less rune to weight the
	// next one, with nothing tracking the ratio.
	TArray<float> Weights;
	Weights.SetNumZeroed(EntryCount);

	float WeightTotal = 0.0f;

	for (int32 Index = 0; Index < EntryCount; ++Index)
	{
		const int32 Remaining = GetRemainingFor(Index);
		if (Remaining <= 0) { continue; }

		Weights[Index] = Remaining * FMath::FRandRange(1.0f - YieldVariance, 1.0f + YieldVariance);
		WeightTotal += Weights[Index];
	}

	if (WeightTotal <= 0.0f) { return Shares; }

	// Shares are taken against the whole blow and the whole weight, not against
	// what is left of either as the walk proceeds. Letting them shrink underpays
	// every entry after the first and leaves a shortfall big enough to swamp the
	// mix when it is handed out below.
	int32 Drawn = 0;

	// Walked from a moving start, so that the clamp below — and the top-up after
	// it — cannot quietly favour whichever entry is listed first
	const int32 StartOffset = FMath::RandHelper(EntryCount);

	for (int32 Step = 0; Step < EntryCount; ++Step)
	{
		const int32 Index = (StartOffset + Step) % EntryCount;
		if (Weights[Index] <= 0.0f) { continue; }

		const float Share = (_Units * Weights[Index]) / WeightTotal;

		// Rounded by chance rather than to nearest, so a share below half still
		// arrives sometimes. A rock with a little rune in it is owed a fraction
		// of a rune most blows, and rounding to nearest would drop every one of
		// them — the rune would only ever appear on the blow that emptied the
		// rock.
		int32 Take = FMath::FloorToInt(Share);
		if (FMath::FRand() < Share - Take) { ++Take; }

		Take = FMath::Clamp(Take, 0, FMath::Min(GetRemainingFor(Index), _Units - Drawn));

		Shares[Index] = Take;
		Drawn += Take;
	}

	// Rounding and the jitter leave the draw a little short of the blow. Handed
	// out in proportion across everything with room rather than dropped on the
	// first entry with any, which is the difference between a mix that varies
	// and one resource arriving in lumps.
	while (Drawn < _Units)
	{
		int32 EntriesWithRoom = 0;
		for (int32 Index = 0; Index < EntryCount; ++Index)
		{
			if (Shares[Index] < GetRemainingFor(Index)) { ++EntriesWithRoom; }
		}

		if (EntriesWithRoom == 0) { break; }

		// At least one each time round, so this cannot stall
		const int32 PerEntry = FMath::Max(1, (_Units - Drawn) / EntriesWithRoom);

		for (int32 Step = 0; Step < EntryCount && Drawn < _Units; ++Step)
		{
			const int32 Index = (StartOffset + Step) % EntryCount;

			const int32 Room = GetRemainingFor(Index) - Shares[Index];
			if (Room <= 0) { continue; }

			const int32 TopUp = FMath::Min3(PerEntry, Room, _Units - Drawn);

			Shares[Index] += TopUp;
			Drawn += TopUp;
		}
	}

	for (int32 Index = 0; Index < EntryCount; ++Index)
	{
		TakenYields[Index] += Shares[Index];
	}

	return Shares;
}

void UHarvestableComponent::Grant(const TArray<int32>& _Shares, APlayerCharacter* _Harvester)
{
	for (int32 Index = 0; Index < _Shares.Num() && Index < Yields.Num(); ++Index)
	{
		if (_Shares[Index] <= 0) { continue; }

		// Announced: harvesting is something the player did on purpose, so it
		// puts a notification on their screen
		const int32 Overflow = _Harvester->StowItem(Yields[Index].Item, _Shares[Index], /*_bAnnounce=*/ true);

		// A full backpack and hotbar loses it. Dropping the overflow into the world is the
		// right answer and is waiting on item drops existing at all — today an
		// item can only live in an inventory slot.
		if (Overflow > 0)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("Harvest of '%s' dropped %d of %s — harvester's inventory is full"),
				*GetNameSafe(GetOwner()), Overflow, *GetNameSafe(Yields[Index].Item));
		}
	}
}
