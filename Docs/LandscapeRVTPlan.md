# Landscape — distance tiling, and the Runtime Virtual Texture that pays for it

Written 2026-09-22. Not started. Began as "make distant terrain use a bigger
texture scale", turned into a plan to restructure the landscape material around
a Runtime Virtual Texture, because the naive version of the first thing is
expensive and the RVT makes it free. Nothing here is implemented; no assets have
been touched.

---

## The original problem

Distant terrain reads as a tiling pattern. The fix asked for was: keep texture
scale as-is up close, and past ~200m switch to a scale about 3x larger, so the
repeat frequency drops and the pattern stops reading as a grid.

That instinct is correct. The direct implementation has two problems, one fatal
and one merely expensive.

---

## What the landscape material looks like today

`Content/Assets/Materials/M_Landscape.uasset` is about as simple as a landscape
material gets:

```
LandscapeLayerCoords ──→ TextureSample ×3 (B / N / ORM)  ──┐
                          per layer                        LandscapeLayerBlend ──→ outputs
```

Four layers — Grass, Snow, Sand, Forest_Path — drawing from Megascans surfaces
under `Content/Fab/Megascans/Surfaces/`. Twelve `TextureSample` nodes total.

There are **no scalar parameters at all**, and `MI_Landscape` overrides nothing.
`MappingScale` is a fixed float property on the `LandscapeLayerCoords` node, so
tiling is currently not adjustable without recompiling the material. That means
step one of any version of this work is the same: expose tiling as parameters.

Landscapes exist in five maps — `L_MainLevel`, `L_Island`, `L_TestLevel`,
`L_BartLevel`, `L_BartLevel2`. `L_MainLevel` holds a single `Landscape_0` actor
in the persistent level; none of these are World Partition maps.

---

## The fatal mistake to avoid

Do not lerp the **UVs** between two tiling scales.

It compiles, and it looks right in a screenshot. But the UVs then depend on
camera distance, so the texture slides across the ground as you walk. In a
first-person game with the camera two metres off the terrain this is extremely
obvious, and it cannot be tuned away — it is inherent to the approach.

Sample the texture **twice** instead, at two fixed world-space scales, and lerp
the **results**. Both UV sets are static in world space, so nothing swims; it is
a cross-fade between two stable patterns.

---

## The direct version, and why it is not enough

The blend itself, as a Material Function (call it `MF_DistanceTiledSample`),
inputs `TexObject` / `NearTiling` / `FarTiling` / `BlendStart` / `BlendEnd`:

```
LandscapeLayerCoords ──┬── Multiply(NearTiling) ── TextureSample(TexObject) ──┐
                       └── Multiply(FarTiling)  ── TextureSample(TexObject) ──┤
                                                                        Lerp (A=near, B=far)
CameraPositionWS ──┐                                                          │
                   Distance ── SmoothStep(Min=BlendStart, Max=BlendEnd) ──────┘ (Alpha)
AbsoluteWorldPos ──┘
```

`SmoothStep` is a native node in 5.8 (`MaterialExpressionSmoothStep.h`), and
`CameraPositionWS` / `AbsoluteWorldPosition` are LWC-safe.

Numbers worth writing down:

- UE units are cm. 200m is `BlendStart = 20000`. Give the band real width —
  `BlendEnd = 45000` or so — or there will be a visible ring on the ground.
- "3x bigger texture" means **fewer** tiles, so `FarTiling = NearTiling / 3`.
  Easy to get backwards.
- Avoid a whole-number ratio. At exactly 3:1 the far pattern re-aligns with the
  near pattern every three tiles and partly reinforces the repetition being
  fought. Something like 1 : 0.137 (≈7.3x) is better.

**The cost problem.** Applied to all twelve samples this becomes twenty-four,
which blows the 16-sampler limit and fails to compile. Workable, with
compromises:

- Set *Sampler Source* = `Shared: Wrap` on every sample. Shared samplers do not
  consume the 16 slots.
- Skip the far sample on Normal and ORM — they contribute almost nothing at
  200m+. Distance-blend BaseColor only, keep near-tiled ORM, and lerp the normal
  toward flat `(0,0,1)` on the same alpha. That last part actively helps, since
  it kills specular aliasing on distant terrain. Four extra samples instead of
  twelve.

