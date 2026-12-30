# itc-server, the multiplayer server (docs/networking.md), built on its own:
#   itc_recomp/tools/server_tests.sh   builds it and runs its tests
# Targets: itc-server, itc-fake-player (a player without the game, for
# testing), itc_server_tests. docs/multiplayer-server.md: a build to run.
cmake_minimum_required(VERSION 3.25)
project(itc_server LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "itc-server is for Linux only (docs/multiplayer-server.md). "
        "On Windows, build and run it in WSL.")
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(ITC_SERVER_SANITIZE "Build with the address and undefined behavior sanitizers" OFF)
if(ITC_SERVER_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
add_subdirectory(../src/multiplayer/net net)
include(../cmake/version.cmake)  # ITC_VERSION, for the start's log line

# So the programs run on a server with an older C++ library than the build PC's.
if(NOT ITC_SERVER_SANITIZE)
    add_link_options(-static-libstdc++ -static-libgcc)
endif()

# SQLite 3.55.0 (public domain), for ranks.db: sqlite.org's amalgamation,
# downloaded once and checked. Without a connection, put the zip there by hand.
set(ITC_SQLITE sqlite-amalgamation-3550000)
set(ITC_SQLITE_ZIP ${CMAKE_CURRENT_SOURCE_DIR}/../out/downloads/${ITC_SQLITE}.zip)
file(DOWNLOAD https://sqlite.org/2026/${ITC_SQLITE}.zip ${ITC_SQLITE_ZIP}
    EXPECTED_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214)
if(NOT EXISTS ${CMAKE_BINARY_DIR}/${ITC_SQLITE}/sqlite3.c)
    file(ARCHIVE_EXTRACT INPUT ${ITC_SQLITE_ZIP} DESTINATION ${CMAKE_BINARY_DIR})
endif()
add_library(itc_sqlite STATIC ${CMAKE_BINARY_DIR}/${ITC_SQLITE}/sqlite3.c)
target_include_directories(itc_sqlite SYSTEM PUBLIC ${CMAKE_BINARY_DIR}/${ITC_SQLITE})
target_compile_definitions(itc_sqlite PRIVATE SQLITE_THREADSAFE=2 SQLITE_DQS=0
    SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_DEPRECATED SQLITE_DEFAULT_MEMSTATUS=0)
target_link_libraries(itc_sqlite PRIVATE Threads::Threads)

# Everything but main.cpp, for the tests to link.
file(GLOB ITC_SERVER_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(REMOVE_ITEM ITC_SERVER_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
add_library(itc_server_lib STATIC ${ITC_SERVER_SOURCES})
target_include_directories(itc_server_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(itc_server_lib PUBLIC -Wall -Wextra)
target_link_libraries(itc_server_lib PUBLIC itc_net Threads::Threads PRIVATE itc_sqlite)

add_executable(itc-server src/main.cpp)
target_include_directories(itc-server PRIVATE ${CMAKE_BINARY_DIR}/itc_include)
target_link_libraries(itc-server PRIVATE itc_server_lib)

file(GLOB ITC_FAKE_PLAYER_SOURCES CONFIGURE_DEPENDS fake_player/*.cpp)
list(REMOVE_ITEM ITC_FAKE_PLAYER_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/fake_player/main.cpp)
if(ITC_FAKE_PLAYER_SOURCES)
    add_library(itc_fake_player_lib STATIC ${ITC_FAKE_PLAYER_SOURCES})
    target_include_directories(itc_fake_player_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(itc_fake_player_lib PUBLIC -Wall -Wextra)
    target_link_libraries(itc_fake_player_lib PUBLIC itc_net Threads::Threads)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/fake_player/main.cpp)
        add_executable(itc-fake-player fake_player/main.cpp)
        target_link_libraries(itc-fake-player PRIVATE itc_fake_player_lib)
    endif()
endif()

file(GLOB ITC_SERVER_TESTS CONFIGURE_DEPENDS tests/*.cpp)
add_executable(itc_server_tests ${ITC_SERVER_TESTS})
target_link_libraries(itc_server_tests PRIVATE itc_server_lib itc_sqlite)
if(TARGET itc_fake_player_lib)
    target_link_libraries(itc_server_tests PRIVATE itc_fake_player_lib)
endif()
# For tests that run the real programs.
add_dependencies(itc_server_tests itc-server)
target_compile_definitions(itc_server_tests PRIVATE ITC_SERVER_EXE="$<TARGET_FILE:itc-server>")
if(TARGET itc-fake-player)
    add_dependencies(itc_server_tests itc-fake-player)
    target_compile_definitions(itc_server_tests PRIVATE
        ITC_FAKE_PLAYER_EXE="$<TARGET_FILE:itc-fake-player>")
endif()
