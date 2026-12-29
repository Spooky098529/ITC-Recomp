# itc - Import Tuner Challenge, native
#
# Our own build: no ReXGlue SDK in it (its shader translator, the last
# piece, went with docs/archived_docs/pc-renderer.md's step 5, 2026-11-26); the third-party
# libraries are our own copies (cmake/thirdparty.cmake).
# generated/ (the recompiled code) stays in the repo, out of the build.

cmake_minimum_required(VERSION 3.25)
project(itc LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ThinLTO with lld, for the game and its libraries (set before they're added).
option(ITC_LTO "Build with ThinLTO (needs lld)" OFF)
if(ITC_LTO)
    add_compile_options(-flto=thin)
    add_link_options(-flto=thin -fuse-ld=lld
        -Wl,--thinlto-cache-dir=${CMAKE_BINARY_DIR}/thinlto-cache)
endif()

# ThinLTO for the Windows build, kept apart from ITC_LTO: lld-link takes
# its own options (/lldltocache, not --thinlto-cache-dir).
option(ITC_WIN_LTO "Windows: build with ThinLTO (lld-link)" OFF)
# Windows' build for CPUs without SSSE3 and SSE4 (AMD's K10): itc-compat.exe,
# beside itc.exe in the zip (docs/archived_docs/windows.md, "Older CPUs"). Its CPU flags are
# in cmake/windows-cross.cmake; the SIMD code takes SSE2 paths (simde, and
# SSE2 byte swaps in guest.h and native/textures.cpp).
option(ITC_COMPAT_CPU "Windows: build itc-compat for CPUs without SSSE3/SSE4" OFF)
# The 32-bit Windows build (for Windows XP, docs/windows.md): i686 with SSE3,
# always with ITC_COMPAT_CPU's SSE2 paths. The toolchain file reads it too.
option(ITC_WIN_X86 "Windows: 32-bit build (i686, SSE3)" OFF)
if(ITC_WIN_X86)
    add_compile_definitions(ITC_WIN_X86=1)
endif()
# The ray tracing and enhanced renderers and FSR (docs/ray-tracing.md,
# docs/vulkan-enhanced.md): never in the builds for old PCs (compat and 32-bit). Their
# parts of the shared code are under `#if defined(ITC_ENHANCED_RENDERING)`.
option(ITC_ENHANCED_RENDERING "Build the ray tracing and enhanced renderers and FSR" ON)
if(ITC_COMPAT_CPU OR ITC_WIN_X86)
    set(ITC_ENHANCED_RENDERING OFF)
endif()
if(ITC_ENHANCED_RENDERING)
    add_compile_definitions(ITC_ENHANCED_RENDERING=1)
endif()
# Logic mods (docs/logic-mods.md) and their options over the game: never in the builds
# for old PCs either. Their parts of the shared code are under
# `#if defined(ITC_MODDING_ENABLED)`.
option(ITC_MODDING_ENABLED "Build the logic mods' loader, API and options" ON)
if(ITC_COMPAT_CPU OR ITC_WIN_X86)
    set(ITC_MODDING_ENABLED OFF)
endif()
if(ITC_MODDING_ENABLED)
    add_compile_definitions(ITC_MODDING_ENABLED=1)
endif()
# ITC_NATIVE_RUNNING's "native running" log lines (base/log.h): on in debug
# builds, compiled out of release ones unless this is on (for drive checks).
option(ITC_NATIVE_RUNNING_LOG "Log each native function's first run in release builds" OFF)
if(ITC_NATIVE_RUNNING_LOG)
    add_compile_definitions(ITC_NATIVE_RUNNING_LOG=1)
endif()
if(WIN32 AND ITC_WIN_LTO)
    add_compile_options(-flto=thin)
    add_link_options(-flto=thin "LINKER:/lldltocache:${CMAKE_BINARY_DIR}/thinlto-cache")
endif()

# ARM: no fused multiply-adds the source doesn't ask for. AArch64 always has
# FMA, and clang fuses a * b + c by default (-ffp-contract=on), rounding once
# where x86-64-v2 (no FMA) rounds twice: the game's float results would
# differ from the x86 builds' (docs/archived_docs/arm-port.md).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    add_compile_options(-ffp-contract=off)
endif()

include(cmake/thirdparty.cmake)
include(cmake/version.cmake)
include(cmake/ffmpeg.cmake)

# Sources
set(ITC_SOURCES
    src/app/main.cpp
    src/app/launcher_start.cpp
    src/app/start_up.cpp
    src/base/flags.cpp
    src/base/log.cpp
    src/base/os_memory.cpp
    src/base/fma.cpp
    src/base/unreached.cpp
    src/audio/native_audio.cpp
    src/audio/render_driver.cpp
    src/audio/output_mix.cpp
    src/audio/xma_object.cpp
    src/audio/xma_voice.cpp
    src/hooks/vehicle.cpp
    src/hooks/title_screen.cpp
    src/hooks/start_place.cpp
    src/hooks/create_file.cpp
    src/hooks/lights.cpp
    src/hooks/input.cpp
    src/hooks/input_update.cpp
    src/hooks/input_manager.cpp
    src/std_list/ptr_list.cpp
    src/hooks/debug_output.cpp
    src/hooks/object_attributes.cpp
    src/hooks/time.cpp
    src/hooks/clock.cpp
    src/hooks/xma.cpp
    src/hooks/audio_volume.cpp
    src/hooks/strings.cpp
    src/hooks/last_error.cpp
    src/hooks/gamma.cpp
    src/hooks/graphics_drops.cpp
    src/hooks/graphics_unreached.cpp
    src/hooks/graphics_dropped.cpp
    src/hooks/video_mode.cpp
    src/hooks/start_up.cpp
    src/hooks/user.cpp
    src/hooks/xmp.cpp
    src/hooks/network.cpp
    src/hooks/notify.cpp
    src/hooks/profile.cpp
    src/hooks/saves.cpp
    src/saves/saves.cpp
    src/saves/slot_steps.cpp
    src/hooks/file_class.cpp
    src/hooks/movie_files.cpp
    src/hooks/archive_streaming.cpp
    src/hooks/memory_status.cpp
    src/hooks/heap.cpp
    src/memory/heap.cpp
    src/memory/mapping.cpp
    src/memory/handles.cpp
    src/memory/host_copy.cpp
    src/memory/owner_fields.cpp
    src/hooks/c_runtime_heap.cpp
    src/memory/c_runtime_heap.cpp
    src/memory/memory_imports.cpp
    src/memory/kernel_variables.cpp
    src/image/image.cpp
    src/image/image_rdata.cpp
    src/image/image_data.cpp
    src/imports/native_imports.cpp
    src/threads/spin_locks.cpp
    src/threads/critical_sections.cpp
    src/threads/events.cpp
    src/threads/tls.cpp
    src/threads/threads.cpp
    src/hooks/voice.cpp
    src/hooks/sprites.cpp
    src/sprites/sprites.cpp
    src/hooks/billboards.cpp
    src/sprites/billboards.cpp
    src/sprites/billboard_record.cpp
    src/sprites/world_sprites.cpp
    src/hooks/ui_movies.cpp
    src/ui_movies/ui_movies.cpp
    src/ui_movies/keys.cpp
    src/ui_movies/animation.cpp
    src/ui_movies/track_properties.cpp
    src/ui_movies/draw.cpp
    src/ui_movies/files.cpp
    src/hooks/ui_movies_game.cpp
    src/ui_movies/game.cpp
    src/ui_movies/objects.cpp
    src/ui_movies/effect.cpp
    src/ui_movies/texts.cpp
    src/ui_movies/update.cpp
    src/hooks/race_overlays.cpp
    src/hooks/race_overlay_updates.cpp
    src/race_overlays/race_overlays.cpp
    src/race_overlays/updates.cpp
    src/hooks/vehicle_accessors.cpp
    src/vehicle_accessors/vehicle_accessors.cpp
    src/vehicle_accessors/vectors.cpp
    src/hooks/matrix_math.cpp
    src/matrix_math/matrix_math.cpp
    src/hooks/car_physics.cpp
    src/car_physics/rigid_body.cpp
    src/car_physics/vehicle_step.cpp
    src/car_physics/vehicle_update.cpp
    src/car_physics/vehicle_state.cpp
    src/car_physics/collision_world.cpp
    src/car_physics/car_data.cpp
    src/car_physics/car_setup.cpp
    src/car_physics/vehicle_physics.cpp
    src/hooks/vehicle_native.cpp
    src/vehicle/vehicle.cpp
    src/hooks/app_states.cpp
    src/app_states/containers.cpp
    src/app_states/app.cpp
    src/app_states/layers.cpp
    src/hooks/scene_loaders.cpp
    src/scene_loaders/pools.cpp
    src/scene_loaders/loads.cpp
    src/scene_loaders/objects.cpp
    src/scene_loaders/file_loaded.cpp
    src/scene_loaders/model_point.cpp
    src/hooks/second_set.cpp
    src/hooks/load_poll.cpp
    src/load_poll/load_poll.cpp
    src/hooks/car_draw.cpp
    src/car_draw/needles.cpp
    src/car_draw/car_draw.cpp
    src/car_draw/lighting.cpp
    src/car_draw/blink.cpp
    src/car_draw/morph.cpp
    src/car_draw/light_kit.cpp
    src/car_draw/parts.cpp
    src/car_draw/lamps.cpp
    src/car_draw/shadows.cpp
    src/car_draw/interior.cpp
    src/car_draw/cockpit.cpp
    src/car_draw/traffic.cpp
    src/car_draw/wheels.cpp
    src/car_draw/update.cpp
    src/hooks/boot_mode.cpp
    src/boot_mode/boot_mode.cpp
    src/second_set/points.cpp
    src/second_set/point_groups.cpp
    src/second_set/blocks.cpp
    src/second_set/finds.cpp
    src/second_set/objects.cpp
    src/second_set/morph.cpp
    src/second_set/wheels.cpp
    src/hooks/car_models.cpp
    src/car_models/load_slots.cpp
    src/car_models/car_model.cpp
    src/car_models/sheet_compress.cpp
    src/car_models/vinyl.cpp
    src/car_models/scene_fill.cpp
    src/car_models/tga.cpp
    src/car_models/raster.cpp
    src/car_models/decals.cpp
    src/car_models/parts.cpp
    src/car_models/plate.cpp
    src/car_models/file_loaded.cpp
    src/hooks/save_data.cpp
    src/save_data/save_data.cpp
    src/hooks/race_world.cpp
    src/race_world/race_world.cpp
    src/race_world/race_world_init.cpp
    src/race_world/race_world_reset.cpp
    src/race_world/race_start.cpp
    src/race_world/race_event.cpp
    src/race_world/race_manager.cpp
    src/race_world/race_stream.cpp
    src/race_world/give_vehicle.cpp
    src/hooks/race_states.cpp
    src/race_states/race_progress.cpp
    src/race_states/race_checks.cpp
    src/race_states/handlers.cpp
    src/race_states/racers.cpp
    src/race_states/follow_route.cpp
    src/race_states/race_states_init.cpp
    src/race_states/route_distance.cpp
    src/race_states/race_end.cpp
    src/hooks/archive.cpp
    src/archive/archive.cpp
    src/archive/asset_cache.cpp
    src/archive/semaphores.cpp
    src/hooks/save_interface.cpp
    src/hooks/car_sounds.cpp
    src/car_sounds/car_sounds.cpp
    src/car_sounds/x3daudio.cpp
    src/car_sounds/car_sound_3d.cpp
    src/car_sounds/car_sound_voices.cpp
    src/car_sounds/car_sound_parts.cpp
    src/hooks/xaudio.cpp
    src/xaudio/voices.cpp
    src/hooks/xaudio_engine.cpp
    src/xaudio/engine.cpp
    src/hooks/xaudio_objects.cpp
    src/xaudio/objects.cpp
    src/xaudio/resampler.cpp
    src/xaudio/reverb_stages.cpp
    src/xaudio/reverb_native_core.cpp
    src/xaudio/reverb_native_filters.cpp
    src/xaudio/reverb_native_allpass.cpp
    src/xaudio/reverb_native_crossfade.cpp
    src/xaudio/reverb_native_mix.cpp
    src/xaudio/reverb_native_network.cpp
    src/xaudio/reverb_native_tail.cpp
    src/xaudio/kernels_native.cpp
    src/xaudio/reverb_setup.cpp
    src/hooks/app_start_up.cpp
    src/app_start_up/start_up.cpp
    src/app_start_up/network_set_up.cpp
    src/app_start_up/scene_target.cpp
    src/app_start_up/billboards_init.cpp
    src/app_start_up/text_init.cpp
    src/app_start_up/movie.cpp
    src/app_start_up/audio_manager.cpp
    src/app_start_up/app_camera.cpp
    src/app_start_up/app.cpp
    src/hooks/data_load.cpp
    src/data_load/defaults.cpp
    src/data_load/records.cpp
    src/data_load/objects.cpp
    src/data_load/boot.cpp
    src/hooks/career.cpp
    src/career/accessors.cpp
    src/career/records.cpp
    src/career/unlocks.cpp
    src/career/race_result.cpp
    src/career/progress.cpp
    src/career/event_setup.cpp
    src/career/garage.cpp
    src/hooks/race_event.cpp
    src/race_event/conditions.cpp
    src/race_event/event.cpp
    src/hooks/camera_modes.cpp
    src/camera_modes/camera_modes.cpp
    src/camera_modes/anims.cpp
    src/camera_modes/views.cpp
    src/camera_modes/paths.cpp
    src/camera_modes/chase.cpp
    src/camera_modes/director.cpp
    src/camera_modes/cutscene.cpp
    src/camera_modes/cutscene_scripts.cpp
    src/hooks/location_screen.cpp
    src/location_screen/helpers.cpp
    src/location_screen/movies.cpp
    src/location_screen/pages.cpp
    src/location_screen/init_states.cpp
    src/location_screen/pictures.cpp
    src/location_screen/race.cpp
    src/location_screen/transitions.cpp
    src/location_screen/results.cpp
    src/location_screen/opponents.cpp
    src/location_screen/view.cpp
    src/location_screen/pose.cpp
    src/hooks/material_passes.cpp
    src/material_passes/colors.cpp
    src/material_passes/helpers.cpp
    src/material_passes/passes.cpp
    src/material_passes/set_materials.cpp
    src/material_passes/paint.cpp
    src/material_passes/projector.cpp
    src/material_passes/palette.cpp
    src/hooks/race_hud_object.cpp
    src/race_hud_object/gauges.cpp
    src/race_hud_object/dashboard.cpp
    src/race_hud_object/setup.cpp
    src/race_hud_object/sides.cpp
    src/race_hud_object/signs.cpp
    src/race_hud_object/tick.cpp
    src/race_hud_object/movies.cpp
    src/hooks/alt_hud.cpp
    src/alt_hud/menu_list.cpp
    src/alt_hud/alt_hud.cpp
    src/hooks/race_scene.cpp
    src/race_scene/race_scene.cpp
    src/race_scene/race_scene_init.cpp
    src/hooks/race_hud_machine.cpp
    src/race_hud_machine/handlers.cpp
    src/race_hud_machine/race_hud_machine_init.cpp
    src/hooks/race_flow.cpp
    src/race_flow/race_flow_init.cpp
    src/hooks/race_loading.cpp
    src/hooks/race_end.cpp
    src/race_end/race_end.cpp
    src/race_loading/race_loading.cpp
    src/race_loading/race_loading_init.cpp
    src/hooks/car_scene_draw.cpp
    src/car_scene_draw/geometry.cpp
    src/car_scene_draw/vector16.cpp
    src/car_scene_draw/projectors.cpp
    src/car_scene_draw/lights.cpp
    src/car_scene_draw/texture_projection.cpp
    src/car_scene_draw/scene_draw.cpp
    src/hooks/front_end_car_draw.cpp
    src/front_end_car_draw/garage_stage.cpp
    src/front_end_car_draw/lights.cpp
    src/front_end_car_draw/pose.cpp
    src/front_end_car_draw/draw.cpp
    src/hooks/replay_snapshots.cpp
    src/replay_snapshots/records.cpp
    src/replay_snapshots/race_replay.cpp
    src/replays/replay_entries.cpp
    src/replays/replay_play.cpp
    src/hooks/race_screens.cpp
    src/hooks/race_screens_unseen.cpp
    src/race_screens/menu_list.cpp
    src/race_screens/screens.cpp
    src/race_screens/pages.cpp
    src/race_screens/after_race_save.cpp
    src/race_screens/after_race_list.cpp
    src/race_screens/race_dialog_pages.cpp
    src/race_screens/transitions.cpp
    src/race_screens/options.cpp
    src/race_screens/after_race.cpp
    src/race_screens/dialog.cpp
    src/race_screens/career.cpp
    src/race_screens/draws.cpp
    src/race_screens/pause_menu4.cpp
    src/race_screens/results.cpp
    src/race_screens/kind6_menu.cpp
    src/race_screens/kind6_pages.cpp
    src/hooks/menu_sounds.cpp
    src/menu_sounds/menu_sounds.cpp
    src/hooks/race_sounds.cpp
    src/race_sounds/race_sounds.cpp
    src/race_sounds/race_sounds_cars.cpp
    src/race_sounds/race_sounds_ticks.cpp
    src/race_sounds/race_sounds_init.cpp
    src/hooks/accessories.cpp
    src/accessories/accessories.cpp
    src/accessories/swing.cpp
    src/hooks/scene.cpp
    src/scene/scene.cpp
    src/scene/lighting.cpp
    src/save_interface/save_devices.cpp
    src/save_interface/save_interface.cpp
    src/save_interface/save_layer.cpp
    src/save_interface/slot_handlers.cpp
    src/hooks/file_layer.cpp
    src/file_layer/file_layer.cpp
    src/hooks/texture_compression.cpp
    src/texture_compression/dxt_alpha.cpp
    src/texture_compression/dxt_color.cpp
    src/texture_compression/dxt45.cpp
    src/texture_compression/codecs.cpp
    src/texture_compression/blitter.cpp
    src/texture_compression/compress_surface.cpp
    src/hooks/collision.cpp
    src/collision/shapes.cpp
    src/collision/boxes.cpp
    src/collision/shape_record.cpp
    src/collision/box_box.cpp
    src/collision/impacts.cpp
    src/collision/pairs.cpp
    src/hooks/collision_world.cpp
    src/track_collision/track_world.cpp
    src/track_collision/track_mesh.cpp
    src/track_collision/track_ground.cpp
    src/track_collision/track_cell.cpp
    src/track_collision/track_walls.cpp
    src/track_collision/track_wall_query.cpp
    src/hooks/track_route.cpp
    src/track_route/track_route.cpp
    src/hooks/ai_drivers.cpp
    src/ai_drivers/ai_drivers.cpp
    src/hooks/racer_controllers.cpp
    src/racer_controllers/racer_controllers.cpp
    src/hooks/track_zones.cpp
    src/track_zones/track_zones.cpp
    src/hooks/graphics_resources.cpp
    src/graphics/resources.cpp
    src/hooks/video_output.cpp
    src/graphics/video_output.cpp
    src/hooks/draw_order.cpp
    src/hooks/direct_calls.cpp
    src/hooks/post_effects.cpp
    src/post_effects/post_effects.cpp
    src/post_effects/create.cpp
    src/post_effects/record.cpp
    src/hooks/scene_target.cpp
    src/scene_target/scene_target.cpp
    src/hooks/power_graph.cpp
    src/power_graph/power_graph.cpp
    src/hooks/car_makers.cpp
    src/car_makers/record.cpp
    src/car_makers/garage.cpp
    src/car_makers/stand.cpp
    src/hooks/menu_helpers.cpp
    src/menu_helpers/menu_helpers.cpp
    src/hooks/morph_jobs.cpp
    src/morph_jobs/morph_jobs.cpp
    src/hooks/race_update.cpp
    src/race_update/race_update.cpp
    src/race_update/draw_step.cpp
    src/hooks/stand_models.cpp
    src/stand_models/setters.cpp
    src/stand_models/wheels.cpp
    src/hooks/build_screen.cpp
    src/build_screen/lists.cpp
    src/build_screen/rows.cpp
    src/build_screen/transitions.cpp
    src/build_screen/builds.cpp
    src/hooks/tuning_screen.cpp
    src/tuning_screen/tables.cpp
    src/tuning_screen/debug.cpp
    src/tuning_screen/garage_car.cpp
    src/tuning_screen/aero.cpp
    src/tuning_screen/marks.cpp
    src/tuning_screen/nodes.cpp
    src/tuning_screen/lists.cpp
    src/tuning_screen/pages.cpp
    src/tuning_screen/stand.cpp
    src/tuning_screen/menus.cpp
    src/tuning_screen/rows.cpp
    src/tuning_screen/refresh_menu.cpp
    src/tuning_screen/refresh_movie13.cpp
    src/tuning_screen/refresh_pages.cpp
    src/tuning_screen/stats.cpp
    src/tuning_screen/refresh.cpp
    src/tuning_screen/refresh_level.cpp
    src/tuning_screen/refresh_type.cpp
    src/tuning_screen/refresh_choice.cpp
    src/tuning_screen/update.cpp
    src/tuning_screen/commands.cpp
    src/hooks/tuning_pages.cpp
    src/tuning_pages/tables.cpp
    src/tuning_pages/editor.cpp
    src/tuning_pages/decals.cpp
    src/tuning_pages/vinyls.cpp
    src/tuning_pages/nodes.cpp
    src/tuning_pages/choices.cpp
    src/tuning_pages/loads.cpp
    src/tuning_pages/pages.cpp
    src/tuning_pages/dialogs.cpp
    src/tuning_pages/vinyl_pages.cpp
    src/tuning_pages/sticker_pages.cpp
    src/tuning_pages/sticker_commands.cpp
    src/tuning_pages/handle_input.cpp
    src/hooks/screen_constructors.cpp
    src/screen_constructors/screen_constructors.cpp
    src/hooks/options_screen.cpp
    src/options_screen/category_pages.cpp
    src/options_screen/controls.cpp
    src/options_screen/handlers.cpp
    src/options_screen/inits.cpp
    src/options_screen/load_save.cpp
    src/options_screen/nodes.cpp
    src/options_screen/pages.cpp
    src/options_screen/settings.cpp
    src/options_screen/steps.cpp
    src/hooks/type67_modes.cpp
    src/type67_modes/dialogs.cpp
    src/type67_modes/garage.cpp
    src/type67_modes/garage_camera.cpp
    src/type67_modes/handlers.cpp
    src/type67_modes/inits.cpp
    src/type67_modes/modes.cpp
    src/type67_modes/screen0.cpp
    src/type67_modes/screens.cpp
    src/hooks/type67_screens.cpp
    src/type67_screens/list_helpers.cpp
    src/type67_screens/list_part.cpp
    src/type67_screens/list_screens.cpp
    src/type67_screens/node_tables.cpp
    src/type67_screens/panel_parts.cpp
    src/type67_screens/panel_screens.cpp
    src/type67_screens/pick_car.cpp
    src/type67_screens/slots.cpp
    src/type67_screens/titled_list.cpp
    src/type67_screens/color_list.cpp
    src/type67_screens/node_screen.cpp
    src/type67_screens/type6_list.cpp
    src/type67_screens/type7_list.cpp
    src/type67_screens/type6_node.cpp
    src/type67_screens/screen_blocks.cpp
    src/hooks/car_list.cpp
    src/hooks/type8_screens.cpp
    src/type8_screens/panels.cpp
    src/type8_screens/panel_screen.cpp
    src/type8_screens/screen.cpp
    src/type8_screens/init_machine.cpp
    src/type8_screens/list_part.cpp
    src/type8_screens/color_part.cpp
    src/type8_screens/list_screen.cpp
    src/type8_screens/color_list_screen.cpp
    src/hooks/type8_mode.cpp
    src/type8_mode/dialog.cpp
    src/type8_mode/screen0.cpp
    src/type8_mode/screen0_update.cpp
    src/type8_mode/mode.cpp
    src/car_list/panels.cpp
    src/car_list/set.cpp
    src/car_list/pages.cpp
    src/car_list/update.cpp
    src/hooks/front_end_screen_helpers.cpp
    src/front_end_screen_helpers/releases.cpp
    src/front_end_screen_helpers/dialogs.cpp
    src/front_end_screen_helpers/car_cards.cpp
    src/hooks/car_dealer.cpp
    src/hooks/direct/unit_0.cpp
    src/hooks/direct/unit_1.cpp
    src/hooks/direct/unit_2.cpp
    src/hooks/direct/unit_3.cpp
    src/hooks/direct/unit_4.cpp
    src/hooks/direct/unit_5.cpp
    src/hooks/direct/unit_6.cpp
    src/hooks/direct/unit_7.cpp
    src/hooks/direct/unit_8.cpp
    src/hooks/direct/unit_9.cpp
    src/hooks/direct/unit_10.cpp
    src/hooks/direct/unit_11.cpp
    src/hooks/direct/unit_12.cpp
    src/hooks/direct/unit_13.cpp
    src/hooks/direct/unit_14.cpp
    src/hooks/direct/unit_15.cpp
    src/hooks/direct/unit_20.cpp
    src/hooks/direct/unit_21.cpp
    src/hooks/direct/unit_22.cpp
    src/hooks/direct/unit_23.cpp
    src/hooks/direct/unit_24.cpp
    src/hooks/direct/unit_25.cpp
    src/hooks/direct/unit_26.cpp
    src/hooks/direct/unit_30.cpp
    src/hooks/direct/unit_31.cpp
    src/hooks/direct/unit_32.cpp
    src/hooks/direct/unit_33.cpp
    src/hooks/direct/unit_34.cpp
    src/hooks/direct/unit_35.cpp
    src/hooks/direct/unit_36.cpp
    src/hooks/direct/unit_37.cpp
    src/hooks/direct/unit_38.cpp
    src/hooks/direct/unit_39.cpp
    src/hooks/direct/unit_40.cpp
    src/hooks/direct/unit_41.cpp
    src/hooks/direct/unit_42.cpp
    src/hooks/direct/unit_43.cpp
    src/hooks/direct/unit_44.cpp
    src/hooks/direct/unit_45.cpp
    src/hooks/direct/unit_46.cpp
    src/hooks/direct/unit_47.cpp
    src/hooks/direct/unit_48.cpp
    src/hooks/direct/unit_49.cpp
    src/hooks/direct/unit_50.cpp
    src/hooks/direct/unit_51.cpp
    src/hooks/direct/unit_52.cpp
    src/hooks/direct/unit_53.cpp
    src/car_dealer/init_states.cpp
    src/car_dealer/handlers.cpp
    src/car_dealer/texts.cpp
    src/car_dealer/lifecycle.cpp
    src/car_dealer/info.cpp
    src/car_dealer/transitions.cpp
    src/car_dealer/update.cpp
    src/car_dealer/pages.cpp
    src/car_dealer/menus.cpp
    src/hooks/save_screen.cpp
    src/save_screen/steps.cpp
    src/save_screen/handlers.cpp
    src/save_screen/update.cpp
    src/save_screen/inits.cpp
    src/save_screen/pages.cpp
    src/save_screen/pages_load.cpp
    src/save_screen/pages_replays.cpp
    src/hooks/type2_dialog.cpp
    src/type2_dialog/steps.cpp
    src/type2_dialog/pages.cpp
    src/type2_dialog/handlers.cpp
    src/type2_dialog/init.cpp
    src/hooks/power_graph_screen.cpp
    src/power_graph_screen/handlers.cpp
    src/power_graph_screen/pages.cpp
    src/power_graph_screen/steps.cpp
    src/hooks/achievements.cpp
    src/achievements/achievements.cpp
    src/hooks/user_info.cpp
    src/user_info/handlers.cpp
    src/user_info/pages.cpp
    src/user_info/init.cpp
    src/hooks/type2_mode.cpp
    src/type2_mode/block.cpp
    src/type2_mode/delegates.cpp
    src/type2_mode/init.cpp
    src/hooks/title_screen_native.cpp
    src/title_screen/title_load.cpp
    src/title_screen/init.cpp
    src/title_screen/screen_handlers.cpp
    src/title_screen/transitions.cpp
    src/title_screen/pages.cpp
    src/title_screen/mode.cpp
    src/title_screen/press_start.cpp
    src/title_screen/debug.cpp
    src/hooks/type10_mode.cpp
    src/hooks/type5_mode.cpp
    src/type5_mode/dialog_steps.cpp
    src/type5_mode/dialog_pages.cpp
    src/type5_mode/dialog_handlers.cpp
    src/type5_mode/dialog_init.cpp
    src/type5_mode/mode.cpp
    src/type10_mode/init.cpp
    src/type10_mode/mode.cpp
    src/type10_mode/theater.cpp
    src/type10_mode/pages.cpp
    src/type10_mode/transitions.cpp
    src/hooks/todays_result.cpp
    src/todays_result/init.cpp
    src/todays_result/mode.cpp
    src/todays_result/result.cpp
    src/todays_result/event.cpp
    src/hooks/network_mode.cpp
    src/network_mode/init.cpp
    src/network_mode/machines.cpp
    src/network_mode/mode.cpp
    src/network_mode/mode_select.cpp
    src/hooks/garage_screen.cpp
    src/garage_screen/helpers.cpp
    src/garage_screen/transitions.cpp
    src/garage_screen/pages.cpp
    src/garage_screen/update.cpp
    src/garage_screen/handlers.cpp
    src/garage_screen/init.cpp
    src/garage_screen/texts.cpp
    src/garage_screen/stand.cpp
    src/garage_screen/prices.cpp
    src/garage_screen/cars.cpp
    src/garage_screen/menu.cpp
    src/garage_screen/view.cpp
    src/hooks/tuning_machine.cpp
    src/tuning_machine/handlers.cpp
    src/tuning_machine/dialog_no.cpp
    src/tuning_machine/init.cpp
    src/tuning_machine/set_up.cpp
    src/tuning_machine/owned_parts.cpp
    src/tuning_machine/prices.cpp
    src/tuning_machine/unlocked_parts.cpp
    src/tuning_machine/start.cpp
    src/hooks/race_menu.cpp
    src/race_menu/handlers.cpp
    src/race_menu/init.cpp
    src/race_menu/start.cpp
    src/race_menu/events.cpp
    src/race_menu/refresh.cpp
    src/race_menu/transitions.cpp
    src/race_menu/pages.cpp
    src/race_menu/draw.cpp
    src/hooks/car_settings.cpp
    src/car_settings/handlers.cpp
    src/car_settings/init.cpp
    src/hooks/type2_screens.cpp
    src/type2_screens/plate_editor.cpp
    src/type2_screens/plate_cells.cpp
    src/type2_screens/plate_transitions.cpp
    src/type2_screens/plate_pages.cpp
    src/type2_screens/init_states.cpp
    src/type2_screens/sheet_build.cpp
    src/type2_screens/hub.cpp
    src/type2_screens/hub_images.cpp
    src/type2_screens/hub_movie.cpp
    src/type2_screens/hub_pages.cpp
    src/type2_screens/build_enter.cpp
    src/type2_screens/build_pages.cpp
    src/type2_screens/hub_update.cpp
    src/scene_models/apply.cpp
    src/hooks/frame_driver.cpp
    src/frame_driver/frame_driver.cpp
    src/frame_driver/thread.cpp
    src/frame_driver/scene_set_up.cpp
    src/hooks/frame_passes.cpp
    src/frame_passes/frame_passes.cpp
    src/frame_passes/record.cpp
    src/frame_passes/record_part1.cpp
    src/frame_passes/record_part2.cpp
    src/frame_passes/record_part3.cpp
    src/hooks/framework.cpp
    src/framework/framework.cpp
    src/framework/run_loop.cpp
    src/framework/main_loop.cpp
    src/hooks/game_modes.cpp
    src/game_modes/game_modes.cpp
    src/game_modes/race_overlays_machine.cpp
    src/hooks/mode_tick.cpp
    src/hooks/minimap.cpp
    src/mode_tick/mode_tick.cpp
    src/mode_tick/modes_tick.cpp
    src/game_state/game_state.cpp
    src/minimap/minimap.cpp
    src/minimap/draw.cpp
    src/hooks/scenery_lists.cpp
    src/scenery_lists/scenery_lists.cpp
    src/scenery_lists/model_draws.cpp
    src/scenery_lists/batches.cpp
    src/hooks/scene_models.cpp
    src/scene_models/scene_models.cpp
    src/hooks/models.cpp
    src/models/memory_blocks.cpp
    src/models/xpr.cpp
    src/models/texture_provider.cpp
    src/hooks/ptr_vector.cpp
    src/models/ptr_vector.cpp
    src/models/model.cpp
    src/models/shader_pairs.cpp
    src/models/part_model.cpp
    src/models/model_load.cpp
    src/hooks/shader_objects.cpp
    src/shader_objects/shader_objects.cpp
    src/hooks/race_hud.cpp
    src/race_hud/race_hud.cpp
    src/hooks/race_setup.cpp
    src/race_setup/car.cpp
    src/race_setup/race_data.cpp
    src/race_setup/course_routes.cpp
    src/race_setup/set_up.cpp
    src/hooks/screen_objects.cpp
    src/screen_objects/uv_trees.cpp
    src/screen_objects/screen_objects.cpp
    src/screen_objects/record.cpp
    src/screen_objects/vertex_arrays.cpp
    src/hooks/course_scenery.cpp
    src/course_scenery/course_scenery.cpp
    src/course_scenery/collect.cpp
    src/course_scenery/headlights.cpp
    src/course_scenery/draw_area.cpp
    src/course_scenery/draw.cpp
    src/hooks/action_mappers.cpp
    src/action_mappers/action_mappers.cpp
    src/hooks/data_tables.cpp
    src/data_tables/data_tables.cpp
    src/hooks/model_animation.cpp
    src/model_animation/model_animation.cpp
    src/hooks/car_specs.cpp
    src/car_specs/car_specs.cpp
    src/hooks/cameras.cpp
    src/cameras/cameras.cpp
    src/hooks/strings_and_font.cpp
    src/strings_and_font/strings_and_font.cpp
    src/strings_and_font/font.cpp
    src/hooks/std_string.cpp
    src/std_string/std_string.cpp
    src/hooks/sound_cues.cpp
    src/sound_cues/manager_update.cpp
    src/sound_cues/sound_cues.cpp
    src/hooks/xact.cpp
    src/xact/xact.cpp
    src/hooks/xact_waves.cpp
    src/xact/voices.cpp
    src/xact/waves.cpp
    src/hooks/xact_tracks.cpp
    src/xact/tracks.cpp
    src/hooks/command_list.cpp
    src/hooks/command_list_lifted.cpp
    src/hooks/c_runtime.cpp
    src/hooks/math.cpp
    src/c_runtime/math.cpp
    src/c_runtime/strings.cpp
    src/c_runtime/format.cpp
    src/c_runtime/wide_format.cpp
    src/c_runtime/narrow_format.cpp
    src/c_runtime/start_up.cpp
    src/c_runtime/parse.cpp
    src/c_runtime/arrays.cpp
    src/c_runtime/exit.cpp
    src/c_runtime/random.cpp
    src/hooks/c_runtime_core.cpp
    src/c_runtime/core.cpp
    src/game_data/game_data.cpp
    src/game_data/data_file.cpp
    src/game_data/create_file.cpp
    src/hooks/data_file.cpp
    src/display/gamma.cpp
    src/helpers/debug_output.cpp
    src/helpers/object_attributes.cpp
    src/helpers/time.cpp
    src/helpers/clock.cpp
    src/helpers/strings.cpp
    src/helpers/compare_string.cpp
    src/helpers/executable.cpp
    src/user/profile.cpp
    src/input/gamepads.cpp
    src/input/keyboard.cpp
    src/app/hotkeys.cpp
    src/input/input_processor.cpp
    src/input/input_manager.cpp
    src/input/logical_pad.cpp
    src/input/physical_pad.cpp
    src/input/xinput.cpp
    src/input/pad_ticks.cpp
    src/frame_pacing/time_step.cpp
    src/frame_pacing/sim_step.cpp
    src/frame_pacing/renderer_hooks.cpp
    src/debug/state_capture.cpp
    src/debug/state_digest.cpp
    src/debug/step_harness.cpp
    src/debug/frame_state_diff.cpp
    src/debug/idle_timer_scan.cpp
    src/debug/menu_selection_scan.cpp
    src/debug/movie_blink_log.cpp
    src/debug/pause_menu_log.cpp
    src/debug/pause_movie_log.cpp
    src/debug/image_dump.cpp
    src/debug/shader_compile_dump.cpp
    src/hooks/shader_compiles.cpp
    src/hooks/movies.cpp
    src/movies/movie.cpp
    src/debug/profile_samples.cpp
    src/debug/render_phases.cpp
    src/debug/thread_cpu.cpp
    src/debug/slow_frames.cpp
    src/debug/tick_parts.cpp
    src/native/app_window.cpp
    src/native/buffers.cpp
    src/native/disk_cache.cpp
    src/native/passes.cpp
    src/native/layer_arrays.cpp
    src/native/texture_layers.cpp
    src/native/refcount.cpp
    src/native/renderer.cpp
    src/gpu/frame_time_log.cpp
    src/gpu/block_arena.cpp
    src/draws/draws.cpp
    src/draws/draw_order.cpp
    src/draws/test_draw.cpp
    src/draws/course_meshes.cpp
    src/draws/course_frame.cpp
    src/draws/course_draws.cpp
    src/native/scene_draws.cpp
    src/native/scene_programs.cpp
    src/native/shaders.cpp
    src/native/model_pages.cpp
    src/native/draw_registers.cpp
    src/render/state.cpp
    src/native/textures.cpp
    src/interpolation/transform.cpp
    src/frame_pacing/game_messages.cpp
    src/frame_pacing/per_frame_logic.cpp
)

# The C runtime's math (src/c_runtime/math.cpp) must give the translated
# code's doubles bit for bit, NaNs' signs included: std::fma only where the
# PowerPC code fuses (no other contraction), and no rewrites that move a
# negation into an addition (LLVM's default model treats a NaN's sign as
# free; seen with -O3 on asin of a negative NaN). See
# docs/functions/c-runtime.md. The UI movie keys' interpolation
# (src/ui_movies/keys.cpp) and its drawing walk (src/ui_movies/draw.cpp) and the
# game's texts drawn (src/ui_movies/texts.cpp), the full-frame effect's quad
# (src/ui_movies/effect.cpp) and the update's time steps
# (src/ui_movies/update.cpp) likewise (docs/functions/ui-movies.md), and the
# matrix math (src/matrix_math/matrix_math.cpp, docs/functions/matrix-math.md)
# and the car physics (src/car_physics/, docs/functions/car-physics.md) and
# the collision shapes (src/collision/, docs/functions/collision.md) and the
# track's collision (src/track_collision/, docs/functions/collision-world.md)
# and the model animation (src/model_animation/,
# docs/functions/model-animation.md) and the car specs (src/car_specs/,
# docs/functions/car-specs.md) and the cameras (src/cameras/,
# docs/functions/cameras.md) and the string table and font
# (src/strings_and_font/, docs/functions/strings-and-font.md) and the
# course's route (src/track_route/, docs/functions/track-route.md) and the AI
# drivers (src/ai_drivers/, docs/functions/ai-drivers.md) and the course
# scenery's collection and draws (src/course_scenery/collect.cpp,
# docs/functions/course-scenery.md) and the screen
# objects (src/screen_objects/, docs/functions/screen-objects.md) and the
# model draws (src/scenery_lists/model_draws.cpp,
# docs/functions/scenery-lists.md) and the model's load (its weights,
# src/models/model_load.cpp, docs/functions/models.md) and the race's set-up
# (src/race_setup/, docs/functions/race-setup.md) and the vehicle above the
# car physics (src/vehicle/, docs/functions/vehicle.md) and the DXT block
# encoders (src/texture_compression/, docs/functions/texture-compression.md)
# and the career (src/career/, docs/functions/career.md) and the race event
# (src/race_event/, docs/functions/race-event.md) and the camera modes
# (src/camera_modes/, docs/functions/camera-modes.md) and the car draw
# (src/car_draw/, docs/functions/car-draw.md) and the car scene's draw
# (src/car_scene_draw/, docs/functions/car-scene-draw.md) and the front
# end's car draw (src/front_end_car_draw/,
# docs/functions/front-end-car-draw.md).
set_source_files_properties(src/c_runtime/math.cpp src/ui_movies/keys.cpp
    src/ui_movies/animation.cpp
    src/ui_movies/draw.cpp src/ui_movies/texts.cpp src/ui_movies/update.cpp
    src/ui_movies/effect.cpp
    src/matrix_math/matrix_math.cpp src/car_physics/rigid_body.cpp
    src/car_physics/vehicle_step.cpp src/car_physics/vehicle_update.cpp
    src/car_physics/vehicle_state.cpp src/car_physics/collision_world.cpp
    src/car_physics/car_data.cpp src/car_physics/car_setup.cpp
    src/car_physics/vehicle_physics.cpp src/collision/shapes.cpp
    src/collision/boxes.cpp src/collision/shape_record.cpp
    src/collision/box_box.cpp src/collision/impacts.cpp src/collision/pairs.cpp
    src/track_collision/track_world.cpp src/track_collision/track_mesh.cpp
    src/track_collision/track_ground.cpp src/track_collision/track_cell.cpp
    src/track_collision/track_walls.cpp src/track_collision/track_wall_query.cpp
    src/action_mappers/action_mappers.cpp src/model_animation/model_animation.cpp
    src/car_specs/car_specs.cpp src/cameras/cameras.cpp
    src/strings_and_font/strings_and_font.cpp src/strings_and_font/font.cpp
    src/track_route/track_route.cpp src/ai_drivers/ai_drivers.cpp
    src/screen_objects/screen_objects.cpp src/scenery_lists/model_draws.cpp
    src/models/model_load.cpp src/course_scenery/collect.cpp src/course_scenery/headlights.cpp
    src/sprites/billboard_record.cpp src/course_scenery/draw_area.cpp src/course_scenery/draw.cpp
    src/minimap/draw.cpp
    src/race_setup/car.cpp src/race_setup/race_data.cpp src/race_setup/course_routes.cpp
    src/race_setup/set_up.cpp src/vehicle/vehicle.cpp src/race_world/race_world.cpp
    src/race_world/race_world_reset.cpp
    src/race_world/race_start.cpp
    src/race_world/race_event.cpp
    src/race_world/race_manager.cpp
    src/race_world/race_stream.cpp
    src/race_world/give_vehicle.cpp
    src/race_states/race_progress.cpp
    src/race_states/race_checks.cpp
    src/race_states/racers.cpp
    src/race_states/follow_route.cpp
    src/race_states/race_states_init.cpp
    src/race_states/route_distance.cpp
    src/race_scene/race_scene.cpp
    src/race_update/race_update.cpp
    src/stand_models/setters.cpp
    src/stand_models/wheels.cpp
    src/menu_sounds/menu_sounds.cpp
    src/race_sounds/race_sounds.cpp
    src/race_sounds/race_sounds_cars.cpp
    src/race_sounds/race_sounds_ticks.cpp
    src/race_sounds/race_sounds_init.cpp
    src/accessories/accessories.cpp
    src/accessories/swing.cpp
    src/scene/lighting.cpp
    src/texture_compression/dxt_alpha.cpp src/texture_compression/dxt_color.cpp
    src/texture_compression/dxt45.cpp src/texture_compression/codecs.cpp
    src/texture_compression/blitter.cpp src/texture_compression/compress_surface.cpp
    src/car_models/raster.cpp src/car_models/decals.cpp src/car_models/file_loaded.cpp
    src/scene_loaders/file_loaded.cpp src/scene_loaders/model_point.cpp
    src/second_set/finds.cpp src/second_set/morph.cpp src/second_set/wheels.cpp
    src/load_poll/load_poll.cpp
    src/car_draw/car_draw.cpp src/car_draw/lighting.cpp src/car_draw/blink.cpp
    src/car_draw/morph.cpp
    src/car_draw/light_kit.cpp src/car_draw/parts.cpp src/car_draw/lamps.cpp
    src/car_draw/shadows.cpp
    src/car_draw/interior.cpp
    src/car_draw/cockpit.cpp
    src/car_draw/traffic.cpp
    src/car_draw/wheels.cpp
    src/car_draw/update.cpp
    src/car_scene_draw/geometry.cpp src/car_scene_draw/projectors.cpp
    src/car_scene_draw/lights.cpp src/car_scene_draw/texture_projection.cpp
    src/car_scene_draw/scene_draw.cpp
    src/front_end_car_draw/garage_stage.cpp src/front_end_car_draw/lights.cpp
    src/front_end_car_draw/pose.cpp src/front_end_car_draw/draw.cpp
    src/post_effects/record.cpp
    src/scene_target/scene_target.cpp
    src/power_graph/power_graph.cpp
    src/car_makers/record.cpp src/car_makers/stand.cpp
    src/frame_passes/record_part1.cpp src/frame_passes/record_part2.cpp
    src/frame_passes/record_part3.cpp
    src/car_sounds/x3daudio.cpp
    src/car_sounds/car_sound_3d.cpp src/car_sounds/car_sound_voices.cpp
    src/car_sounds/car_sound_parts.cpp src/xact/voices.cpp src/xact/waves.cpp
    src/xact/tracks.cpp src/xaudio/objects.cpp src/xaudio/resampler.cpp
    src/xaudio/reverb_stages.cpp src/xaudio/reverb_setup.cpp
    src/xaudio/reverb_native_core.cpp src/xaudio/reverb_native_filters.cpp src/xaudio/reverb_native_allpass.cpp src/xaudio/reverb_native_crossfade.cpp
    src/xaudio/reverb_native_mix.cpp src/xaudio/reverb_native_network.cpp src/xaudio/reverb_native_tail.cpp
    src/xaudio/kernels_native.cpp
    src/career/accessors.cpp src/career/records.cpp src/career/unlocks.cpp
    src/career/race_result.cpp src/career/progress.cpp src/career/event_setup.cpp
    src/career/garage.cpp
    src/race_event/conditions.cpp
    src/race_event/event.cpp
    src/camera_modes/camera_modes.cpp src/camera_modes/anims.cpp src/camera_modes/views.cpp
    src/camera_modes/paths.cpp src/camera_modes/chase.cpp src/camera_modes/director.cpp
    src/camera_modes/cutscene.cpp src/camera_modes/cutscene_scripts.cpp
    src/build_screen/rows.cpp
    src/tuning_screen/garage_car.cpp src/tuning_screen/lists.cpp
    src/tuning_screen/stand.cpp src/tuning_screen/menus.cpp src/tuning_screen/rows.cpp
    src/tuning_screen/stats.cpp src/tuning_screen/refresh.cpp
    src/tuning_screen/refresh_level.cpp src/tuning_screen/refresh_type.cpp
    src/tuning_screen/refresh_choice.cpp src/tuning_screen/commands.cpp
    src/tuning_screen/refresh_pages.cpp
    src/tuning_machine/set_up.cpp
    src/tuning_machine/start.cpp
    src/tuning_machine/prices.cpp PROPERTIES
    COMPILE_OPTIONS "-ffp-model=strict;-ffp-contract=off"
    SKIP_PRECOMPILE_HEADERS ON)

# Our XMA decoding (src/audio/xma_packets, xma_stream: B2 in docs/archived_docs/rexglue-removal.md) on our
# own FFmpeg, in a library of its own so only our FFmpeg's headers reach it.
add_library(itc_xma STATIC src/audio/xma_packets.cpp src/audio/xma_stream.cpp)
target_include_directories(itc_xma PUBLIC src)
target_link_libraries(itc_xma PRIVATE itc_avcodec itc_simde)

# The movies played through our own FFmpeg (src/movies/: docs/archived_docs/native-movies.md),
# in a library of its own for the same reason.
add_library(itc_movies STATIC src/movies/player.cpp)
target_include_directories(itc_movies PUBLIC src)
target_link_libraries(itc_movies PRIVATE itc_avformat)

# The lift sweep's functions (docs/archived_docs/loops/lift-sweep.md): written by
# tools/lift.py, so taken by glob rather than listed.
file(GLOB ITC_LIFTED_SOURCES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/lifted/*.cpp")
list(APPEND ITC_SOURCES ${ITC_LIFTED_SOURCES})

# Step 4's systems moved to our renderer (docs/archived_docs/shader-rework.md, "Step 4's
# groundwork"): each system's game thread code in src/draws/<system>/ and
# its render thread programs in src/native/scene/, taken by glob so the
# systems' agents add files without editing this list.
file(GLOB ITC_SCENE_SYSTEM_SOURCES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/draws/*/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/native/scene/*.cpp")
list(APPEND ITC_SOURCES ${ITC_SCENE_SYSTEM_SOURCES})

# The game's executable, from our sources (the recompiled code, generated/,
# and the harnesses that compared against it, src/harnesses/, aren't built
# since the rewiring's stage 5: docs/archived_docs/rexglue-removal.md, "Before E1: the
# rewiring"; the user's call: translated code needs no harnesses, git
# history keeps them).
set(ITC_HARNESSES OFF)

function(itc_add_executable name)
    if(WIN32)
        add_executable(${name} WIN32 ${ARGN})
    else()
        add_executable(${name} ${ARGN})
    endif()

    target_include_directories(${name} PRIVATE src ${CMAKE_BINARY_DIR}/itc_include)
    if(NOT ITC_HARNESSES)
        target_compile_definitions(${name} PRIVATE ITC_NO_HARNESSES)
    endif()

    # Our own copies of header-only libraries (A1 in docs/archived_docs/rexglue-removal.md),
    # included with their folder (<xxHash/xxhash.h>).
    target_include_directories(${name} PRIVATE thirdparty)

    target_link_libraries(${name} PRIVATE itc_xma itc_movies itc_avutil
        SDL3::SDL3-static itc_vulkan_headers itc_simde)

    # The flags the SDK's target set-up gave us (rexglue_apply_target_settings),
    # kept: the large code model (with no linker relaxation) and SSE4.1.
    if(UNIX AND NOT APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(${name} PRIVATE -mcmodel=large)
        target_link_options(${name} PRIVATE -Wl,--no-relax)
    endif()
    if(NOT MSVC AND NOT ITC_COMPAT_CPU AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(${name} PRIVATE -msse4.1)
    endif()
endfunction()

# The Vulkan backend: not in the 32-bit Windows build (its 64-bit handles
# are kept in pointers; Windows XP has no Vulkan).
if(NOT ITC_WIN_X86)
    list(APPEND ITC_SOURCES src/gpu/vulkan/backend.cpp src/gpu/vulkan/functions.cpp)
endif()
if(ITC_ENHANCED_RENDERING)
    # The Vulkan backend's copy with ray tracing, and what it asks of the shared
    # code (docs/ray-tracing.md).
    list(APPEND ITC_SOURCES src/native/rt_checks.cpp src/native/rt_scene.cpp
        src/native/rt_parking_areas.cpp src/native/rt_garage.cpp
        src/car_scene_draw/car_lights.cpp
        src/gpu/vulkan-rt/compiles.cpp src/gpu/vulkan-rt/panel.cpp launcher/config_file.cpp
        src/gpu/vulkan-rt/backend.cpp src/gpu/vulkan-rt/functions.cpp
        src/gpu/vulkan-rt/trace.cpp src/gpu/vulkan-rt/denoise.cpp
        src/gpu/vulkan-rt/rates.cpp
        src/gpu/vulkan-rt/upscale.cpp src/gpu/vulkan-rt/fsr/glue.cpp)
    # The enhanced Vulkan backend: that copy without the rays
    # (docs/vulkan-enhanced.md).
    list(APPEND ITC_SOURCES src/gpu/vulkan-enhanced/backend.cpp
        src/gpu/vulkan-enhanced/functions.cpp src/gpu/vulkan-enhanced/upscale.cpp
        src/gpu/vulkan-enhanced/car_mirror.cpp
        src/gpu/vulkan-enhanced/headlights.cpp
        src/gpu/vulkan-enhanced/lamp_beams.cpp
        src/gpu/vulkan-enhanced/lamp_light.cpp
        src/gpu/vulkan-enhanced/lamp_shadows.cpp
        src/gpu/vulkan-enhanced/motion.cpp
        src/gpu/vulkan-enhanced/motion_blur.cpp
        src/gpu/vulkan-enhanced/occlusion.cpp
        src/gpu/vulkan-vr/backend.cpp
        src/gpu/vulkan-vr/eye_matrix.cpp
        src/gpu/vulkan-vr/functions.cpp src/gpu/vulkan-vr/panel.cpp
        src/vr/garage_cabin.cpp src/vr/openxr.cpp src/vr/vr.cpp
        src/gpu/vulkan-vr/headlights.cpp
        src/gpu/vulkan-vr/lamp_beams.cpp
        src/gpu/vulkan-vr/lamp_light.cpp
        src/gpu/vulkan-vr/lamp_shadows.cpp
        src/native/headlights.cpp
        src/native/lamp_beams.cpp
        src/native/lamp_light.cpp
        src/native/lamp_shadows.cpp
        src/native/upscale_scene.cpp)
    # FSR 3.1's upscaler, for the ray tracing renderer (docs/ray-tracing.md):
    # the few files of AMD's SDK it is, unchanged. The SDK's own build is for
    # Windows alone; compat.h and glue.cpp supply what it would.
    set(ITC_FFX "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/FidelityFX-SDK/sdk")
    add_library(itc_fsr STATIC
        ${ITC_FFX}/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp
        ${ITC_FFX}/src/backends/vk/ffx_vk.cpp
        ${ITC_FFX}/src/shared/ffx_assert.cpp
        ${ITC_FFX}/src/shared/ffx_breadcrumbs_list.cpp
        ${ITC_FFX}/src/shared/ffx_message.cpp
        ${ITC_FFX}/src/shared/ffx_object_management.cpp)
    target_include_directories(itc_fsr PRIVATE src ${ITC_FFX}/include/FidelityFX/host
        ${ITC_FFX}/src/shared ${ITC_FFX}/src/components ${ITC_FFX}/src/backends/shared)
    target_include_directories(itc_fsr SYSTEM PUBLIC ${ITC_FFX}/include)
    target_compile_definitions(itc_fsr PRIVATE FFX_FSR3UPSCALER)
    # (Not C++26, which drops the <codecvt> it uses.)
    set_target_properties(itc_fsr PROPERTIES CXX_STANDARD 20)
    if(MSVC)
        target_compile_options(itc_fsr PRIVATE /w
            "/FI${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/vulkan-rt/fsr/compat.h")
    else()
        target_compile_options(itc_fsr PRIVATE -w
            "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/vulkan-rt/fsr/compat.h")
        if(NOT WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
            target_compile_options(itc_fsr PRIVATE -mcmodel=large)
        endif()
    endif()
    target_link_libraries(itc_fsr PRIVATE itc_vulkan_headers)
endif()
# Dear ImGui: the mods' options (src/mods/overlay.cpp), and the enhanced renderers'
# settings panel (src/gpu/vulkan-rt/panel.cpp).
if(ITC_MODDING_ENABLED OR ITC_ENHANCED_RENDERING)
    set(ITC_IMGUI "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/imgui")
    add_library(itc_imgui STATIC ${ITC_IMGUI}/imgui.cpp ${ITC_IMGUI}/imgui_draw.cpp
        ${ITC_IMGUI}/imgui_tables.cpp ${ITC_IMGUI}/imgui_widgets.cpp src/mods/imgui_context.cpp)
    target_include_directories(itc_imgui PRIVATE src)
    target_include_directories(itc_imgui SYSTEM PUBLIC ${ITC_IMGUI})
    target_compile_definitions(itc_imgui PUBLIC "IMGUI_USER_CONFIG=\"mods/imgui_config.h\"")
    set_target_properties(itc_imgui PROPERTIES CXX_STANDARD 20)
    if(NOT WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(itc_imgui PRIVATE -mcmodel=large)
    endif()
    if(ITC_ENHANCED_RENDERING)
        target_sources(itc_imgui PRIVATE ${ITC_IMGUI}/backends/imgui_impl_vulkan.cpp)
        target_compile_definitions(itc_imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
        target_link_libraries(itc_imgui PRIVATE itc_vulkan_headers)
    endif()
endif()
if(ITC_MODDING_ENABLED)
    list(APPEND ITC_SOURCES
        src/mods/api_functions.cpp
        src/mods/loader.cpp
        src/mods/mod_table.cpp
        src/mods/options.cpp
        src/mods/overlay.cpp
        src/mods/pictures.cpp
        src/native/overlay_draw.cpp
        src/mods/scene.cpp)
endif()
if(WIN32 AND NOT ITC_WIN_X86)
    # The Direct3D 11 backend (docs/d3d11-backend.md, step 5); not in the
    # 32-bit build, which is for Windows XP.
    list(APPEND ITC_SOURCES src/gpu/d3d11/backend.cpp src/gpu/d3d11/submit_thread.cpp)
endif()
if(WIN32)
    # The Direct3D 9 backend, an experiment (docs/d3d9-backend.md).
    list(APPEND ITC_SOURCES src/gpu/d3d9/backend.cpp)
endif()

# Multiplayer (docs/networking.md): the game's side, and what it shares with
# the server (server/, a build of its own).
file(GLOB_RECURSE ITC_MULTIPLAYER_SOURCES CONFIGURE_DEPENDS src/multiplayer/*.cpp)
list(FILTER ITC_MULTIPLAYER_SOURCES EXCLUDE REGEX "/multiplayer/net/")
list(APPEND ITC_SOURCES ${ITC_MULTIPLAYER_SOURCES})
add_subdirectory(src/multiplayer/net)

itc_add_executable(itc ${ITC_SOURCES})
target_link_libraries(itc PRIVATE itc_net)
if(TARGET itc_imgui)
    target_link_libraries(itc PRIVATE itc_imgui)
endif()
if(ITC_ENHANCED_RENDERING)
    target_link_libraries(itc PRIVATE itc_fsr itc_openxr_headers)
    if(WIN32)
        add_dependencies(itc openxr_loader)  # (opened at run time, src/vr/openxr.cpp)
    endif()
    set_source_files_properties(src/gpu/vulkan-rt/panel.cpp src/gpu/vulkan-vr/panel.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}")  # launcher/, its settings
    set_source_files_properties(src/gpu/vulkan-rt/fsr/glue.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${ITC_FFX}/src/components")
endif()
if(WIN32)
    if(ITC_WIN_X86)
        # Windows XP: Direct3D 9 alone (no D3D11 backend, no DXGI).
        target_link_libraries(itc PRIVATE d3d9 shell32)
    else()
        target_link_libraries(itc PRIVATE d3d11 dxgi d3d9 shell32)
    endif()
    target_sources(itc PRIVATE src/base/crash_log_win.cpp src/app/progress_window_win.cpp)
    if(ITC_WIN_X86)
        # Windows XP: the imports it lacks (src/base/xp_imports_win.cpp, in
        # place of the Vista one), and the PE header's subsystem version.
        target_sources(itc PRIVATE src/base/xp_imports_win.cpp)
        target_link_options(itc PRIVATE "SHELL:-Xlinker /SUBSYSTEM:WINDOWS,5.01")
    else()
        target_sources(itc PRIVATE src/base/vista_imports_win.cpp)
    endif()
    # A symbol map beside the executable (not shipped), to name the offsets
    # the crash logger and Event Viewer give (docs/archived_docs/windows.md, "Crash logs").
    target_link_options(itc PRIVATE
        "LINKER:/MAP:$<TARGET_FILE_DIR:itc>/$<TARGET_FILE_BASE_NAME:itc>.map")
    if(ITC_COMPAT_CPU)
        if(NOT ITC_WIN_X86)
            set_target_properties(itc PROPERTIES OUTPUT_NAME itc-compat)
        endif()
        target_sources(itc PRIVATE src/base/roundeven_compat.cpp)
        target_compile_definitions(itc PRIVATE ITC_COMPAT_CPU=1)
        # SSE4.1 operations done the instruction's way where simde's fallback
        # differs (dpps), in every C++ file.
        target_compile_options(itc PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_SOURCE_DIR}/src/base/simd_compat.h>")
    endif()
endif()

# The example logic mods (docs/logic-mods.md), into mods/ next to the game: built
# from mod_sdk/ alone, as anyone's are.
if(ITC_MODDING_ENABLED)
    foreach(mod engine_torque parking_walk unlock_cut_cars alternate_handling drift_nitrous)
        add_library(mod_${mod} MODULE mod_sdk/examples/${mod}/${mod}.c)
        set_target_properties(mod_${mod} PROPERTIES PREFIX "" OUTPUT_NAME ${mod}
            C_VISIBILITY_PRESET hidden
            LIBRARY_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:itc>/mods/${mod}"
            RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:itc>/mods/${mod}")
        target_include_directories(mod_${mod} PRIVATE mod_sdk)
        if(UNIX)
            target_link_libraries(mod_${mod} PRIVATE m)
        endif()
        add_custom_command(TARGET mod_${mod} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/mod_sdk/examples/${mod}/MOD.xml" "$<TARGET_FILE_DIR:mod_${mod}>")
    endforeach()
endif()

# The asset cache's progress window on Linux (docs/asset-cache.md): Qt 6, in a
# library itc loads when it needs it, so itc itself doesn't depend on Qt.
if(NOT WIN32)
    target_sources(itc PRIVATE src/app/progress_window_linux.cpp)
    target_link_libraries(itc PRIVATE ${CMAKE_DL_LIBS})
    find_package(Qt6 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_library(itcprogress MODULE src/app/progress_window_qt.cpp)
        set_target_properties(itcprogress PROPERTIES PREFIX "")
        target_include_directories(itcprogress PRIVATE src)
        target_link_libraries(itcprogress PRIVATE Qt6::Widgets)
        add_dependencies(itc itcprogress)
    else()
        message(STATUS "Qt 6 Widgets not found: itcprogress.so (the asset cache's progress "
                       "window) not built")
    endif()
endif()

# itcconfig, the settings window (docs/archived_docs/launcher.md): on Linux in Qt 6
# Widgets, built when Qt 6 is found; on Windows in plain Win32 (Windows 7
# and later). SDL only for its key names.
set(ITC_LAUNCHER_SOURCES launcher/config_file.cpp launcher/key_names.cpp)
if(ITC_MODDING_ENABLED)
    list(APPEND ITC_LAUNCHER_SOURCES launcher/mod_list.cpp)
endif()
if(WIN32)
    # The manifest (themed controls, dpi-aware, Windows 7 to 11, no
    # elevation) is embedded as written by itcconfig.rc, with the linker's
    # own manifest off: lld-link's merge of the two broke trustInfo, and
    # Windows refused to start the program (docs/archived_docs/launcher.md).
    if(ITC_WIN_X86)
        set(ITC_LAUNCHER_RC launcher/itcconfig_x86.rc)  # x86, XP's trustInfo
    else()
        set(ITC_LAUNCHER_RC launcher/itcconfig.rc)
    endif()
    add_executable(itcconfig WIN32 launcher/main_win32.cpp ${ITC_LAUNCHER_RC}
        ${ITC_LAUNCHER_SOURCES})
    target_link_libraries(itcconfig PRIVATE SDL3::SDL3-static comctl32 shell32)
    # In the link libraries, not the link options: CMake's Windows-Clang rule
    # puts its own /MANIFEST:EMBED after the options, and lld-link takes the
    # last one.
    target_link_libraries(itcconfig PRIVATE -Wl,/MANIFEST:NO)
    if(ITC_WIN_X86)
        target_sources(itcconfig PRIVATE src/base/xp_imports_win.cpp)
        target_link_options(itcconfig PRIVATE "SHELL:-Xlinker /SUBSYSTEM:WINDOWS,5.01")
    endif()
else()
    find_package(Qt6 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_executable(itcconfig launcher/main_qt.cpp ${ITC_LAUNCHER_SOURCES})
        target_link_libraries(itcconfig PRIVATE Qt6::Widgets SDL3::SDL3-static)
    else()
        message(STATUS "Qt 6 Widgets not found: itcconfig (the settings window) not built")
    endif()
endif()
if(TARGET itcconfig)
    # key_names.cpp includes SDL's tables of the system's key codes; the shim
    # stands in for the internal header they need.
    # (src: mods/mod_names.h, the mods' file names, shared with itc.)
    target_include_directories(itcconfig PRIVATE src launcher/sdl_shim ${ITC_THIRDPARTY}/SDL/src)
endif()

# The coverage build (itc_coverage: which recompiled functions ran in play,
# docs/archived_docs/coverage.md) instrumented the recompiled code, which isn't built since
# the rewiring's stage 5: no recompiled function runs. Its last list stays in
# coverage/seen_in_play.txt.

# The physics' unit tests (itc_unit_tests, docs/archived_docs/unit-tests.md): off by
# default and left out of `all`; itc_recomp/tools/unit_tests.sh builds them
# on their own in a build folder of their own instead.
option(ITC_UNIT_TESTS "Add the physics' unit tests (itc_unit_tests)" OFF)
if(ITC_UNIT_TESTS)
    add_subdirectory(unit_tests)
endif()

# Decodes one XMA wave from a game bank with our FFmpeg (B2 in
# docs/archived_docs/rexglue-removal.md; how to run it is at the top of the file). Not
# built by default.
add_executable(itc_xma_check EXCLUDE_FROM_ALL tests/xma_check.cpp)
target_link_libraries(itc_xma_check PRIVATE itc_xma itc_avcodec)

# Plays one movie through src/movies/ in real time (docs/archived_docs/native-movies.md; how
# to run it is at the top of the file). Not built by default.
add_executable(itc_movie_check EXCLUDE_FROM_ALL tests/movie_check.cpp)
target_link_libraries(itc_movie_check PRIVATE itc_movies)
