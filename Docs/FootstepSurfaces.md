# Footstep surfaces

Written 2026-09-22. Agreed with John before starting. Six cues are authored and
imported; this document is the plan for getting the right one to play, and the
editor work that C++ cannot do for itself.

Footsteps already fire at the right *times* — `APlayerCharacter::UpdateFootsteps`
(`PlayerCharacter.cpp:364`) accumulates ground distance and pays out a footfall
every stride, interpolating stride length between walk and sprint. What it plays
is one fixed `USoundBase`. Everything below is about replacing that one asset
with a lookup, and about labelling the world so the lookup has something to read.

**2026-11-15:** crouching is silent. `UpdateFootsteps` treats `bIsCrouched` like
being airborne: no footfalls, and the stride accumulator resets. `bIsCrouched`
replicates, so other players hear nothing from a crouched pawn either.

---

## One detection path, not two

The obvious shape of this problem is two systems: read the painted weight mask
when we are on landscape, line-trace for a material when we are on a mesh. That
is the wrong shape, and Unreal already offers the right one.

Landscape collision bakes a **dominant physical material per collision vertex**
out of the layer infos. A static mesh carries a physical material on its
material slots and on its body setup. Both come back through the same field of
the same struct: `FHitResult::PhysMaterial`, populated when a trace is issued
with `bReturnPhysicalMaterial = true`.

So there is one code path — a short downward trace — and the entire rest of the
job is content: making sure every walkable surface in the game carries a
physical material. Landscape, foundations, logs, cliffs and rocks all answer the
same question the same way, and anything new that gets built answers it too
without a line of code.

## The surface types

Declared in `Config/DefaultEngine.ini` under `[/Script/Engine.PhysicsSettings]`,
which is what Project Settings → Physics → Physical Surface writes:

| Type | Name | Cue |
| --- | --- | --- |
| `SurfaceType1` | Snow | `SC_FootstepSnow` |
| `SurfaceType2` | Sand | `SC_FootstepsSand` |
| `SurfaceType3` | Wood | `SC_FootstepWood` |
| `SurfaceType4` | Grass | `SC_FootstepGrass` |
| `SurfaceType5` | Stone | `SC_FootstepStone` |
| `SurfaceType6` | Dirt | — falls back |
| — | Water | `SC_FootstepsWater` (not a surface type — see below) |

Dirt is in the list because `Path_LayerInfo` is already painted on the island and
would otherwise fall through to the default. It has no cue yet; an unmapped
surface plays the default, so it can be left until there is audio for it.

`SurfaceType_Default` — the value returned when a trace hits geometry with no
physical material at all — deliberately has no entry. It maps to nothing, and
nothing is what untagged geometry should sound like once the world is tagged:
silence is a bug you can hear, whereas a wrong sound is one you learn to ignore.
Until tagging is finished it is more useful to hear the default cue, so the
settings object carries a `DefaultSound` that covers both cases and can be
cleared later.

## Tagging the world

Three cases, and only the second is real work.

**Painted landscape — `M_Landscape`, used by `L_Island`.** It blends with
`MaterialExpressionLandscapeLayerBlend` over real paint layers, and the layer
info assets already exist in `Content/Assets/Materials/`: `Grass_LayerInfo`,
`Sand_LayerInfo`, `Snow_LayerInfo`, `Path_LayerInfo`. Set **Phys Material** on
each one, then Landscape mode → Manage → **Rebuild**. Without the rebuild the
collision keeps its old baked map and every trace returns the default; this is
the single easiest way to lose an hour on this feature.

**Auto landscape — `MI_AutoLandscape`, used by `L_TestLevel` and
`L_BartLevel2`.** This one blends Snow / Wild Grass / Slate Rock procedurally
from slope and height. There are no paint weights, so there are no layer infos
to hang a physical material on. The fix is a **Landscape Physical Material
Output** node in `M_AutoLandscape`, fed the same slope and height masks that
already drive the visual blend, so the physical material follows what the eye
sees. Also needs a collision rebuild afterwards.

This is the fiddliest part of the whole feature and it is isolated, so it goes
last. Until it is done those levels return the default everywhere, which is
audible but not broken.

**Meshes.** Two places to set it, and which one gets used depends on the
collision:

- *Material → Phys Material* — per-face, and what complex collision reads.
- *Static mesh → Body Setup → Simple Collision Physical Material* — the
  catch-all, and what actually answers on the simple collision most of these
  meshes use.

Set both. Doing it once on the shared wood material and body setups covers every
foundation, wall, floor and log in the building system in one pass.

## The lookup

`UFootstepSettings`, a `UDeveloperSettings` under Project Settings → Game →
Footsteps, following `UHarvestSettings` and `UBuildingSettings`.

The mapping lives there rather than on the pawn because it is identical for
every pawn that will ever have feet — players now, `AAnimalCharacter` later —
and because it is content, not pawn state. Soft object pointers resolved with
`LoadSynchronous()`, matching how `UBuildingSubsystem` and
`UResourceRespawnSubsystem` read their settings.

```cpp
TMap<TEnumAsByte<EPhysicalSurface>, TSoftObjectPtr<USoundBase>> SurfaceSounds;
TSoftObjectPtr<USoundBase> DefaultSound;
TSoftObjectPtr<USoundBase> WaterSound;
```

`APlayerCharacter::FootstepSound` stays, demoted to a per-pawn override that is
consulted first and left empty in the common case. It costs one branch and it
means a specific character can be given boots without touching the shared table.

## The trace

Issued at the moment a footfall is due, not per frame, from the capsule base:

- Start a little above the feet and end a little below, so a foot planted on a
  slope or a step still finds ground.
