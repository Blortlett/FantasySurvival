# Tree fall — collapsing three meshes into one

Written 2026-09-22, after talking the shape through with John. Records why
`ATreeBase` dropped its stump and skeletal top, what the fall costs now, and the
recipe for adding a tree species. Implemented; builds clean against UE 5.8.

Supersedes the mesh arrangement described under "1. Trees" in
[HarvestingSystemPlan.md](HarvestingSystemPlan.md). Everything that document says
about replication, timing, easing and the depletion sequence still holds — only
the number of meshes changed.

---

## What it was

Three meshes for two states:

| Component | Type | Asset on `BP_Tree` | Shown |
|---|---|---|---|
| `StaticFullMesh` | `UStaticMeshComponent` | `Tree_OnePiece` | standing |
| `StaticMeshStump` | `UStaticMeshComponent` | `Tree_Log` | felled |
| `SkeletalMeshTop` | `USkeletalMeshComponent` | `RiggedTree4` + `BP_TreeAnim_C` | felled, and rotated |

At depletion the trunk was hidden and the other two were shown, and the top was
tipped over about its own origin — which had to sit at the cut, or the top swung
through the stump.

## What it is

One mesh, for both states:

| Component | Type | Asset on `BP_Tree` | Shown |
|---|---|---|---|
| `StaticFullMesh` | `UStaticMeshComponent` | `Tree_OnePiece` | always, and rotated |

At depletion nothing is hidden and nothing is shown. The trunk rotates about its
own origin, which is the mesh pivot at the base, so the tree tips over from
where it was planted.

```
ApplyDepletedState  -> note the time, enable tick
Tick                -> angle = FallAngle * curve(elapsed / FallDuration)
                       applied to the upright pose, not to the last frame
angle reaches full  -> disable tick
```

The property kept its name. Renaming it to something like `TrunkMesh` would have
orphaned `Tree_OnePiece` out of `BP_Tree`'s slot without a `CoreRedirects`
entry, which is the same trap `UToolItemData::FellingSound` is named around.

## Why

**The skeleton was doing no work.** `ApplyFallRotation` called
`SetWorldRotation` on the component. That function is `USceneComponent`'s, and
a static mesh component inherits it identically — there is no skeletal-specific
step in the fall and never was. The only thing a skeleton could have added is
bone deformation: a bend in the trunk, branches whipping. The fall is a rigid
tip of the whole component, so none of that was being asked for.

**It was costing more than nothing.** `BP_Tree` still had `BP_TreeAnim_C`
assigned as the top's anim class, so for the six seconds the top was visible it
evaluated an anim graph whose `ModifyBone` alpha is driven by a Blueprint
variable nothing sets. No deformation came out of it; the visible motion was
entirely the component rotation. On top of that the top was a skinned draw with
per-vertex weights and a per-frame `USkinnedMeshComponent` tick, where a static
mesh has none of the three.

**The saving is real but bounded.** It only applies to trees that are *actors*,
and standing trees are foliage instances — that is the whole point of
`AFoliageSuppressionState`. At any moment a server has dozens of node actors
alive, not thousands. Expect a cleaner frame and a much cleaner pipeline, not a
framerate change.

**The pipeline is the bigger win.** Adding a tree species was: rig it, make a
skeleton, make a control rig, make an anim Blueprint, author a stump, author a
top, put the top's pivot at the cut. It is now: assign a static mesh.

## What it costs

**The stump.** There is no marker left where a tree stood, and the tree is cut
flush at the ground rather than at chest height. This was the deliberate trade —
a stump needs the falling piece to pivot at the cut, which means it has to be a
separate mesh from the standing trunk. Rotating one mesh about an offset point
instead swings the below-cut portion out through the air where the stump would
be, which is visibly wrong.

If stumps come back later, the shape to add is a pair of optional slots —
`StumpMesh` and `TopMesh`, both static, both hidden until depletion, with
`ApplyDepletedState` falling the top instead of the trunk when they are filled.
That is additive: one branch at depletion, a cached pointer to whichever
component is falling, and no change to any tree that does not use them.

## Assets no longer referenced

Nothing in C++ or in the tree Blueprints reaches these any more:

- `Content/Assets/Mesh/Trees/RiggedTree4`
- `Content/Assets/Mesh/Trees/RiggedTree4_Skeleton`
- `Content/Assets/Mesh/Trees/RiggedTree4_PhysicsAsset`
- `Content/Assets/Mesh/Trees/CR_Tree`
- `Content/Assets/Mesh/Trees/BP_TreeAnim`
- `Content/Assets/Mesh/Trees/Tree_Log` (the stump)

Left in place rather than deleted. Check references in the editor before
removing any of them — `Tree_Log` in particular may be placed as set dressing
somewhere, and it is the one to keep if stumps ever return.

## Editor follow-up

**`BP_Tree`.** The `StaticMeshStump` and `SkeletalMeshTop` values are dropped on
next load, since the properties are gone. `StaticFullMesh` keeps `Tree_OnePiece`.
Delete the orphaned `FellDirection` Blueprint variable while you are in there.

**A new tree species**, start to finish:

1. Static mesh with its pivot at the base. A mesh you can paint as foliage
   already has this, because foliage painting needs it.
2. Blueprint child of `TreeBase`. Assign the mesh to `StaticFullMesh`.
3. `HealthComponent` max health — swings to fell.
4. `HarvestableComponent`: `ResourceType = Harvest.Wood`, and `Yields` holding
   `DA_Wood` at whatever total the tree is worth. **`Harvest.Wood`, not
   `Item.Resource.Wood`** — the wrong tag drops the axe to `DefaultGatherRate`
   and the tree takes about seven times too long.
5. Project Settings → Game → Harvesting → `FoliageNodeClasses`: map the **static
   mesh** to the new Blueprint. Without an entry, swinging at the painted
   instance does nothing at all.
6. In the Foliage editor, the foliage type needs Collision Enabled = Query (or
   Query and Physics) with a preset that blocks Visibility, and the mesh needs
   simple collision geometry. Without this the trace never returns the ISM
   component and step 5 is never reached.
7. Optionally tune `FallDuration`, `FallAngle`, `FallCurve` and `DespawnDelay`
   on the Blueprint. `DespawnDelay` wants to stay comfortably above
   `FallDuration` or the actor is destroyed mid-fall.

Nothing in that list is per-species art beyond the one mesh, which was the point.

## Still open

The fall does not know about the ground. A trunk going over on a slope
intersects terrain, and one going over into a cliff face passes through it —
collision is disabled at depletion (`AResourceNode::ApplyDepletedState`), so
there is nothing to stop it. Both were true of the three-mesh version too. A
ground trace along `FallDirection` at depletion could pick a clear bearing, or
shorten `FallAngle` to the slope, if it ever reads badly enough to be worth the
trace.
