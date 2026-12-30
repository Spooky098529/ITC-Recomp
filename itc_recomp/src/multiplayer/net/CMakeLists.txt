# itc_net: what the game and the server share (docs/networking.md). Nothing of
# the game's in it. Added by both builds.
add_library(itc_net STATIC ${CMAKE_CURRENT_LIST_DIR}/crypto.cpp
    ${CMAKE_CURRENT_LIST_DIR}/handshake.cpp ${CMAKE_CURRENT_LIST_DIR}/link.cpp
    ${CMAKE_CURRENT_LIST_DIR}/socket.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../../../thirdparty/Monocypher/src/monocypher.c)
target_include_directories(itc_net PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../..)
target_include_directories(itc_net SYSTEM PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../../../thirdparty/Monocypher/src)
if(WIN32)
    target_link_libraries(itc_net PUBLIC ws2_32 advapi32)
endif()
