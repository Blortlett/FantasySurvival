# Rock monster — dormant ambusher

Written 2026-11-09. Agreed with John before starting, scaled down to about
3 m tall.

The rock monster sits in the world looking like a boulder. When a player hits
it (pickaxe, spell, anything that does damage), it unfolds into its full form,
then hunts and fights like a hostile animal. First pass only: wake, walk,
attack, die.

---

## Where things stand

Taken from `Content/Georgias_Work/Animals/Rock_monster/` through the editor on
2026-11-09.

- **Four working imports of one rig.** `Rock_activate_-30_0`,
  `Rock_attack_102_132`, `Rock_idol_0-30` and `Rock_scream_62-102` each came in
  as their own mesh, skeleton and physics asset. All four meshes are the same
  58-bone biped (`Base-HumanPelvis` at the root), 5,938 vertices, one material
  slot (`blinn1`). This is the same situation the dragon was in.
- **Clip lengths.** Activate 1.0 s (30 frames), attack 1.0 s (30), idle 1.0 s
  (30), scream 1.33 s (40). No root motion.
- **The walk did not import.** `Rock_walk_31-61` is a skeletal mesh with no
  skeleton and no animation. There is no walk clip in the project. It needs
  re-exporting from the source file with the animation included.
- **It is big.** The reference pose is about 5.2 m tall and 5.2 m across. The
  navmesh has one agent, sized for the bear: 1 m radius, 2 m tall.
- **The animal code already fits.** `AAnimalCharacter` and
  `AAnimalAIController` already do patrol, chase, windup-and-strike and death.
  Tool swings and spells both call `UHealthComponent::DamageActor` on anything
  with a health component, which raises `OnHit`, so a pickaxe swing on the rock
  already reaches the animal.

---

## Design

### Two new states, not a new class

The rock monster is an `AAnimalCharacter` with `BehaviourType = HOSTILE` and a
new flag, `bStartsDormant`. Two states go on the end of `EAnimalState`
(appended, so existing Blueprints keep their values):

