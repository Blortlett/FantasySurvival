# Heal over time and starting hunger

2026-11-13

## Where things stand

Cooked meat is the only way to heal, but until now food only restored hunger.
Players also started every life with a full stomach, and hunger drained at
0.2 per second (the value set on `BP_FPPlayerCharacter`'s VitalsComponent;
the C++ default is 0.05).

## Design

- **Starting hunger.** `UVitalsComponent::StartingHunger` (default 50) sets
  hunger on the first spawn (`BeginPlay`, server) and on every respawn
  (`ResetVitals`). The `Hunger` value in the Blueprint no longer decides where
  a life starts.
- **Hunger rate.** Tuned in data: `HungerDepletionRate` on the player
  Blueprint's VitalsComponent goes from 0.2 to 0.06.
- **Heal over time.** `UConsumableItemData` gains `HealAmount` and
  `HealDuration`. Hunger still applies at once; the heal goes through
  `UVitalsComponent::AddHealOverTime`. Each heal is its own entry with its own
  rate, so two meats eaten back to back run together (30 over 3 s) rather than
  queueing. Heals tick inside the vitals component's existing server tick, so
  there is no new tick or timer per player. Death stops them (the tick skips
  dead bodies) and a respawn clears them.
- **Replication.** Only the total still to come, `PendingHeal`, replicates,
  and only to the owner (`COND_OwnerOnly`): nobody else draws it. Health
  itself already replicates.
- **HUD.** `GetHealthAfterHealsFraction()` gives
  `(Health + PendingHeal) / MaxHealth`, clamped. `WBP_DefaultHUD` draws it as a
  second progress bar, `HealPreviewBar`, behind `HealthBar` in a semi-transparent
  red. `HealthBar`'s background turns transparent so the preview shows through.

## Build steps

1. C++: `StartingHunger`, heal list, `PendingHeal`, `AddHealOverTime`,
   `GetHealthAfterHealsFraction` on `UVitalsComponent`; `HealAmount` and
   `HealDuration` on `UConsumableItemData`; `UEquipmentComponent::HandleItemUsed`
   starts the heal.
2. Data: `DA_CookedMeat` gets HealAmount 15 and HealDuration 3.
   `BP_FPPlayerCharacter` VitalsComponent gets HungerDepletionRate 0.06.
3. UMG: add `HealPreviewBar` to `WBP_DefaultHUD` with the same canvas slot as
   `HealthBar`, ordered before it; fill tint red at about 40% alpha; set
   its percent on tick from `GetHealthAfterHealsFraction`.
4. Test with two PIE clients: eat cooked meat while hurt, and check that the
   preview jumps up, the health bar fills to meet it over 3 s, and the other
   client sees nothing extra.
