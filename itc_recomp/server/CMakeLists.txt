# itc-server, the multiplayer server (docs/networking.md), built on its own:
#   itc_recomp/tools/server_tests.sh   builds it and runs its tests
cmake_minimum_required(VERSION 3.25)
project(itc_server LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(ITC_SERVER_SANITIZE "Build with the address and undefined behavior sanitizers" OFF)
if(ITC_SERVER_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()
add_subdirectory(../src/multiplayer/net net)

file(GLOB ITC_SERVER_TESTS CONFIGURE_DEPENDS tests/*.cpp)
add_executable(itc_server_tests ${ITC_SERVER_TESTS})
target_include_directories(itc_server_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(itc_server_tests PRIVATE -Wall -Wextra)
target_link_libraries(itc_server_tests PRIVATE itc_net)
