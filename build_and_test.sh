#!/bin/sh
# Linux/macOS quick build without CMake: builds the server and runs every test.
set -e
cd "$(dirname "$0")/server"
mkdir -p ../build
FLAGS="-std=c++17 -O2 -Wall -Wextra -pthread"
g++ $FLAGS -o ../build/ludoverse_server main.cpp network/WebSocketServer.cpp game/*.cpp dsa/NameTrie.cpp
for t in TestDSA TestLudoLogic TestGameManager TestAI TestPlayerLeave TestNameTrie; do
  g++ $FLAGS -o ../build/$t tests/$t.cpp game/*.cpp dsa/NameTrie.cpp; ../build/$t
done
g++ $FLAGS -o ../build/TestNetwork tests/TestNetwork.cpp network/WebSocketServer.cpp game/*.cpp dsa/NameTrie.cpp
(cd ../build && ./TestNetwork)
echo "ALL TESTS PASSED. Run: build/ludoverse_server"
