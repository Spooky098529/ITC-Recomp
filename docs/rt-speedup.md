# Ray tracing: what could make it faster

From a review of the ray tracing shaders (2026-12-23), done by reading them. **The gains are guesses
until measured**, and the first ones tried gained nothing on open road (below). How it all works:
`ray-tracing.md`. Shader paths are under `itc_recomp/src/native/glsl/rt/`.

Rules: a change that alters the picture is a setting, off by default. Measure before and after.

## What's measured

GPU time a frame at 1280x720 (`ray-tracing.md`, step 15):

| | Open road | Tunnel (FSR quality) |
|---|---|---|
| Everything | 66.3 ms | 51 to 56 ms |
| No bounced light | 44.4 | 37 |
| No sky or bounce rays | | 33 |
| 5 lamps checked for shadows | no gain | 30 |
| 1 shadow ray a lamp near cars, not 4 | about 61 | 46 |
| No signs' light | about 60 | 54 |
| No road reflections | about 61 | 54 |
| No car reflections | about 63 | |

So bounced light costs most on open road, and the lamps' shadow rays in tunnels.

## Tried

Built together, the same picture. Open road, the same 29 seconds of an attract race, one run each:
81.6 ms before, 81.9 after, so no gain. **Not measured in a tunnel**, the only place the first might help.

| Change | Where |
|---|---|
| The road's glints reuse the shadow rays its light just had (not near cars, where the light's go to 4 parts of the lamp) | `lamps_on`, `car_lights_on`, `road_reflection` |
| The sky's average color worked out once a pixel | `sky_color` |
| The second ray for how open a place is, only when `--rt_ambient_shadows` isn't 100% | `ambient_ray` |

## Same picture

| | Idea | Why it's slow now | Gain (guess) | Effort |
|---|---|---|---|---|
| S1 | Draw the course's depth first (`scene_draws.cpp`): opaque draws depth only, then the normal pass; `gl_Position` `invariant`, the same depth bias | Pixels covered later by something nearer have already traced all their rays | Maybe the largest; **count the overdraw first** | Medium |
| S3 | A small alpha-only function for cut-outs (`first_free`, `trace`) | Each fence or sign a ray meets runs all of `surface()` | Medium near fences | Small to medium |
| S4 | Mark geometry opaque when its texture has no holes (`AddRange`, `rt_scene.cpp`) | Every alpha-tested material interrupts every ray | Unknown; **count those materials first** | Medium |
| S6 | Return early in `car_light` when the surface faces away, before the beam's picture is read; skip the game's own car lights, which we set to black | Worked out for every light at every pixel and hit | Small | Small |
| S7 | Step the camera's ray between the denoiser's neighbors (`denoise.comp`, `now_at`) in place of a matrix multiply each | 24 neighbors, 5 turns, 2 or 3 signals | Small to medium, everywhere | Small |
| S8 | Compact the acceleration structures (`trace.cpp`) | Larger ones miss the cache more | Small to medium | Medium |

(S2 and S5 are the first two under "Tried".)

## Changes the picture: a setting, off by default

| | Idea | What changes | Gain (guess) | Effort |
|---|---|---|---|---|
| C1 | Soft shadow rays only for lamps a car could block: none of the cars' places within about 3.5 m of the line to the lamp, 1 ray | The cars' own shadows stay soft; the course's shadow edges near cars go hard, as they are farther away | At most what 1 ray for 4 measured: 5 ms on open road, 5 to 10 in a tunnel | Small |
| C2 | One lamp picked at random, by how much it gives, where a bounce or a reflection lands (`bounce_light`, `light_on_seen`); with the denoiser only | More noise, maybe slower to settle. Right on average, unlike `--rt_cheap_bounce` | Likely large: bounced light is 14 to 22 ms | Medium |
| C3 | The lamps' shadows through the denoiser: all their light without shadows, a few random lamps traced, the shadowed share denoised | Softer shadow detail, some lag behind moving cars | Maybe the largest in tunnels | Large |
| C4 | Test a glint or a reflected lamp against the cut-off after the surface's own strength (`course_lit.frag`, `car_lit.frag`) | Very little; many skipped lamps could darken slightly | Medium on road and paint | Small |
| C5 | Fewer rays for the buildings' glass (`kGlassRays`, 8) | More grain; 8 is the look the user chose | Medium in the city, none in tunnels | Small |
| C6 | Cut-outs cast no lamp shadows (`gl_RayFlagsCullNoOpaqueEXT`) | Fences' shadows go. Try S3 and S4 first | Medium near fences | Small |
| C7 | One ray toward the sky, not two (`ambient_ray`) | Slightly darker near thin or one-sided pieces | Small to medium on open road | Small to medium |

## Checked, nothing to gain

- Shadow rays already stop at the first hit. Forcing them opaque would make fences solid.
- What faces away, is out of reach or too weak is already skipped before its ray, but for C4 and S6.
- The rays' masks are as narrow as they can be, and the loops are capped.
- The size of the pixel shaders (`lit_by` and `trace` inlined many times) may cost something; only the
  driver's shader statistics would tell.

## Order

1. C2: it goes at the largest cost measured.
2. Count the overdraw. If it's high, S1.
3. C1: small, its most is known.
4. C3 if tunnels are still too slow.

To measure: `--rt_cost_test --log_gpu_frame_time` where the player is, or the same attract race
(`--attract_seed`) with the old and the new build.
