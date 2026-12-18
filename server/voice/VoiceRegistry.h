// VoiceRegistry.h - who is taking part in a room's voice chat (signaling bookkeeping only).
// The server never touches audio: audio travels directly between browsers (WebRTC).
// This registry only remembers, per player id, which room they joined voice in and whether
// their microphone is on, so GameManager can relay signaling messages between players of the
// SAME room and nobody else.
#ifndef LUDOVERSE_VOICEREGISTRY_H
#define LUDOVERSE_VOICEREGISTRY_H
#include <map>
#include <string>
#include <vector>

struct VoiceMember {
    std::string roomCode;
    bool micOn;
    VoiceMember() : micOn(false) {}
};

class VoiceRegistry {
public:
    // join: the player announces that their browser can take part in voice chat.
    // If they were registered for another room before, the old entry is simply replaced.
    void join(const std::string& playerId, const std::string& roomCode) {
        VoiceMember member;
        member.roomCode = roomCode;
        members[playerId] = member;
    }

    // leave: returns true if the player was registered.
    bool leave(const std::string& playerId) { return members.erase(playerId) > 0; }

    bool isMember(const std::string& playerId) const { return members.find(playerId) != members.end(); }

    bool setMic(const std::string& playerId, bool micOn) {
        std::map<std::string, VoiceMember>::iterator it = members.find(playerId);
        if (it == members.end()) return false;
        it->second.micOn = micOn;
        return true;
    }

    bool micOn(const std::string& playerId) const {
        std::map<std::string, VoiceMember>::const_iterator it = members.find(playerId);
        return it != members.end() && it->second.micOn;
    }

    // sameRoom: both players are registered AND registered for the same room.
    bool sameRoom(const std::string& a, const std::string& b) const {
        std::map<std::string, VoiceMember>::const_iterator ia = members.find(a);
        std::map<std::string, VoiceMember>::const_iterator ib = members.find(b);
        if (ia == members.end() || ib == members.end()) return false;
        return ia->second.roomCode == ib->second.roomCode;
    }

    // peersOf: every OTHER player registered in the same room as playerId.
    std::vector<std::string> peersOf(const std::string& playerId) const {
        std::vector<std::string> peers;
        std::map<std::string, VoiceMember>::const_iterator me = members.find(playerId);
        if (me == members.end()) return peers;
        for (std::map<std::string, VoiceMember>::const_iterator it = members.begin(); it != members.end(); ++it)
            if (it->first != playerId && it->second.roomCode == me->second.roomCode) peers.push_back(it->first);
        return peers;
    }

    // dropRoom: the room was deleted, forget everybody who was in it.
    void dropRoom(const std::string& roomCode) {
        for (std::map<std::string, VoiceMember>::iterator it = members.begin(); it != members.end();) {
            if (it->second.roomCode == roomCode) members.erase(it++);
            else ++it;
        }
    }

    int size() const { return (int)members.size(); }

private:
    std::map<std::string, VoiceMember> members;   // player id -> voice state
};

#endif
