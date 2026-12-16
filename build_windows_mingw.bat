@echo off
REM Builds LudoVerse with MinGW-w64 g++ (no CMake needed). Run from the project folder.
if not exist build mkdir build
cd server
g++ -std=c++17 -O2 -pthread -o ..\build\ludoverse_server.exe main.cpp network\WebSocketServer.cpp game\LudoLogic.cpp game\GameRoom.cpp game\GameManager.cpp game\AIPlayer.cpp dsa\NameTrie.cpp -lws2_32
if errorlevel 1 (echo BUILD FAILED & exit /b 1)
echo Build OK: build\ludoverse_server.exe
cd ..
