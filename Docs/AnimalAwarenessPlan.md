# Animals — awareness radius and aggro

Written 2026-11-10. Follows on from `AnimalsReturnPlan.md` part 3 (AI feel).
Two changes to `AAnimalAIController`: animals notice anyone who gets close, and
an animal that commits to a chase keeps going until it can't reach the player.

---

## Where things stand

- **Sight is the only sense.** Animals notice players through the engine's
  `UAIPerceptionComponent` sight sense: an 18 m range and a 90° cone (45° either
  side of forward). A player who comes up from the side or behind is invisible
  to the animal until its patrol happens to turn it round. The sight sense also
  time-slices its line traces across every animal × player pair, so even a
  player in the cone can wait a moment to be noticed.
- **Decisions are already fast.** `RunDecision` runs every 0.1 s, or every
  0.5 s when no player is within 60 m. The delay is in perception, not the
  decision loop.
- **A chase runs on memory.** `CHASING` heads for where the target was last
  seen and gives up `TargetMemoryTime` (6 s) after losing sight of it. Arriving
  at the last-seen spot with the target gone drops the animal back to `ALERT`.
- **Nothing checks reachability.** A player standing in a base or on a rock the
  navmesh doesn't reach gets a partial path. The animal runs to the end of it
  and stands there.

---

## Awareness radius

Any player inside an animal's awareness radius is noticed, whichever way the
animal is facing. It sits alongside sight: the cone is long-range vision ahead,
the radius is close-range sensing all round.

- Checked by the controller itself in `RunDecision`, not by the perception
  system, so a player is noticed within one decision (0.1 s).
- **Crouching shrinks it.** A crouched player is noticed only inside
  `CrouchedAwarenessRadius`. `bIsCrouched` on the server is authoritative, since
  the server runs the player's movement.
- **Walls block it.** A player inside the radius is only noticed if one line
  trace on `ECC_Visibility` from the animal's eyes reaches them. Building pieces
  and terrain block it, so an animal doesn't sense a player through a base wall.
- Noticing works exactly like being seen. The player becomes a candidate
  target, and the animal's behaviour type decides what happens. A `CHILL`
  animal, or a `PROVOCABLE` one that hasn't been hit, notices and carries on.
- Tunable per species on `AAnimalCharacter`.

### Cost

The controller already loops over every player each decision to find the
nearest one. The awareness check runs in that same loop: a distance check per
player, and a line trace only for a player already inside the radius. At a few
metres that is rarely more than one or two players per animal, so the traces
stay cheap even with 64 players.

---

## Aggro

Once an animal commits to a chase, it has *aggro* on that player. Aggro is
simply being in `CHASING` or `ATTACK`, so it needs no state of its own.

- **It knows where the target is.** While aggro'd, the animal tracks the
  player's actual position every decision, whether it can see them or not.
  `TargetMemoryTime` and the last-seen memory go away.
- **It stays on one target.** It doesn't switch to whoever happens to be
  nearer mid-chase.
- **It can only attack a target it perceives.** Entering `ATTACK` still needs
  the target in sight or in the awareness radius, so an animal never swings
  through a wall at a player it is tracking.
- **It ends when:**
  - the target dies or disconnects → `PATROL`
  - the target has been unreachable for `UnreachableGiveUpTime` → `RUN_AWAY`
  - the animal dies
- A `PROVOCABLE` animal keeps its aggro after its provocation runs out. The
  provocation only decides whether it starts a chase.

### Unreachable

Each time the chase repaths, the path is checked:

- the path request failed, or
- the path is partial and ends further than `AttackRange` from the target.

Either means *unreachable*. A path that ends within `AttackRange` counts as
reachable, so a player standing just off the navmesh edge can still be hit.

A jumping player is briefly off the navmesh and fails a path query, so one bad
result is not enough. The animal gives up only once the target has stayed
unreachable for `UnreachableGiveUpTime` (2 s). While it is unreachable, the
path is re-requested every decision so landing clears it straight away. That
re-request lasts at most the give-up time.

### Giving up

The animal flees from the player (`RUN_AWAY`, the same as a passive animal) and
then ignores that player for `GiveUpIgnoreTime`. Without that, an animal whose
patrol area is next to a base would see the player again, charge, give up and
flee, over and over.

---

## Tunables (on `AAnimalCharacter`, per species)

| Value | Default | Meaning |
|---|---|---|
| `AwarenessRadius` | 400 | Noticed from any direction inside this |
| `CrouchedAwarenessRadius` | 200 | The same for a crouched player |
| `UnreachableGiveUpTime` | 2 | Seconds the target must stay unreachable before the animal gives up |
| `GiveUpIgnoreTime` | 20 | Seconds the animal ignores a player it gave up on |

`TargetMemoryTime` is removed.

---

## Build steps

1. **Tunables** on `AAnimalCharacter`: the four above, and remove
   `TargetMemoryTime`.
2. **Awareness check.** One player loop per decision that finds the nearest
   player, for the distance throttle, and fills the set of players inside the
   awareness radius with line of sight. `UpdateTarget` picks from sight plus
   awareness, and skips an ignored player.
3. **Aggro.** In `CHASING` and `ATTACK` the target is locked and its position
   refreshed every decision. Remove `HasTargetMemory`. `ATTACK` needs the target
   perceived.
4. **Reachability.** Check each chase path. Give up after
   `UnreachableGiveUpTime`, flee and ignore the player.
5. **Build**, then test.

## Testing — 2-client PIE

- Walk up behind a deer: it notices at about 4 m and bolts. Crouched, you can
  get to about 2 m.
- Stand behind a wall next to a patrolling animal: it doesn't notice you.
- Get a bear chasing you, break line of sight and keep running: it keeps
  following.
- Climb onto something the navmesh doesn't reach, or stand inside a base: the
  bear runs to the closest spot, gives up after about 2 s and flees. It doesn't
  come straight back.
- Jump while a bear is chasing you: it doesn't give up.
- Kill the target player mid-chase: the bear goes back to patrolling.
- Test as host (listen server) and as a client.
