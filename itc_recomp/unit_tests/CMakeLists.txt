# The physics' unit tests (docs/archived_docs/unit-tests.md): itc_unit_tests, a standalone
# executable built from the car physics' sources and the code they reach,
# with small stubs (stubs.cpp) where they reach lifted code or other
# subsystems. It runs without the game: no window, no game
# data, no other threads.
#
# Built two ways, neither touching the game's own build:
# - on its own (itc_recomp/tools/unit_tests.sh configures this folder as the
#   top-level project, in its own build folder: no SDL or FFmpeg to set up),
#   with ITC_UNIT_TESTS_COVERAGE for clang's source-based coverage;
# - from itc_recomp/CMakeLists.txt with -DITC_UNIT_TESTS=ON (off by
#   default), as a target left out of `all`.

cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(itc_unit_tests LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(ITC_UNIT_TESTS_STANDALONE ON)
endif()

option(ITC_UNIT_TESTS_COVERAGE "Instrument the unit tests for llvm-cov" OFF)

set(ITC_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(ITC_SRC ${ITC_ROOT}/src)

# The physics the tests call, and what they reach (the link closure),
# built with the game's float rules (the same files are in
# itc_recomp/CMakeLists.txt's -ffp-model=strict list).
set(ITC_UNIT_PHYSICS_SOURCES
    ${ITC_SRC}/car_physics/car_data.cpp
    ${ITC_SRC}/car_physics/car_setup.cpp
    ${ITC_SRC}/car_physics/collision_world.cpp
    ${ITC_SRC}/car_physics/rigid_body.cpp
    ${ITC_SRC}/car_physics/vehicle_physics.cpp
    ${ITC_SRC}/car_physics/vehicle_state.cpp
    ${ITC_SRC}/car_physics/vehicle_step.cpp
    ${ITC_SRC}/car_physics/vehicle_update.cpp
    ${ITC_SRC}/vehicle/vehicle.cpp
    ${ITC_SRC}/collision/box_box.cpp
    ${ITC_SRC}/collision/boxes.cpp
    ${ITC_SRC}/collision/impacts.cpp
    ${ITC_SRC}/collision/pairs.cpp
    ${ITC_SRC}/collision/shape_record.cpp
    ${ITC_SRC}/collision/shapes.cpp
    ${ITC_SRC}/track_collision/track_cell.cpp
    ${ITC_SRC}/track_collision/track_ground.cpp
    ${ITC_SRC}/track_collision/track_mesh.cpp
    ${ITC_SRC}/track_collision/track_wall_query.cpp
    ${ITC_SRC}/track_collision/track_walls.cpp
    ${ITC_SRC}/track_collision/track_world.cpp
    ${ITC_SRC}/matrix_math/matrix_math.cpp
    ${ITC_SRC}/c_runtime/math.cpp
    ${ITC_SRC}/accessories/swing.cpp
    # The opponents' unlock conditions (test_race_event_unlocks.cpp).
    ${ITC_SRC}/race_event/conditions.cpp
)
# Built with the default float rules, as in the game.
set(ITC_UNIT_SUPPORT_SOURCES
    ${ITC_SRC}/c_runtime/strings.cpp
    ${ITC_SRC}/c_runtime/arrays.cpp
    ${ITC_SRC}/vehicle_accessors/vehicle_accessors.cpp
    ${ITC_SRC}/vehicle_accessors/vectors.cpp
    ${ITC_SRC}/data_tables/data_tables.cpp
    ${ITC_SRC}/mods/mod_table.cpp
    ${ITC_SRC}/base/flags.cpp
    ${ITC_SRC}/base/log.cpp
    ${ITC_SRC}/base/os_memory.cpp
    ${ITC_SRC}/base/fma.cpp
    ${ITC_SRC}/base/unreached.cpp
    ${ITC_SRC}/memory/heap.cpp
    ${ITC_SRC}/memory/mapping.cpp
    ${ITC_SRC}/memory/handles.cpp
    ${ITC_SRC}/memory/host_copy.cpp
    ${ITC_SRC}/memory/owner_fields.cpp
    ${ITC_SRC}/memory/c_runtime_heap.cpp
    # What Xbox Live answered (test_live_answers.cpp).
    ${ITC_SRC}/multiplayer/live_answers.cpp
    # The check of the opponent's car (test_car_check.cpp).
    ${ITC_SRC}/multiplayer/car_check.cpp
    # The opponent's car online (test_car_sync.cpp).
    ${ITC_SRC}/multiplayer/race/car_sync_path.cpp
    ${ITC_SRC}/multiplayer/race/car_sync_car.cpp
    ${ITC_SRC}/image/image.cpp
    ${ITC_SRC}/image/image_rdata.cpp
    ${ITC_SRC}/image/image_data.cpp
)
file(GLOB ITC_UNIT_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

# The rival logo's load (test_rival_logo_load.cpp): its lifted functions,
# copied out of their batch, which reaches too much of the game to link.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ITC_UNIT_RIVAL_LOGO ${CMAKE_CURRENT_BINARY_DIR}/rival_logo_lifted.cpp)
add_custom_command(OUTPUT ${ITC_UNIT_RIVAL_LOGO}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/extract_lifted.py
        ${ITC_SRC}/lifted/batch_012.cpp ${ITC_UNIT_RIVAL_LOGO} f822116A0 f822117B8 f82211878
    DEPENDS ${ITC_SRC}/lifted/batch_012.cpp ${CMAKE_CURRENT_SOURCE_DIR}/extract_lifted.py
    VERBATIM)
list(APPEND ITC_UNIT_TEST_SOURCES ${ITC_UNIT_RIVAL_LOGO})

add_executable(itc_unit_tests ${ITC_UNIT_TEST_SOURCES} ${ITC_UNIT_PHYSICS_SOURCES}
    ${ITC_UNIT_SUPPORT_SOURCES})
if(NOT ITC_UNIT_TESTS_STANDALONE)
    set_target_properties(itc_unit_tests PROPERTIES EXCLUDE_FROM_ALL ON)
endif()

# "unit_tests/..." from itc_recomp/, the game's headers from src/.
target_include_directories(itc_unit_tests PRIVATE ${ITC_SRC} ${ITC_ROOT} ${ITC_ROOT}/thirdparty)
target_include_directories(itc_unit_tests SYSTEM PRIVATE ${ITC_ROOT}/thirdparty/simde)
target_compile_definitions(itc_unit_tests PRIVATE ITC_NO_HARNESSES ITC_UNIT_TESTS
    ITC_MODDING_ENABLED=1)
# The game's CPU flags (CMakePresets.json's -march=x86-64-v2, itc's
# -msse4.1), so the physics' arithmetic is the game's.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    if(ITC_UNIT_TESTS_STANDALONE)
        target_compile_options(itc_unit_tests PRIVATE -march=x86-64-v2)
    endif()
    target_compile_options(itc_unit_tests PRIVATE -msse4.1)
endif()

# The flat ground (stubs.cpp): the ground callback and TrackPosition::Update
# wrapped (the linker's --wrap: the physics' calls go to stubs.cpp's
# __wrap_ functions, which may call the real ones as __real_).
target_link_options(itc_unit_tests PRIVATE
    "LINKER:--wrap=_ZN15track_collision28TrackCollisionGroundCallbackERNS_16HostGroundResultEjRKNS_3PosE"
    "LINKER:--wrap=_ZN15track_collision19TrackPositionUpdateERKNS_3PosEj")
find_program(ITC_UNIT_TESTS_LLD ld.lld)
if(ITC_UNIT_TESTS_LLD)
    target_link_options(itc_unit_tests PRIVATE -fuse-ld=lld)
endif()

# The game's float rules for the physics (itc_recomp/CMakeLists.txt): the
# translated code's arithmetic, no contraction.
set_source_files_properties(${ITC_UNIT_PHYSICS_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-ffp-model=strict;-ffp-contract=off")

if(ITC_UNIT_TESTS_COVERAGE)
    target_compile_options(itc_unit_tests PRIVATE -fprofile-instr-generate -fcoverage-mapping)
    target_link_options(itc_unit_tests PRIVATE -fprofile-instr-generate)
endif()
