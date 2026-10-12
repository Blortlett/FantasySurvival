# Projectile flyby audio

Written 2026-09-20. Agreed with John before starting. The C++ is written and
compiling; the editor setup below is still to do.

A fireball that passes you should rise in pitch as it comes and fall as it goes.
`MSS_FireballFlyBy` already does the pitch shifting; it exposes one float input,
`ApproachSpeed`, and everything below is about getting a truthful number into
that input on the machines that can hear it, and only those.

---

## The rule this answers to

**The tick is free. The voices are not.**

The per-frame game-side work is a normalise, a dot product and one
`SetFloatParameter`, which enqueues a small command to the audio render thread.
Forty bolts in the air at 30Hz is twelve hundred of those a second and it will
not show up in a profile.

What costs is that every live `MSS_FireballFlyBy` instance re-renders its graph
every audio block whether or not anybody ever touches `ApproachSpeed`. A
MetaSound voice is meaningfully dearer than a plain wave voice. At 64 players
throwing bolts, voice count is the whole budget.

So the ceiling is set in the editor — attenuation range and a concurrency cap —
not in C++. That is deliberate: it stays tunable by ear without a recompile.

## Who does the work

Nothing here replicates. The sound is not an event to be broadcast; it is a
thing each machine works out for itself from state it already has.

| Machine | Behaviour |
| --- | --- |
| Dedicated server | Nothing. No audio device, no component created, no tick. |
| Client | Every bolt in earshot gets a voice, including the ones it cast itself. |
| Listen-server host | Same as a client. It is a player too. |

The local part is the **listener**, not the caster. A bolt someone else threw
screaming past your head is the case this asset exists for, so gating on
ownership would silence the only interesting sound in the game. Every projectile
a machine knows about gets a voice; what makes it local is that the approach
speed is measured against that machine's own view point.

Your own bolt leaving your face and dropping in pitch is kept. It is correct and
it sounds right.

## The number

Approach speed is the rate at which the gap between bolt and listener is
closing. Positive closing, negative receding.

```cpp
const FVector ToListener = (ListenerLocation - GetActorLocation()).GetSafeNormal();
const float ApproachSpeed = (GetVelocity() - ListenerVelocity) | ToListener;
```

Measured this way rather than by differencing the distance frame to frame.
Replicated movement corrections make distance jump, and differencing a jumpy
signal gives a jumpy derivative, which you would hear as pitch warble on every
bolt a client is only simulating. The dot product has no such problem: it reads
velocity directly and a correction moves it smoothly.

For a bolt flying straight past a standing listener this sweeps `+Speed` through
`0` at the closest point and out to `-Speed`, which is the whole neeeee-yowww
shape for free with no curve to author.

The listener's own velocity is included. It costs one subtraction and it matters
when a player is sprinting toward an incoming bolt.

`ABarrierHighlightManager::GetLocalViewLocation` (`BarrierHighlightManager.cpp:170`)
already establishes how this project finds the local view point —
`GetFirstPlayerController()` then `GetPlayerViewPoint` — and the projectile
reuses it rather than inventing a second way.

## The units

C++ sends **raw signed centimetres per second**, unclamped and unmapped. The
MetaSound owns the mapping from that to semitones.

This is the whole reason the split is worth having: `Speed` is going to move
around while the game is being tuned, and when it does the fix is dragging the
`MapRange` input range in the MetaSound editor while listening, not editing and
recompiling C++. At the current `Speed = 3000` the range is ±3000.

## The C++

No new module dependency. `MetaSoundSource` is a `USoundBase`, and
`UAudioComponent::SetFloatParameter` is the supported route into a MetaSound
input, so `CoopSurvival.Build.cs` is untouched.

### `SpellProjectile.h`

One component and four data fields, in the existing `Projectile` categories:

```cpp
// The flyby, heard on every machine that can hear it and no machine that cannot.
UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
TObjectPtr<UAudioComponent> FlybyAudio;

UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
TObjectPtr<USoundBase> FlybySound;

// The float input on FlybySound that the closing speed is written into, in
// centimetres per second, signed.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
FName ApproachSpeedParameterName = "ApproachSpeed";

// Past this, no voice is started at all. Belt to the attenuation asset's
// braces: attenuation makes a far bolt silent, this stops it costing a voice.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
float MaxFlybyDistance = 6000.0f;

UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
float FlybyUpdateInterval = 0.033f;
```

Plus `virtual void Tick(float _DeltaTime) override;`, `void UpdateFlybyAudio();`
and `bool GetLocalListener(FVector& _OutLocation, FVector& _OutVelocity) const;`
— the last returning false when there is no local player to be a listener, which
is a dedicated server or a machine between levels.

### `SpellProjectile.cpp`

**Constructor.** `FlybyAudio` as a default subobject attached to
`CollisionSphere`, `bAutoActivate = false`. This mirrors `ACampfire::FireAudio`
(`Campfire.cpp:24`) exactly. Creating it here rather than spawning at runtime is
what puts the component in `BP_SpellProjectile`'s details panel, so attenuation
and volume are editable without touching code.