So it is buildable. It is just a permanent per-pixel tax on the largest thing on
screen, and it constrains every future landscape material decision. Which is
what the RVT removes.

---

## The cheaper alternative, if the RVT is too much work

Macro variation. Keep single-tiled samples, and multiply the blended result by
one large-scale (≈1 tile per 50m) grayscale noise texture, faded in over
distance with the same `SmoothStep`. **One** extra sample total.

It breaks up the repetition *read* without fixing the underlying tiling, so it
is a weaker fix. But it is an hour of work rather than a day, and it may simply
be enough. **Try this first** before committing to anything below — if it looks
fine in game, the rest of this document is optional.

---

## What a Runtime Virtual Texture actually is

A cache for **material evaluation**, not for lighting.

Define a box over the landscape. The engine renders the landscape material's
surface attributes — BaseColor, Normal, Roughness, Specular — into a large
sparse texture, where only the pages currently visible actually exist in memory.
A page is rendered when first seen and then not again until invalidated.

Dynamic lights, shadows and time of day all still work normally on top of it. It
caches "what colour is this dirt", not "how is it lit". This is the part people
get wrong when they first hear about it.

**What it fixes by itself:** shimmer and aliasing on distant terrain. The RVT has
fixed world-space texel density, so distant pixels read low mips of a
properly-filtered texture instead of undersampling 4K Megascans source.

**What it does not fix:** the repeating pattern at 100–400m. That is a content
problem, not a filtering problem. The distance blend above is still needed. The
RVT is what makes it cost nothing.

---

## The material restructure — the actual trick

One material, `M_Landscape`, split into two halves:

```
[expensive half]  LandscapeLayerBlend (4 layers × near+far samples)
                        └─→ Runtime Virtual Texture Output node
                            (pins: BaseColor, Specular, Roughness, Normal)

[cheap half]      Runtime Virtual Texture Sample (RVT_Terrain)
                        └─→ the normal BaseColor / Normal / Roughness / Specular
```

UE compiles separate shader permutations for the virtual-texture pass and the
base pass. In the base-pass permutation the expensive branch is dead code and is
stripped; in the VT pass the sample branch is stripped. The main pass becomes
**one** texture fetch regardless of how elaborate the layer blend becomes.

This is the whole argument for the approach. Once the main pass costs one fetch,
"should I add twelve more samples for distance blending" stops being a question,
and the sampler limit stops being a constraint.

The `Runtime Virtual Texture Output` node's pins are `BaseColor`, `Specular`,
`Roughness`, `Normal`, `WorldHeight`, `Opacity`, `Mask`, `Displacement`, `Mask4`
(`MaterialExpressionRuntimeVirtualTextureOutput.h`).

### The catch everybody hits

Near-field detail is now capped by RVT texel density, so the ground underfoot
goes soft. The fix is one high-frequency detail sample in the cheap half, blended
in over the first ~10–20m — the same `SmoothStep(Distance(CameraPositionWS,
AbsoluteWorldPosition))` construction, with the near and far roles swapped.

Both techniques end up in the material. Only the heavy one is confined to page
updates.

Texel density is `RVT size in px ÷ volume size in cm`. The default RVT is
256 tiles × 256px = 65536px. Over a 2km map that is ~3cm/texel, which is fine.
Over 8km it is ~12cm/texel, which is visibly soft close up and leans much harder
on the detail layer.

---

## What would need to be created

**1. `RVT_Terrain`** — a Runtime Virtual Texture asset.

- *Virtual texture content* = `Base Color, Normal, Roughness, Specular`
  (already the default).
- *Size of the virtual texture in tiles* and *Size of each virtual texture tile*
  are **power-of-two exponents, not literal values**. Defaults of 8 and 2 mean
  256 tiles of 256px = 65536px. This trips people up constantly.
- *Enable texture compression* on; *Enable adaptive page table* is worth trying
  if the map is large relative to the populated area.

**2. A Runtime Virtual Texture Volume actor** per level.

