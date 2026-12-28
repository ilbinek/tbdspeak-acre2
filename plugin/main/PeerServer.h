#pragma once

#include "compat.h"

#include "IServer.h"
#include "Macros.h"
#include "Types.h"

#include <deque>
#include <map>
#include <string>

/*
 * The other players in the channel, the sibling of CCommandServer: ACRE2's messages go
 * to them as they are, as events of TBDSpeak's plugins.
 *
 * What the player is saying is in the plugin's state as well, which TBDSpeak gives to
 * whoever comes later. In TeamSpeak they hear nothing of somebody until the next time
 * they begin to speak, and a message that is lost leaves somebody speaking for ever.
 */
class CPeerServer : public IServer {
public:
    CPeerServer();
    ~CPeerServer() {}

    acre::Result initialize(void) final;
    acre::Result shutdown(void) final;

    acre::Result sendMessage(IMessage *const msg) final;
    acre::Result handleMessage(unsigned char *const) final { return acre::Result::notImplemented; }
    acre::Result release(void) final { return acre::Result::ok; }

    void setConnected(const bool value) final { m_connected = value; }
    bool getConnected() const final { return m_connected; }
    void setId(const acre::id_t value) final { m_id = value; }
    acre::id_t getId() const final { return m_id; }

    // The player's own messages come back to them, as in TeamSpeak, whose channel includes whoever sends.
    // ACRE2 needs it: the game takes a radio for one it still transmits on, and plays nothing that comes in
    // on it, until it is told that the player themselves has stopped speaking (fnc_remoteStopSpeaking.sqf).
    // Not from within sendMessage(), whose callers are not done yet.
    bool deliverOwn();
    // Somebody's message
    void onEvent(const acre::id_t from, const std::string &message);
    // Somebody's state is new, or they no longer have the plugin or are no longer in the channel
    void onState(const acre::id_t from, const bool running, const std::string &state);
    // Once a second: what a lost message has left wrong
    void repair();
    // The game is gone, and with it what the player was saying
    void onGameDisconnected();
    // A new game knows nothing of those who are speaking already
    void onGameConnected();
    // Nobody is there any more
    void clear();

    // The versions of ACRE2 of those who have it
    const std::map<acre::id_t, std::string> &getVersions() const { return m_versions; }

private:
    struct State {
        std::string speaking;
        int64_t at;
    };

    void updateState();
    void repair(const acre::id_t from, const std::string &speaking);
    void call(const std::string &message);

    acre::id_t m_id;
    bool m_connected;
    std::deque<std::string> m_own; // sent, and not yet back
    std::string m_speaking; // the last ext_remoteStartSpeaking, until ext_remoteStopSpeaking
    std::map<acre::id_t, std::string> m_versions;
    std::map<acre::id_t, std::string> m_speakers; // the same as m_speaking, of the others
    std::map<acre::id_t, State> m_states;           // what they last had there, and when it came
    std::map<acre::id_t, int64_t> m_heard;          // when their last message came
};