Tick flips to the `Campfire`/`TreeBase` shape:

```cpp
PrimaryActorTick.bCanEverTick = true;
PrimaryActorTick.bStartWithTickEnabled = false;
```

`UProjectileMovementComponent` runs on its own tick function, so throttling the
actor's tick to 30Hz does not touch flight. The graph smooths the parameter with
`InterpTo` anyway, which is what makes a low rate inaudible.

**`BeginPlay`,** after the existing setup: bail out of the audio half entirely on
a dedicated server, then arm the tick. It assigns the sound but does **not** play
it.

```cpp
const bool bHasEars = GetNetMode() != NM_DedicatedServer;

if (bHasEars && IsValid(FlybySound) && IsValid(FlybyAudio))
{
	FlybyAudio->SetSound(FlybySound);
	PrimaryActorTick.TickInterval = FlybyUpdateInterval;
	SetActorTickEnabled(true);
}
```

`TickInterval` is written from the field here rather than set in the constructor,
so `FlybyUpdateInterval` is the only number that decides the rate and the
Blueprint's own Actor Tick interval cannot disagree with it.

**`Tick` → `UpdateFlybyAudio`** owns the voice as well as the pitch, taking it and
handing it back as the bolt crosses the earshot boundary:

```cpp
const bool bInEarshot = ToListener.SizeSquared() <= FMath::Square(MaxFlybyDistance);

if (bInEarshot != FlybyAudio->IsPlaying())
{
	if (bInEarshot) { FlybyAudio->Play(); }
	else            { FlybyAudio->Stop(); }
}

if (!bInEarshot) { return; }

FlybyAudio->SetFloatParameter(ApproachSpeedParameterName, ApproachSpeed);
```

The boundary is checked every update rather than once at spawn, which is the
difference between working and nearly working: at `Speed = 3000` with a five
second life a bolt covers 150m, so one cast across the island starts well outside
a 60m earshot and arrives inside it. Testing distance only at `BeginPlay` would
leave exactly the incoming bolts silent.

The bolt's velocity is read off `ProjectileMovement->Velocity` rather than
`GetVelocity()`. It is correct on every machine and not just the server's:
`BeginPlay` sets it everywhere, and since a spell flies straight at a constant
speed the figure a client set for itself at spawn is still the figure when it
lands.

**Impact.** `Destroy()` takes the component and cuts the voice mid-sample. The
impact sound lands in the same frame and masks it, so the plain cut ships first.
If it turns out to click, the fix is spawning the flyby through
`UGameplayStatics::SpawnSoundAttached` with `bStopWhenAttachedToDestroyed = false`
so it outlives the bolt by the length of a fade — worth the complexity only if
the cut is audible.

Roughly fifty lines across the two files. No replication, no RPC, no new
dependency.

---

## Editor setup

Five things to touch, in this order.

### 1. `A_FlybyAttenuation` — new Sound Attenuation

`Content/Assets/Sounds/`, next to `A_DefaultAttenuation`. Right click →
**Audio → Sound Attenuation**.

`MSS_FireballFlyBy` currently reports `MaxDistance: 2097152` and has no
attenuation assigned, which means it is heard at full volume across the whole
island and is never distance culled. This is the asset that fixes that, and it is
the most important thing on this list.

| Setting | Value | Why |
| --- | --- | --- |
| Attenuation Shape | Sphere | |
| Inner Radius | `200` | Full volume within two metres. |
| Falloff Distance | `5800` | Puts silence at 6000, matching `MaxFlybyDistance`. |
| Distance Algorithm | Natural Sound | Rolls off the way ears expect. Linear over this range sounds wrong. |
| Enable Spatialization | checked | |
| Spatialization Method | Panning | Binaural is per-voice HRTF cost. Not at 64 players. |
| Enable Air Absorption | checked | Distant bolts go muffled for nearly free. First thing to turn off if audio CPU gets tight — it is a filter per voice. |
| **Enable Occlusion** | **unchecked** | The expensive one. Occlusion traces per voice; forty bolts would mean forty traces. Leave it off. |
| Enable Listener Focus | unchecked | First person, no focus behaviour wanted. |
| Enable Reverb Send | checked | Optional, but a flyby with no room on it sounds pasted in. |

### 2. `SC_FireballFlyby` — new Sound Concurrency

Same folder. Right click → **Audio → Sound Concurrency**. This is the voice cap,
which is the thing actually protecting the frame at scale.

| Setting | Value | Why |
| --- | --- | --- |
| Max Count | `8` | Eight simultaneous flybys is already a wall of sound. Drop to 6 if a firefight smears. |
| Limit to Owner | unchecked | The cap has to be global across all projectiles. Left checked, it caps each bolt against itself and does nothing. |
| Resolution Rule | Stop Farthest Then Prefer Newest | At the cap, the farthest bolt loses its voice to the new near one. The nearest bolt is always the one that matters. |
| Voice Stealing Scope | Global | |
| Retrigger Time | `0` | |

### 3. `MSS_FireballFlyBy` — settings on the asset

