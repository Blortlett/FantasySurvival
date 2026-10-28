# Slice polish, pass 2: harvest hit effects

2026-10-29

Wood chips fly when a tool hits a tree, and rock chips when it hits a rock.
This uses Georgia's `Tree_VFX` and `Rock_VFX`.

Not in this pass: fire spells lighting the campfire, and effects on anything
that isn't a resource node (players, animals, buildings, the ground).

---

## Where things stand

- A swing is traced on the swinging client (`APlayerCharacter::PerformToolHit`).
  It plays the impact sound for the node's material tag (`Harvest.Wood`,
  `Harvest.Stone`) and sends `Server_ToolHit` with the hit point.
- The server checks reach and applies the damage in `ApplyToolHitToActor`.
- A painted tree or rock is still a foliage instance on its first swing. That
  swing goes through `Server_ToolHitFoliage`, which turns it into a node and then
  calls `ApplyToolHitToActor`. The client doesn't know the material until the
  node exists.
- `Tree_VFX` and `Rock_VFX` exist under `Content/Georgias_Work/VFX` and nothing
  uses them yet.

---

## How it works

**Which effect.** `UHarvestSettings::ImpactEffects` maps a material tag to a
Niagara system (Project Settings → Game → Harvesting). The effect belongs to the
material, not the tool: chips come from the wood whatever hits it. A tag with no
entry shows nothing.

**The swinging player** spawns the effect straight away in `PerformToolHit`, at
the traced hit point and facing along the surface normal. Waiting for the server
would delay every hit by a round trip.

**Everyone else.** Once `ApplyToolHitToActor` has applied a harvest hit, the
server calls `Multicast_ToolImpactEffect(Point, Tag, bSwingerSpawnedLocally)`.

- It is **unreliable**. A lost one costs a puff of chips, nothing more.
- It goes only to clients the swinging player is relevant to. That is about one
  small message per swing, to nearby players, so it is fine at 64 players.
- The server sends nothing for a tag with no effect set.
- Remote machines don't have the surface normal, so they point the chips back
  toward the swinger, which is the side the chips come off anyway.
- A dedicated server spawns nothing.

**The first swing at a painted node.** The swinging client couldn't spawn an
effect, because it didn't know the material yet. So `bSwingerSpawnedLocally` is
false for that swing, and the swinger takes the server's copy like everyone else.

---

## Build steps

1. `ImpactEffects` on `UHarvestSettings`.
2. `APlayerCharacter::SpawnToolImpactEffect`, called from `PerformToolHit` for
   node hits.
3. `Multicast_ToolImpactEffect`, sent from `ApplyToolHitToActor`'s harvest
   branch.
4. Set `Harvest.Wood` → `Tree_VFX` and `Harvest.Stone` → `Rock_VFX` in
   `DefaultGame.ini`.
5. Test with two PIE clients: each sees the other's chips, and the first swing
   at a fresh painted tree shows chips for the swinger.