- `ECC_Visibility`, matching every other trace in the codebase.
- `AddIgnoredActor(this)` — the pawn's own capsule is right there.
- `bReturnPhysicalMaterial = true`, which is the whole point.

`UGameplayStatics::GetSurfaceType(Hit)` turns the result into an
`EPhysicalSurface` and the map turns that into a cue.

Worth writing down because it is the obvious optimisation and it does not work:
the movement component's cached `CurrentFloor.HitResult` **cannot** be reused.
`FindFloor` does not ask for a physical material, so that hit's `PhysMaterial`
is always null. The trace has to be its own.

## Water

The island has a `WaterBodyOcean`; `L_TestLevel` has a `WaterBodyRiver`. Walking
into the shallows should sound like water regardless of the sand underneath.

That framing is the implementation. Water is **not** a physical surface and is
not part of the map above — it is an override applied after the surface is
resolved. Whatever is underfoot, if the foot is below the water surface, the
water cue wins. Sand under six inches of sea gives water; a wooden jetty over
the same sea gives wood, because the jetty is above the surface. Falling out of
the map and ending up under the ocean plane with no ground at all gives water
too, which is the right answer by accident.

The query is `UWaterBodyComponent::TryQueryWaterInfoClosestToWorldLocation` with
`ComputeImmersionDepth | IncludeWaves | SimpleWaves`, iterated over the world's
water bodies via `FWaterBodyManager::ForEachWaterBodyComponent`. The result's
`IsInWater()` and `IsInExclusionVolume()` answer the question directly.

Three alternatives were considered and rejected:

- **A configured sea-level Z.** One float, no dependency, and wrong the moment a
  river sits above sea level — which `L_TestLevel` already has. It also has to be
  maintained per level by hand.
- **A physical material on the water body's collision.** The down-trace hits the
  ground *under* the water, not the surface, so this never fires.
- **`GetPhysicsVolume()->bWaterVolume`.** Water bodies do not create physics
  volumes. The only `APhysicsVolume` in the plugin is
  `AWaterBodyExclusionVolume`, which means the opposite thing.

Going through the manager rather than caching the bodies at `BeginPlay` is
deliberate: `L_Island` is World Partition, so water bodies stream in and out and
a cached list goes stale. The manager tracks registration, which is the thing
that actually matters.

Wading gets a depth ceiling. Past roughly the capsule's half height the
character is swimming, `IsMovingOnGround()` is false, and `UpdateFootsteps`
already bails before any of this runs — but a character walking down a steep
shelf can be chest-deep and still technically grounded, and footsteps from
somebody's chin look wrong. `MaxWadingDepth` cuts it off.

### The dependency

This is the one real cost. `Water` goes into `PublicDependencyModuleNames` and
into the `.uproject` plugin list.

The plugin is already mounting and loading — the levels are full of its actors —
but it is `EnabledByDefault: false` and it is not listed in `CoopSurvival.uproject`,
so it is enabled by something incidental rather than by the project asking for
it. That is worth fixing on its own account: a packaged build takes its plugin
list from the `.uproject`, and an ocean that exists in the editor and not in the
shipped game is a bad way to find this out.

## Cost at 64 players

`UpdateFootsteps` runs on every machine for every pawn, which is the correct
design — velocity is known locally on proxies, so nothing travels over the wire —
but it means the per-footfall work is multiplied by the player count on every
client.

Per footfall that work is one short line trace plus a water query. Roughly two
footfalls a second for a moving character, so 64 players walking at once is
~128 traces a second on each machine. That is not a problem, but it is not free
either, and almost all of it is for pawns nobody can hear.

So the whole thing is gated on earshot: the local audio listener's position,
against a configurable `MaxAudibleDistance`, before the trace is issued. Beyond
that radius a footfall costs one distance compare. On a dedicated server there
is no local player controller at all, so the check fails immediately and the
server does no footstep work whatsoever.

The distance accumulator keeps running either way. Only the sound is skipped, so
a pawn walking into earshot is not carrying a stale stride.

## Order of work

1. Surface types in `DefaultEngine.ini`, `Water` in `.uproject` and `Build.cs`.
2. `UFootstepSettings`, and the trace, water override and earshot gate in
   `APlayerCharacter`. **(C++ — done in this pass.)**
3. **Clear `Footstep Sound` on `BP_FPPlayerCharacter`.** It currently holds
   `SC_FootStep`, and as a per-pawn override that value now wins on every
   surface — the lookup below it never runs until the field is empty. This is
   the first thing to do and the first thing to suspect if nothing changes.
4. Create the `PM_*` physical material assets and fill in the settings map.
5. Layer infos on `M_Landscape` + collision rebuild → island landscape working.
6. Building and rock materials + body setups → wood and stone working.
7. `Landscape Physical Material Output` in `M_AutoLandscape` → test levels
   working.

Steps 3–7 are editor work and are listed in order of payoff. After step 4 the
feature is testable; after step 5 most of the island is right.

Water needs none of them. It is independent of the physical material work, so
wading into the sea on `L_Island` should be correct as soon as `WaterSound` is
pointed at `SC_FootstepsWater` in step 4.

## Later

The same lookup gives surface-specific landing sounds for free —
`APlayerCharacter::Landed` (`PlayerCharacter.cpp:2474`) plays a fixed `LandSound`
and wants exactly the same treatment — and footstep VFX after that, snow puffs
and sand kick-up, off a parallel map in the same settings object.

If animals want footsteps, the trace and the lookup should move to a
`UFootstepAudioComponent` at that point rather than being copied onto
`AAnimalCharacter`. It is not worth the indirection for one pawn class today.