- `DORMANT`: a rock. No decisions, no perception, no movement.
- `WAKING`: playing the unfold. Still no decisions. Lasts `WakeDuration`
  (default 1.0 s, the activate clip's length).

Any animal can use this, not only the rock monster, so it lives on the base
class rather than a subclass.

### The wake

1. With `bStartsDormant` set, the pawn starts in `DORMANT` on every machine,
   set before replication rather than by it, so no client ever sees a frame of
   the standing pose.
2. The first hit, on the server, moves it to `WAKING` and starts a timer.
   The damage still applies.
3. When the timer fires, the attacker becomes the controller's target, as if
   just seen, and the animal goes straight to `CHASING`. Without that, an
   attacker standing behind it (outside the vision cone) would be ignored.
4. From then on it is an ordinary hostile animal. It does not go back to
   being a rock this pass.

A killing blow while dormant kills it without waking it.

### Cost at scale

A dormant monster should cost close to nothing, since a 2 km map could hold
dozens of them and most will never be touched.

- Perception is switched off while `DORMANT` and switched on at the wake.
- The movement component stops ticking while `DORMANT`.
- The actor is net dormant while `DORMANT` (`DORM_Initial`) and woken by the
  hit. Nothing about it changes, so nothing needs sending.
- The controller's decision timer returns straight away while `DORMANT` or
  `WAKING`.

### Late joiners

The state replicates as it already does. A player who joins while it is
dormant sees the rock pose. One who joins while it is awake sees it standing.
One who joins mid-unfold sees the unfold start from the beginning, which is
under a second and not worth fixing.

### Animation

1. **Fix the skeletons.** **Replace Skeleton** on the activate, attack and
   scream `_Anim` assets, onto `Rock_idol_0-30_Skeleton`, as was done for the
   dragon. Not Compatible Skeletons: that bent the dragon's clips. The three
   spare meshes, skeletons and physics assets can then be deleted.
2. **The wake and the attack are played from C++** as dynamic montages
   through `DefaultSlot`. The editor MCP cannot create anim graph nodes, so
   this keeps the AnimBP down to three nodes that are quick to build by hand.
   `UAnimalAnimInstance` gains `WakeAnimation`, `AttackAnimation` (used when
   no `AttackMontage` is set) and `MontageSlot`.
   - `DORMANT`: the wake clip starts with no blend-in and is paused on its
     first frame.
   - `WAKING`: resumed. A client that joins mid-wake, never having held the
     disguise, plays it from the start. A copy that did hold it never
     replays it: the clip and the server's wake timer end together, so a client
     can still read `WAKING` while the wake blends out. Replaying there made the
     unfold play twice in the first test.
   - Awake with the wake still held: stopped. That only happens to a late
     joiner whose animal is already awake.
3. **`ABP_RockMonster`**, parented to `AnimalAnimInstance`, targeting
   `Rock_idol_0-30_Skeleton`. AnimGraph: Sequence Player (idle, looping) →
   Slot `DefaultSlot` → Output Pose. Defaults: `WakeAnimation` = activate,
   `AttackAnimation` = attack. When the walk clip arrives, the Sequence Player
   becomes a 1D blend space on `GroundSpeed`.

Until the walk is re-exported he slides around in his idle. Everything else
works without it.

### Size

A 5.2 m monster on a navmesh built for a 1 m-radius agent will path through
gaps it does not fit through and catch on trees. Two ways out:

- **Scale him down** to about 3 m tall (scale ~0.6). The bear-sized agent
  roughly fits, and nothing else changes. Recommended for this pass.
- **Keep him at 5 m** and add a second, large navmesh agent. That is a second
  navmesh to build and hold in memory. Worth it only if he has to be that big.

### Death

No corpse this pass. With no `CorpseClass` the pawn ragdolls on the idle
physics asset and disappears, as the wolf does. A harvestable rubble corpse
that drops stone is the obvious next step.

---

## Build steps

1. Editor: Replace Skeleton on the three clips onto `Rock_idol_0-30_Skeleton`.
2. C++: `DORMANT` and `WAKING` states, `bStartsDormant` and `WakeDuration` on
   `AAnimalCharacter`, the wake on hit, attacker seeding, and perception,
   movement and net dormancy off while dormant. **Done.** The pawn sets
   `DORMANT` before `Super::PostInitializeComponents`, because that is where it
   spawns its controller. Any state change wakes the actor's net dormancy, so a
   killing blow on a dormant monster still replicates. After the wake the
   controller seeds the attacker as its target and calls `ResolveAlert`
   directly. The wake stands in for ALERT's reaction pause.
3. Build and fix every error. **Done.**
4. Editor: `ABP_RockMonster` (by hand, three nodes), and `BP_RockMonster`
   (`Rock_idol_0-30` mesh, `blinn1` material, capsule sized to the mesh,
   `HOSTILE`, `bStartsDormant` on). Place two on `L_Island`. **Done.**
   `BP_RockMonster`: mesh scale 0.6 at z −155, yaw −90; capsule radius 80,
   half-height 155; 300 health; walk 150, run 450; attack range 250, windup
   0.5, damage 40, cooldown 2; the mesh ticks only montages when not rendered.
   The two are in the `Animals` folder, 20–30 m inland from the player starts.
5. Test with two PIE clients (dedicated server) and as listen server: the rock
   pose on both clients, the unfold on the first hit from either player, chase
   and attack, death. **Partly done (2026-11-09, one client):** hides, wakes on
   a hit, chases and kills. The double unfold was fixed with Live Coding.
   Not yet tried: two clients, listen-server host, killing it.
6. John tunes health, damage, speed and size.
7. Later: the walk clip, a scream after the unfold (`ROAR`), a stone corpse,
   spawning, and going back to sleep after losing its target.

---

## Follow-up, 2026-11-11: reach and the wake scream

- **Walk.** `Rock_walk` re-exported on `Rock_idol_0-30_Skeleton`. The idle
  Sequence Player becomes `BS_RockMonster`, a 1D blend space on `GroundSpeed`
  (idle at 0, walk at 150, axis to 450), built by hand.
- **Reach.** `AAnimalCharacter::AttackReach` is the distance checked when the
  blow lands. `AttackRange` is only the distance a swing starts from. The strike
  uses the larger of the two, so 0 leaves every other animal as it was. The
  rock monster starts its punch close and still connects on a player who backs
  off during the windup.
- **Lunge.** Reach alone was not enough: the animal stood still through the
  windup (about 0.6 s with decision ticks) while a player backed off at
  300–600 cm/s. `AttackLungeSpeed` keeps it moving towards the target during
  the windup with one `MoveToActor`, stopped at the strike. 0 keeps the old
  standing swing. `BP_RockMonster`: 450.
- **Scream.** `WakeRoarDuration` on the pawn puts the animal in `ROAR` after
  `WAKING`, once it has the attacker as its target. The controller stops it,
  turns it to face the target and resolves the alert when the timer ends.
  `UAnimalAnimInstance::RoarAnimation` plays through `MontageSlot` each time
  the state changes to `ROAR`, so a late joiner sees it from the start.
  `BP_RockMonster`: `WakeRoarDuration` 1.33. `ABP_RockMonster`:
  `RoarAnimation` = `Rock_scream_62-102_Anim`.
