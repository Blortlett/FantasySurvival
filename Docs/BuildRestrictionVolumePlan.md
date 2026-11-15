# Build restriction volumes

2026-11-15

Monuments are shared ground, and nobody should be able to wall one off. A
`ABuildRestrictionVolume` is placed around each one, and nothing can be built
inside it by anyone.

---

## Where things stand

Before this, build privilege came only from ward stones.
`UBuildingSubsystem::GetBuildPrivilege` walked the registered stones and
answered `None`, `Authorized` or `Blocked`. Every placement gate, the ghost's
red state and the HUD line all read that one query
(`UPlacementComponent::IsPrivilegeBlocked`). The HUD showed red whenever the
player stood in someone else's claim, whatever they were holding.

---

## Design

- **The volume.** An `AVolume` subclass. It is shaped with the brush tool in the
  level, and its brush is drawn red in the editor. It keeps AVolume's query body,
  because `EncompassesPoint` measures off that body, but overlap events are off.
  This is the same setup as `ATemperatureVolume`.
- **No replication.** The volume is a level actor loaded on every machine. It
  registers with `UBuildingSubsystem` in `BeginPlay` on each machine, so the
  client's ghost and HUD agree with the server, and late joiners get it for free.
- **The privilege query.** `GetBuildPrivilege` checks restriction volumes before
  ward stones and returns `Blocked` if the point is inside any of them. A ward
  stone outside the volume whose radius reaches in does not lift the block.
  Ward stones themselves cannot be placed inside the volume either, because their
  placement goes through the same query. There are only a handful of monuments,
  so a flat list costs nothing.
- **The HUD rule.** `UBuildPrivilegeWidget`:
  - Green **Building Privilege** shows whenever the player has privilege, whatever
    they are holding.
  - Red **Building Blocked** shows only while the equipped item is a
    `UBuildingPlanItemData` or a `UHammerItemData`. This applies to restriction
    volumes and other players' ward stones alike. Walking through a monument
    with a wand out says nothing.

---

## Build steps

1. `ABuildRestrictionVolume` (registers and unregisters with the subsystem).
2. Subsystem registry and the volume check at the top of `GetBuildPrivilege`.
3. The plan/hammer gate on the widget's blocked line.
4. Editor work (user): place a `BuildRestrictionVolume` around each monument on
   `L_Island`, and size each one to cover the monument plus whatever margin
   should stay clear.