- Set *Virtual Texture* to `RVT_Terrain`, tick *Snap To Landscape*, set the
  landscape as *Bounds Align Actor*, press *Set Bounds*.
- Bad bounds are the number one cause of "my RVT is blurry" — a volume twice the
  size of the landscape halves the resolution.
- Shortcut: the Landscape actor has a *Create Runtime Virtual Texture Volumes*
  button that places a correctly-fitted volume.

**3. Landscape actor settings**, under the Virtual Texture category:

- *Draw in Virtual Textures* → add `RVT_Terrain`
- *Draw in Main Pass* → leave `Always` (the landscape both writes and reads)
- *Virtual Texture Num LODs* (default 6) and *Virtual Texture LOD Bias* — tune
  if page rendering shows up as a cost

**4. The build step.** On the volume, set *Build Levels* to 6–8 and press
*Build Streaming Mipmaps*. This bakes the coarse mips into a real texture asset
so distant terrain is correct the instant a level loads rather than popping in.

It is a **manual step that must be redone** whenever the landscape material or
its layers change. Expect to forget this at least once and to be confused by the
result.

---

## Project-specific risks

**Substrate is on.** `Config/DefaultEngine.ini` sets `r.Substrate=True`. The RVT
Output node feeds explicit BaseColor/Normal/Roughness/Specular pins, so it should
be independent of Substrate — but that path was not confirmed clean in 5.8 from
reading the engine source, and the RVT material shaders
(`Engine/Shaders/Private/VirtualTextureMaterial.ush`) contain no Substrate
branches either way. **Verify this before investing any real time.** If Substrate
and RVT output do not get along, the whole plan changes and the macro-variation
route becomes the answer.

**Virtual texture support is already enabled.** `r.VirtualTextures` defaults to 1
(`Engine/Private/Texture.cpp:67`) and the project does not override it. Nothing
to switch on.

**Not on World Partition.** Five landscapes across five maps, all classic
persistent levels. RVT works fine this way, but at the 64-player map scale being
targeted, World Partition is likely eventually — and it changes how RVT volumes
stream. Worth deciding the order of those two pieces of work before starting
either.

**Five levels, five setups.** Each landscape needs its own volume actor and its
own mip build. Probably one RVT asset per map rather than a shared one, since the
volume transform defines the world→UV mapping and two loaded volumes sharing an
asset would conflict.

**Git churn.** The baked streaming-mips asset is a real cooked texture under
`Content/`. `L_TestLevel.umap` and `L_BartLevel2.umap` are already 40MB+ each;
this adds more binary churn to a repo where merges are already unpleasant.

---

## What it costs at runtime

- **VRAM** — the physical page pool only, not the full virtual size. Tunable via
  `r.VT.PoolSizeScale`.
- **Hitching on fast movement** — flooding the page-update queue spikes frames.
  Mitigated by streaming low mips and `r.VT.MaxUploadsPerFrame`. If vehicles or
  parachuting ever land on the roadmap, budget time here.
- **Terrain deformation** — craters, worn paths, anything editing the landscape
  at runtime needs its RVT pages invalidated (*Enable continuous page updates*,
  or manual invalidation). Doable but real work. If runtime terrain modification
  is planned, decide that now, because it materially affects whether RVT is the
  right call.
- **Nothing on the server.** Purely client-side rendering. Nothing replicates;
  dedicated servers never render it.
- Landscape grass output is unaffected.

---

## Sequencing, when this gets picked up

1. **Try macro variation first.** One extra sample, an hour of work. If distant
   terrain looks acceptable afterwards, stop — everything below is unnecessary.
2. **Spike Substrate + RVT Output** on a throwaway material. Thirty minutes,
   derisks the entire plan.
3. **Build the full thing on `L_BartLevel` only.** Do not touch the shared
   levels until it works.
4. **Measure** with `stat GPU` and `r.RVT.Debug`, then decide whether the
   near-field detail layer is actually needed or whether RVT density is already
   sufficient.
5. **Then** add the distance blend to the expensive half, and roll out to the
   remaining four levels.

Steps 1 and 2 are cheap and independent. Everything after step 3 is a day or
more, plus tuning.
