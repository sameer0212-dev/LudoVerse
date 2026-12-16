cmake_minimum_required(VERSION 3.10)
project(LudoVerse CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

# Game rules + rooms + manager: no networking inside (easy to test)
add_library(ludocore STATIC game/LudoLogic.cpp game/GameRoom.cpp game/GameManager.cpp game/AIPlayer.cpp dsa/NameTrie.cpp)
target_include_directories(ludocore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Networking layer
add_library(ludonet STATIC network/WebSocketServer.cpp)
target_link_libraries(ludonet PUBLIC ludocore Threads::Threads)
if(WIN32)
  target_link_libraries(ludonet PUBLIC ws2_32)
  target_compile_definitions(ludonet PUBLIC _WIN32_WINNT=0x0601)
endif()

add_executable(ludoverse_server main.cpp)
target_link_libraries(ludoverse_server ludonet)

# Tests
enable_testing()
foreach(t TestDSA TestLudoLogic TestGameManager TestAI TestPlayerLeave TestNetwork TestNameTrie)
  add_executable(${t} tests/${t}.cpp)
  target_link_libraries(${t} ludonet)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
