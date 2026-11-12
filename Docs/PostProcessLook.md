# Post-process and lighting look — "grimy afternoon"

Written 2026-11-12, about work done 2026-11-11. Done, and editor-only: no C++
and no config changes. Everything lives on actors in `L_Island`. The aim was to
move from the default bright, saturated, flat look to something more realistic
and a little grimy.

---

## Where things started

`L_Island` had **no PostProcessVolume**, so everything ran on engine defaults:

- Histogram auto-exposure pushed every view up to a bright mid-grey.
- Default bloom (0.675) made the foliage glow.
- `DefaultEngine.ini` has `r.DynamicGlobalIlluminationMethod=0` and
  `r.ReflectionMethod=0`. With no GI, the sky light (intensity 1) lit every
  shadow evenly with nothing blocking it, so under trees and in hollows looked
  as bright as open ground. That was most of the flat look.
- The sun was 6500K at about 50° above the horizon, so shadows were short and
  white. The fog had no inscattering colour and volumetric fog was off.

GI is staying off. Lumen is out of scope, so the look has to come from post,
the lights, fog and screen-space AO.

---

## What changed

### 1. `PostProcessVolume_0` (new, unbound, priority 0)

Only the settings below are overridden. Everything else is the engine default.

| Setting | Value | Why |
|---|---|---|
| Exposure compensation (`AutoExposureBias`) | 0.3 (default 1.0) | Overall darker. Auto-exposure still adapts. |
| Auto-exposure speed up / down | 1.5 / 0.8 | Slower, so walking out of shade doesn't instantly re-brighten. |
| Global saturation | 0.78 | Drains the cartoon greens. |
| Global contrast | 1.12 | Separates light from shadow. |
| Shadows gain | (0.94, 0.98, 1.0) × 0.95 | Cool, slightly green, darker shadows. |
| Shadows offset | (0, 0.003, 0.004) | A faint damp tint in the blacks. |
| Highlights saturation | 0.85 | Dusty sunlight rather than vivid. |
| Highlights gain | (1.02, 1.0, 0.96) | A slight warm push on lit areas. |
| Film toe | 0.62 (default 0.55) | Deeper blacks. |
| Film black clip | 0.005 | Crushes the very bottom a little. |
| SSAO intensity / radius / fade distance | 0.85 / 300 / 12000 | Darkens contact areas and under canopies. With no GI this does most of the occlusion work. |
| Bloom intensity | 0.25 | Kills the soft glow. |
| Vignette | lowered by hand from 0.55 | Exact value is whatever is on the actor. |
| Film grain | 0.2 | The grime. |
| Lens flare | 0.2 | Quieter flare now that the sun is low and often in view. |
| Chromatic aberration | removed | Tried at 0.15. Removed by hand. |

### 2. Sun (`DirectionalLight_0`)

- Rotation: pitch **−24**, yaw **140**, roll 0. It was −49.5 / −10.3 / 112.4.
  The low angle gives long trailing shadows, which are most of the atmosphere.
  Yaw 140 puts the sun roughly in front of the usual view of the central
  clearing, so trees get rim light and shadows stretch towards the viewer.
- Temperature **5200K** (was 6500K).
- Intensity unchanged at 6.

Pitch is the time of day: about −14 is close to sunset and turned the ground
orange with near-black shadows; −24 is mid-to-late afternoon; about −30 is
earlier. Going much below −20 makes the grass read as dry orange dirt.

### 3. Sky light (`SkyLight_0`)

- Intensity **0.75** (was 1.0). This is the shadow fill. At 0.6 the shadows
  under trees went fully black.

### 4. Height fog (`ExponentialHeightFog_0`)

| Setting | Value | Was |
|---|---|---|
| Fog density | 0.06 | 0.0436 |
| Height falloff | 0.25 | 0.2 |
| Inscattering luminance | (0.32, 0.35, 0.38), grey-blue | black |
| Start distance | 800 (8 m) | 0 |
| Volumetric fog | **on** | off |
| Volumetric scattering distribution | 0.6 | 0.2 |
| Volumetric extinction scale | 0.6 | 1.0 |

This gives a desaturated haze over the distance and faint light shafts from the
low sun.

---

## Things to know

- **Per-level.** All of this is actors in `L_Island`. The production map will
  need the same setup copied across, or the PPV turned into a reusable
  Blueprint or preset.
- **Volumetric fog** has a real GPU cost. It's low at these settings, but
  check it before it goes in the options menu as an always-on.
- **The Post-processing quality** option in the pause menu
  (`OptionsCatalog.cpp`) scales bloom, AO and similar effects. On low settings
  the AO darkening will mostly disappear and the look will flatten again.
- **Day/night.** If a time-of-day cycle is added later, the sun pitch,
  temperature, sky light intensity and fog colour above become curves rather
  than fixed values. This setup is one point on those curves.
- Tuned only in the editor viewport from one camera, over the central clearing
  looking south-east. Not checked in PIE through the first-person camera, at
  night, or in the snow biome.
