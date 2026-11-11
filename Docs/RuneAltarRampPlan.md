# Rune Altar — infusion ramp

*2026-11-11*

The rune altar should be slow for a handful of runes and quick for a big
stack. The first rune of a run takes about a second; each rune after it takes a
little less, easing down to a quarter of a second. Infusing two runes is a
chore, infusing two hundred is convenient, and keeping an altar fed is worth
something.

---

## Where things stand

`ARuneAltar` runs a looping timer every `InfuseIntervalSeconds` (5 s). Each
tick spends one recipe's `RawRuneCost` from the input slot and adds
`InfusedRuneYield` to the output slot. `InfuseStartTime` is replicated and
reset every tick, and the panel's process arrow is drawn from it.

The altar stops itself the moment a tick can't be finished: input empty, or no
room in the output.

## The ramp

One *tick* is one use of the recipe (with the current 1:1 recipes, one rune).
Tick `n` of a run (counting from 0) takes

    Interval(n) = Min + (Start − Min) × Decay^n

with the defaults `Start = 1.0 s`, `Min = 0.25 s`, `Decay = 0.95`. Each tick
removes a fixed share of the gap still left to the floor, so the altar speeds
up quickly at first and settles onto the floor gently instead of hitting it.

The time to finish the first `n` ticks has a closed form:

    Total(n) = Min × n + (Start − Min) × (1 − Decay^n) / (1 − Decay)

The whole ramp only ever costs `(Start − Min) / (1 − Decay)` = 15 s on top of
the floor rate, however big the stack:

| Runes | Total | Average |
| --- | --- | --- |
| 1 | 1.0 s | 1.00 s |
| 10 | ~8.5 s | 0.85 s |
| 100 | ~40 s | 0.40 s |
| 500 | ~140 s | 0.28 s |

### When the ramp resets

- **Any stop resets it**: the stop button, running out of raw rune, the output
  filling up, or changing recipe. Otherwise a player could feed a few runes at a
  time and skip the slow start.
- **Topping up raw rune while it runs keeps the speed.** That is the reward for
  keeping the altar fed.

## Networking

The tick schedule depends only on when the run started, so the server
replicates **one float per run**: `InfuseRunStartTime`, the server world time
the run began (−1 while stopped). Clients work out which tick the altar is on,
how far through it, and the current speed from that value and the tunables.
Nothing extra is sent while it runs. The old design re-sent the start time on
every tick, which at 0.25 s would be four updates a second per altar.

For the client's maths to stay right, the server must not drift from the
schedule. Each tick is therefore aimed at `RunStart + Total(n + 1)` rather
than "now + interval": a tick that fires a frame late makes the next delay a
frame shorter. Server frames are much shorter than the 0.25 s floor, so at most
one tick ever falls due per frame.

The output slot still changes once per tick and replicates as it does today.
That is fine for now. If it shows up in profiling at 64 players, the altar can
hand out runes in groups of several while the arrow keeps moving.

## Tunables

On `ARuneAltar`, edited on `BP_RuneAltar`, replacing `InfuseIntervalSeconds`:

| Property | Default | Meaning |
| --- | --- | --- |
| `StartIntervalSeconds` | 1.0 | First tick of a run |
| `MinIntervalSeconds` | 0.25 | The floor |
| `IntervalDecay` | 0.95 | Share of the remaining gap kept after each tick. Lower ramps faster; 1 means no ramp. |

## Build steps

1. **Tunables.** Replace `InfuseIntervalSeconds` with the three properties
   above. Add `GetTickInterval(n)` and `GetRunDuration(n)` (the closed form),
   plus `GetTicksCompletedBy(elapsed)`, a binary search over `GetRunDuration`.
2. **Server schedule.** Rename `InfuseStartTime` to `InfuseRunStartTime`, set
   once when the run starts. Keep a server-only `TicksThisRun`. Use a one-shot
   timer: each `InfuseTick` processes one tick, adds to `TicksThisRun`, and
   sets the next timer for `RunStart + GetRunDuration(TicksThisRun + 1) − now`.
   Stopping clears the timer, the count and the start time.
3. **Client view.** `GetProcessFraction` finds the current tick from the
   elapsed time and returns progress through that tick. A new BlueprintPure
   `GetSpeedMultiplier` returns `Start / Interval(current tick)` (1 when idle).
4. **Panel.** `URuneAltarWidget` gets an optional `SpeedLabel` text block,
   showing e.g. "×2.6" while running and empty when idle. Updated in the
   widget's existing tick.
5. **Editor (user).** Add a text block named `SpeedLabel` to `WBP_RuneAltar`.
   Check `BP_RuneAltar` for an overridden `InfuseIntervalSeconds`; the new
   defaults replace it.
6. **Test.** Two PIE clients: start a run of ~50 raw rune, watch the arrow
   speed up on both, check the server log tick count against the client's
   view, then stop and restart to see the ramp reset.
