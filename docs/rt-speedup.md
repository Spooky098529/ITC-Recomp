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

**S1, the course's depth first (`--rt_depth_first`, on by default):** built, and 4% faster. One attract
race (1080p, the same 359 frames, two runs each): 79.8 and 79.7 ms a frame without, 76.6 and 76.6 with; most
of the race gained 2 to 9%. The dumped frame is the same, within what two runs of one build differ. `--rt_count_pixels` logs
how many course pixels run the ray tracing shaders: 2.1 to 4.5 million a frame without it, 1.7 to 2.9 million with,
of a 2.07 million pixel screen. So the overdraw was there, but the pixels saved cost less than
the average one. (The sky's and bounced light is traced once a screen pixel by the denoiser, so overdraw
never multiplied it.) Draws with holes, about a third of them, aren't in the depth pass: they would need a
pixel shader for their alpha test. It covers the whole 3D view at once (`SceneDraws::DrawCourseDepth`,
`Passes::State::FindLaterLists`); list by list it saved much less, as each course group is its own list.

**C2, one random lamp (`--rt_random_lamp`, off by default; "One random lamp per bounce" in the panel and the
launcher):** built, and about 9% faster in the same race (70.2 ms a frame, 76.8 without, both with
`--rt_depth_first`), and the user finds that worth it. Where a bounce lands, one of the lamps and the cars' lights is picked, by how
much each would light it with no shadow, and its one shadow ray stands for all of them (`random_lamp`,
`scene.glsl`). What the road reflects picks one of the lamps the same way; its signs keep all their rays, and the neon its own.
Only in the denoiser's ray step (`RANDOM_LAMP`, `denoise.comp`'s `STEP` 4): the few pixels the denoiser doesn't have keep a
ray for each lamp. The cheap ways, where on, are used instead of it. Not measured by itself in a tunnel.

**Variable rate shading (`--rt_vrs`, off by default):** built (`ray-tracing.md`, step 22). Attract races at 1080p, FSR at
native, one run each: open road (`--attract_seed=1`, 302 frames) 95.4 ms a frame without, 79.7 with (16%); a course
with a tunnel (`--attract_seed=3`, 308 frames) 97.2 and 74.2 (24%). With nearly everything at 2 x 2
(`--rt_vrs_strength=1000`, before draws with holes and see-through ones were left out of it) open road gained 30%: the
rest is the denoiser's rays, which it doesn't touch. (Time only a build whose shaders are compiled: a first run leaves
draws out and looks far faster.)

**The car in view (`--rt_car_rays`, percent, 100; "Car extra rays" in the panel and the launcher):** with the chase camera
(`--attract_view=0`, 1080p, `--rt_random_lamp`, 148 frames, one run each) a frame takes 65.3 ms. Turned down one at a
time: no sky and bounce rays on the cars -13.0, 1 soft shadow ray near them, not 4, -7.5, no signs' light -3.3 (the course's too), the game's
car reflections -2.3, no lamps on the cars -0.9. The setting scales `--rt_car_around_rays` and `--rt_shadow_rays` together (one of each stays), and
below 100 only 8, 4 or 2 lamps, and as many signs' parts, have rays for their shadows at a place on a car or
on what it reflects (`ray_cap`, `scene.glsl`; `RAY_CAP`, `car_lit.frag` alone). At 100: 64.0 ms, 50: 54.1, 25: 50.2.

## Same picture

| | Idea | Why it's slow now | Gain (guess) | Effort |
|---|---|---|---|---|
| S3 | A small alpha-only function for cut-outs (`first_free`, `trace`) | Each fence or sign a ray meets runs all of `surface()` | Medium near fences | Small to medium |
| S4 | Mark geometry opaque when its texture has no holes (`AddRange`, `rt_scene.cpp`) | Every alpha-tested material interrupts every ray | Unknown; **count those materials first** | Medium |
| S6 | Return early in `car_light` when the surface faces away, before the beam's picture is read; skip the game's own car lights, which we set to black | Worked out for every light at every pixel and hit | Small | Small |
| S7 | Step the camera's ray between the denoiser's neighbors (`denoise.comp`, `now_at`) in place of a matrix multiply each | 24 neighbors, 5 turns, 2 or 3 signals | Small to medium, everywhere | Small |
| S8 | Compact the acceleration structures (`trace.cpp`) | Larger ones miss the cache more | Small to medium | Medium |

(S1, S2, S5 and C2 are under "Tried".)

## Changes the picture: a setting, off by default

| | Idea | What changes | Gain (guess) | Effort |
|---|---|---|---|---|
| C1 | Soft shadow rays only for lamps a car could block: none of the cars' places within about 3.5 m of the line to the lamp, 1 ray | The cars' own shadows stay soft; the course's shadow edges near cars go hard, as they are farther away | At most what 1 ray for 4 measured: 5 ms on open road, 5 to 10 in a tunnel | Small |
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

1. C1: small, its most is known.
2. C3 if tunnels are still too slow.

To measure: `--rt_cost_test --log_gpu_frame_time` where the player is, or the same attract race
(`--attract_seed`) with the old and the new build.
