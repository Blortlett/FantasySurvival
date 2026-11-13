# Unarmed magic: gust strike and hand flame

This replaces Rust's starter rock and torch. Instead of spawning with items, every player always has two pieces of hand magic, available whenever nothing is equipped:

- **Gust strike** (left click). A scooping chop of the hand throws a small, dense gust of wind at whatever is at the centre of the screen. It harvests nodes slowly and badly.
- **Hand flame** (hold right click). The player raises an arm and a small flame appears in the hand. It lights the area around them.

There's no item, so there's nothing to suicide-farm, stash or drop, and the inventory stays uncluttered. The first crafted axe or pickaxe should feel like a clear upgrade.

**Status:** planned, not started. **2026-11-13: the gust strike is replaced by a plain punch, see `UnarmedPunchPlan.md`.** The hand flame below still stands.

---

## Behaviour

### Unarmed

- **Unarmed** means *no item equipped*. The hotbar can be completely full while the player has nothing equipped.
- Holding food, a building plan or anything else is *not* unarmed. Only the empty-handed state gets the gust and the flame.

### Gust strike

- Uses the existing tool swing flow: a camera raycast, a server-validated hit, then the gather math.
- **Animation:** a karate-chop swing that looks like the player is scooping the air and pushing it forward. The hand never touches the target. The impact is shown by VFX.
- **Reach: 150cm from the camera.** At standing eye height (about 160–170cm) the player can't quite hit the ground directly below them. Crouched (about 100cm) they reach it easily.
- **Gathering:** slow and inefficient compared with an axe or pickaxe, through a low `DefaultGatherRate` and/or low `GatherRates`. As with any tool, a node's yield belongs to the node. A weak strike just takes more swings for the same total.
- **Combat:** rock tier. Technically lethal, mostly a joke. Uses a low `CombatDamage`.
- **Melee only.** No ranged bolt, so freshly spawned players can't snipe each other. A ranged cantrip could be a later learned or crafted upgrade.
- **Cost:** none.

### Hand flame

- **Hold right click** while unarmed to raise the arm and hold a flame. Releasing right click lowers it.
- **Size:** somewhere between a candle and a torch. Still open: does it grow from candle to torch size over a short ramp after you start holding, or stay one size?
- **Cost:** free. It already gives away the player's position at night, and that's its balance.
- **You can't strike while holding the flame.** Holding right click blocks left click. The arm that holds the flame is busy, the same way you can't torch and rock at once in Rust.
- Must be **replicated** so every player sees who's holding a flame.

---

## Impact VFX ownership

There are two separate effects, owned by different things.

| Effect | Example | Owner | Why |
| --- | --- | --- | --- |
| **Material response** | wood chips, stone dust | the **resource node class** | depends on what was hit. An axe and the gust kick up the same chips from a tree. |
| **Strike effect** | the gust's burst of air on contact | the **unarmed strike data** that the player references | depends on what did the hitting. An axe has none. |

- Both play **only when the target is a resource node.** Hitting a wall, a building piece or a player plays neither. On a miss you only see the gust *trail*, which belongs to the swing VFX, not the impact.
- The material response sits on the node class's defaults, not per instance, so it costs nothing per node.
- **The first hit on painted foliage** happens before the node actor exists. `UHarvestSettings::FoliageNodeClasses` already maps the hit mesh to the node class, so that hit reads the effect from that class's defaults.

---

## Flame lighting and shadows

Current renderer, from `Config/DefaultEngine.ini`:
- **Lumen is off** (`r.DynamicGlobalIlluminationMethod=0`, `r.ReflectionMethod=0`). The flame lights surfaces directly with no bounce. That's cheaper, and it gives a harsh, high-contrast look similar to Rust.
- **Virtual Shadow Maps are on** (`r.Shadow.Virtual.Enable=1`). A shadowed point light covers all six cube directions. A light held in a moving hand keeps invalidating its shadow cache, so every shadowed flame has a real per-frame cost. With 64 players, a cluster of shadowed flames near a base would hurt frame rate.

For reference, Rust has a **Max Shadow Lights** graphics setting, and setting guides put it at 0 even in quality presets. That suggests shadowed local lights are expensive and optional there too.

### Tiers

1. **Your own flame casts shadows.** You're the one walking into the dark room, and that's where shadows earn their cost.
2. **Other players' flames light surfaces without casting shadows** by default. A **"Max shadowed flames"** scalability setting (0–N, nearest first) lets high-end machines shadow more.
3. **Small attenuation radius.** It's a hand flame, and a smaller radius is also cheaper under VSM.
4. **Distance-cull the light, never the flame VFX.** Past some distance the point light turns off, but the flame stays visible. **The visible flame is the balance mechanism**, so it has to look the same on every player's settings. No setting may hide other players' flames or make your own less visible.

### Self-shadowing

The light sits in the owner's hand, so the owner's own arm and body would throw huge shadows across the room. The flame light must ignore the owner's own meshes: the first-person arms and the hidden-to-owner third-person body.

---

## Code touchpoints

Today, every step of a swing requires an equipped `UToolItemData` and returns early without one:

- `APlayerCharacter::PerformToolHit` casts `GetEquippedItem()` to `UToolItemData` and returns if it isn't one (`PlayerCharacter.cpp:1486`).
- `APlayerCharacter::Server_ToolHit_Implementation` reads the active equippable from `EquipmentComponent` and returns if there isn't one (`PlayerCharacter.cpp:1794`).

### Planned changes

- **Unarmed tool fallback.** Add a default unarmed `UToolItemData` asset that the pawn references and falls back to when nothing is equipped, both in the client-side swing/hit path and in the server's hit validation. `Reach`, `Damage`, `CombatDamage`, `GatherRates`, `DefaultGatherRate` and the sounds then all come from data, and the raycast, the server check and the gather math stay unchanged.
- **Strike effect.** A Niagara reference for the gust's on-contact burst, held with the unarmed strike data.
- **Material response.** A Niagara reference on the resource node class (keyed by material if that's ever needed). It's spawned at the hit point when a tool hit lands on a node, including the first hit on painted foliage, using the node class's defaults.
- **Hand flame.**
  - Replicated "flame held" state.
  - A secondary-input path while unarmed: hold to raise, release to lower.
  - Strikes are blocked while the flame is held.
  - Point light plus Niagara flame on a hand socket.
  - Shadow tiers, a "Max shadowed flames" scalability setting, a light distance cull that leaves the VFX alone, and owner-mesh shadow exclusion.

---

## Content (user-sourced)

- Gust strike montage: the karate-chop scoop.
- Gust trail VFX (swing) and gust burst VFX (impact).
- Material response VFX per node type: wood chips, stone dust.
- Hand flame raise/hold/lower animation or pose.
- Hand flame Niagara, candle to torch sized.
- Gust swing and impact sounds.

## Open questions

- Does the flame grow from candle to torch size over a ramp, or stay one size?
- The light's cull distance and the default for "Max shadowed flames".
- Exact gather rates and combat damage for the gust. Tune in play.
