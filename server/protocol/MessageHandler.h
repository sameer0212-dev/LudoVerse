// MessageHandler.h - the JSON message protocol shared by browser and server.
// Every message is a JSON object with a "type" field. Helpers here build the
// common replies so every part of the server speaks the same language.
#ifndef LUDOVERSE_MESSAGEHANDLER_H
#define LUDOVERSE_MESSAGEHANDLER_H
#include <string>
#include "Json.h"

namespace Msg {
    // ---- client -> server ----
    const char* const CREATE_ROOM = "CREATE_ROOM";
    const char* const JOIN_ROOM = "JOIN_ROOM";
    const char* const LEAVE_ROOM = "LEAVE_ROOM";
    const char* const PLAYER_READY = "PLAYER_READY";
    const char* const START_GAME = "START_GAME";
    const char* const ROLL_DICE = "ROLL_DICE";
    const char* const MOVE_TOKEN = "MOVE_TOKEN";
    const char* const PLAY_AGAIN = "PLAY_AGAIN";
    const char* const CREATE_AI_ROOM = "CREATE_AI_ROOM";
    const char* const JOIN_QUEUE = "JOIN_QUEUE";
    const char* const LEAVE_QUEUE = "LEAVE_QUEUE";
    const char* const GET_LEADERBOARD = "GET_LEADERBOARD";
    const char* const PING = "PING";
    const char* const GET_NAME_SUGGESTIONS = "GET_NAME_SUGGESTIONS";   // {prefix} -> NAME_SUGGESTIONS
    // ---- server -> client ----
    const char* const CONNECTED = "CONNECTED";
    const char* const ROOM_JOINED = "ROOM_JOINED";
    const char* const LEFT_ROOM = "LEFT_ROOM";
    const char* const PLAYER_JOINED = "PLAYER_JOINED";
    const char* const PLAYER_LEFT = "PLAYER_LEFT";
    const char* const GAME_STATE = "GAME_STATE";
    const char* const DICE_RESULT = "DICE_RESULT";
    const char* const GAME_OVER = "GAME_OVER";
    const char* const LEADERBOARD = "LEADERBOARD";
    const char* const QUEUE_STATUS = "QUEUE_STATUS";
    const char* const PONG = "PONG";
    const char* const NAME_SUGGESTIONS = "NAME_SUGGESTIONS";           // {prefix, names: [...]}
    const char* const ERROR_MSG = "ERROR";

    inline Json make(const char* type) {
        Json j = Json::object();
        j.set("type", type);
        return j;
    }

    inline Json makeError(const std::string& text) {
        Json j = make(ERROR_MSG);
        j.set("message", text);
        return j;
    }
}

#endif
