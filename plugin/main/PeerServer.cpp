#include "PeerServer.h"

#include "Engine.h"
#include "Log.h"
#include "TBDClient.h"
#include "TextMessage.h"

#include "tbd_plugin.h"

#include <memory>

#define START_SPEAKING "ext_remoteStartSpeaking:"
#define STOP_SPEAKING  "ext_remoteStopSpeaking:"

#define SETTLED (500 * 1000000LL)

static bool startsWith(const std::string &text, const char *const prefix) {
    return text.compare(0, strlen(prefix), prefix) == 0;
}

CPeerServer::CPeerServer() : m_id(0), m_connected(true) {
}

acre::Result CPeerServer::initialize(void) {
    this->updateState();
    return acre::Result::ok;
}

acre::Result CPeerServer::shutdown(void) {
    return acre::Result::ok;
}

acre::Result CPeerServer::sendMessage(IMessage *const msg) {
    if (msg == nullptr) {
        return acre::Result::error;
    }
    const std::string message = (const char *)msg->getData();
    delete msg;

    const int32_t result = tbd_peers_event(0, message.data(), static_cast<uint32_t>(message.size()));
    m_own.push_back(message);

    // The state repeats it, also when there are too many messages for an event
    if (startsWith(message, START_SPEAKING)) {
        m_speaking = message;
        this->updateState();
    } else if (startsWith(message, STOP_SPEAKING)) {
        m_speaking.clear();
        this->updateState();
    }
    return (result == TBD_OK) ? acre::Result::ok : acre::Result::error;
}

void CPeerServer::updateState() {
    const std::string state = std::string(ACRE_VERSION) + "\n" + m_speaking;
    tbd_peers_state(state.data(), static_cast<uint32_t>(state.size()));
}

bool CPeerServer::deliverOwn() {
    const bool any = !m_own.empty();
    while (!m_own.empty()) {
        const std::string message = m_own.front();
        m_own.pop_front();
        if (static_cast<CTBDClient *>(CEngine::getInstance()->getClient())->isOnline()) {
            this->call(message);
        }
    }
    return any;
}

void CPeerServer::onGameDisconnected() {
    m_own.clear();
    m_speaking.clear();
    this->updateState();
    while (!CEngine::getInstance()->speakingList.empty()) {
        CEngine::getInstance()->remoteStopSpeaking(CEngine::getInstance()->speakingList.begin()->first);
    }
}

void CPeerServer::onGameConnected() {
    for (const auto &speaker : m_speakers) {
        this->call(speaker.second);
    }
}

void CPeerServer::clear() {
    m_own.clear();
    m_versions.clear();
    m_states.clear();
    m_heard.clear();
    m_speakers.clear();
    while (!CEngine::getInstance()->speakingList.empty()) {
        CEngine::getInstance()->remoteStopSpeaking(CEngine::getInstance()->speakingList.begin()->first);
    }
}

void CPeerServer::call(const std::string &message) {
    std::string text = message;
    CEngine::getInstance()->getRpcEngine()->runRemoteProcedure(this, new CTextMessage(&text[0], text.length()));
    CEngine::getInstance()->getRpcEngine()->exWorkerStep();
}

void CPeerServer::onEvent(const acre::id_t from, const std::string &message) {
    // Only what is meant for others, and only about themselves: somebody can have changed their plugin
    std::string text = message;
    const std::unique_ptr<CTextMessage> parsed(new CTextMessage(&text[0], text.length()));
    if (!parsed->isValid() || (parsed->getProcedureName() == nullptr) || !startsWith(parsed->getProcedureName(), "ext_")
          || (static_cast<acre::id_t>(parsed->getParameterAsInt(0)) != from)) {
        LOG("A message of %u was not theirs to send", from);
        return;
    }
    m_heard[from] = tbd_now();
    if (startsWith(message, START_SPEAKING)) {
        m_speakers[from] = message;
    } else if (startsWith(message, STOP_SPEAKING)) {
        m_speakers.erase(from);
    }
    this->call(message);
}

void CPeerServer::onState(const acre::id_t from, const bool running, const std::string &state) {
    if (!running) {
        m_versions.erase(from);
        m_states.erase(from);
        m_heard.erase(from);
        m_speakers.erase(from);
        CEngine::getInstance()->remoteStopSpeaking(from);
        return;
    }

    const size_t line = state.find('\n');
    const bool isNew = m_versions.count(from) == 0;
    m_versions[from] = state.substr(0, std::min<size_t>(line, 32));
    const std::string speaking = (line == std::string::npos) ? "" : state.substr(line + 1);
    if (!speaking.empty() && !startsWith(speaking, START_SPEAKING)) {
        return;
    }
    m_states[from] = {speaking, tbd_now()};
    if (isNew && (m_heard.count(from) == 0)) {
        this->repair(from, speaking); // there have been no messages to know it from
    }
}

// Messages and states do not come in the order they were sent in: a state can be older than the message before
// it. So one that says something else than the messages counts only when it came last and nothing has followed.
void CPeerServer::repair() {
    const int64_t now = tbd_now();
    const std::map<acre::id_t, State> states = m_states;
    for (const auto &state : states) {
        const auto it = m_speakers.find(state.first);
        const std::string known = (it != m_speakers.end()) ? it->second : "";
        const auto heard = m_heard.find(state.first);
        const int64_t last = (heard != m_heard.end()) ? heard->second : 0;
        if ((known != state.second.speaking) && (state.second.at >= last) && (now - state.second.at > SETTLED)) {
            this->repair(state.first, state.second.speaking);
            m_states.erase(state.first); // once, also when it was nonsense
        }
    }
}

void CPeerServer::repair(const acre::id_t from, const std::string &speaking) {
    // They have stopped, or stopped and begun something else
    m_speakers.erase(from);
    CEngine::getInstance()->remoteStopSpeaking(from);
    if (!speaking.empty()) {
        this->onEvent(from, speaking);
    }
}