Open it and work in the Details panel, not the graph:

1. **Attenuation → Attenuation Settings** → `A_FlybyAttenuation`. Set on the
   source rather than the component, so the sound carries its own range wherever
   it gets used.
2. **Attenuation → Override Attenuation** → leave unchecked.
3. **Concurrency → Concurrency Set** → add `SC_FireballFlyby`.
4. **Sound → Virtualization Mode** → `Disabled`. The default keeps a silenced
   voice alive and playing to nobody; for a projectile that is pure waste.
   Disabled means an out-of-range bolt hands its voice back.
5. **Output Format** should already read **Mono** — it does in the asset, and it
   has to stay that way. A stereo source does not spatialise, and a flyby that
   does not spatialise is not a flyby.

### 4. `MSS_FireballFlyBy` — the graph

The graph is already the right shape: `ApproachSpeed` → `MapRange` → `InterpTo`
→ the Wave Player's `Pitch Shift`. Only the numbers need setting.

**`MapRange`:**

| Pin | Value |
| --- | --- |
| In Range A | `-3000` |
| In Range B | `3000` |
| Out Range A | `-3.0` |
| Out Range B | `3.0` |
| Clamped | checked |

`In Range` is ± whatever `Speed` on the projectile ends up being. It is 3000
today. **When `Speed` changes, this is the one place to change it** — nothing in
C++ needs editing.

`Out Range` is semitones, which is what the Wave Player's `Pitch Shift` takes.
Worth knowing where honest sits: a 30 m/s source against 343 m/s of sound is
about **+1.6 semitones** closing and **−1.5** receding. Real Doppler at fireball
speed is barely audible, so ±3 is deliberately about twice life. Push to ±5 for
cartoonish; somewhere past that it stops reading as a fireball.

Check `Clamped` — without it, a bolt that somehow exceeds `Speed` runs the pitch
off the end of the range.

**`InterpTo` → Interp Time:** `0.05` to `0.1`. This is what lets the game side
update at 30Hz without stepping audibly. Too high and the pitch visibly lags the
bolt passing you; 0.05 is a good start.

### 5. `BP_SpellProjectile`

Only after the C++ compiles. Open it, **Class Defaults**, `Projectile` category:

| Field | Value |
| --- | --- |
| Flyby Sound | `MSS_FireballFlyBy` |
| Approach Speed Parameter Name | `ApproachSpeed` (already the default) |
| Max Flyby Distance | `6000` (already the default) |
| Flyby Update Interval | `0.033` (already the default) |

Only **Flyby Sound** actually has to be set; the other three arrive with these
values from C++ and are there for tuning.

Then the gotcha worth being awake for. `BP_SpellProjectile` was saved while the
C++ had `bCanEverTick = false`, and a Blueprint can hold a stale copy of its
parent's tick settings. In **Class Defaults → Actor Tick**, confirm:

- **Start with Tick Enabled** — unchecked
- **Can Ever Tick** — **checked**

If `Can Ever Tick` is still unchecked after the recompile, tick it by hand and
save. It fails silently otherwise: the sound plays, the pitch never moves, and
there is nothing in a log to find.

**Tick Interval** needs nothing done to it — `BeginPlay` overwrites it from
`Flyby Update Interval` above, so whatever the Blueprint has is ignored.

`FlybyAudio` appears in the Components panel. It needs nothing done to it —
`Auto Activate` is already unchecked from C++ — but that is where a Volume
Multiplier goes if the flyby ends up louder than the impacts.

### 6. Hearing it

**Play As Listen Server**, 2 players, so the host path and the client path both
get exercised in one go. Fire past the other pawn, then walk the other pawn past
your own bolts.

Console commands that help:

- `stat sounds` — lists live voices. Where to confirm the concurrency cap holds
  and that out-of-range bolts have actually released their voices.
- `au.3dVisualize.Enabled 1` — draws attenuation spheres in the world, which
  makes a wrong falloff radius obvious at a glance.
- `stat unit` — for the claim at the top, that the tick does not register.

What right sounds like: pitch rising smoothly as the bolt comes in, sliding
through neutral as it passes closest, falling away behind. If the pitch falls on
approach, the sign is backwards — swap `Out Range A` and `Out Range B` rather
than touching C++.

---

## Left open

**The caster's own bolt gets a flyby.** Assumed, not confirmed. It costs a voice
per shot fired and it reads as the bolt leaving you. If a rapid-fire wand turns
that into a mess, the change is one check against `Caster` in `UpdateFlybyAudio`,
not a redesign.

**Other projectiles.** Nothing here is fireball-specific — it all lives on
`ASpellProjectile` with the sound as a data field, so an ice bolt is a new
MetaSound in `Flyby Sound` on its own Blueprint and no code at all.

**If audio CPU becomes the problem at 64 players,** in the order to reach for
them: drop `Max Count` on the concurrency asset, then `MaxFlybyDistance` and the
attenuation falloff together, then air absorption. Moving the update off actor
tick onto one local manager actor is the last thing to try, not the first — it is
already the cheapest part of this.
