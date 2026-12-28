#include "NamedPipeServer.h"

#include "Engine.h"
#include "Log.h"
#include "NamedPipes.h"
#include "PeerServer.h"
#include "Sounds.h"
#include "TBDClient.h"
#include "TextMessage.h"

#include "tbd_plugin.h"

/*
 * CNamedPipeServer over the pipes that TBDSpeak opens for the plugin ("listen" in
 * plugin.json). TBDSpeak makes them, also in the Wine of a game on Linux, and says who
 * has connected and what they have written; a message on a pipe is a message here.
 *
 * The class is ACRE2Core's. What was two threads that waited is a step when something
 * has happened and one with every tick, and the handles are connections' numbers.
 */

// So much is kept for a game that is not there
#define MAX_QUEUE 1000

static clock_t lastRead;
static clock_t lastWrite;
static uint64_t messagesRead;
static uint64_t messagesWritten;

static inline HANDLE toHandle(const uint32_t connection) { return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(connection)); }
static inline uint32_t toConnection(const HANDLE handle) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(handle)); }
static inline CNamedPipeServer *getServer() { return static_cast<CNamedPipeServer *>(CEngine::getInstance()->getGameServer()); }

CNamedPipeServer::CNamedPipeServer(std::string fromPipeName, std::string toPipeName) {
    this->setConnectedWrite(false);
    this->setConnectedRead(false);
    this->setPipeHandleWrite(INVALID_HANDLE_VALUE);
    this->setPipeHandleRead(INVALID_HANDLE_VALUE);
    this->setShuttingDown(false);

    this->setFromPipeName(fromPipeName);
    this->setToPipeName(toPipeName);
}

CNamedPipeServer::~CNamedPipeServer(void) {
    this->shutdown();
}

acre::Result CNamedPipeServer::initialize() {
    return acre::Result::ok; // the pipes are open before the plugin runs
}

static void closePipe(const HANDLE handle) {
    if (handle != INVALID_HANDLE_VALUE) {
        tbd_close(toConnection(handle));
    }
}

acre::Result CNamedPipeServer::shutdown(void) {
    this->setConnectedWrite(false);
    this->setConnectedRead(false);
    closePipe(this->m_PipeHandleWrite);
    closePipe(this->m_PipeHandleRead);
    this->setPipeHandleWrite(INVALID_HANDLE_VALUE);
    this->setPipeHandleRead(INVALID_HANDLE_VALUE);
    return acre::Result::ok;
}

// What there is to send
acre::Result CNamedPipeServer::sendLoop() {
    if (this->getConnectedWrite() && ((clock() - lastWrite) / CLOCKS_PER_SEC > (PIPE_TIMEOUT / 1000))) {
        LOG("No send message for %d seconds, disconnecting", (PIPE_TIMEOUT / 1000));
        closePipe(this->m_PipeHandleWrite);
        this->setPipeHandleWrite(INVALID_HANDLE_VALUE);
        this->setConnectedWrite(false);
    }

    IMessage *msg = nullptr;
    while (this->getConnectedWrite() && this->m_sendQueue.try_pop(msg)) {
        const uint32_t size = static_cast<uint32_t>(strlen((char *)msg->getData())) + 1;
        if (size > 3) {
            // With the zero at its end: the game reads up to there
            const int32_t result = tbd_send(toConnection(this->m_PipeHandleWrite), msg->getData(), size);
            if (result != TBD_OK) {
                LOG("Sending failed, [%d]", result);
            }
            lastWrite = clock();
            messagesWritten++;
        }
        delete msg;
    }
    return acre::Result::ok;
}

// The end of the game's connection, when it has gone or has said nothing for too long
acre::Result CNamedPipeServer::readLoop() {
    if (this->getConnectedRead() && (this->m_PipeHandleRead != INVALID_HANDLE_VALUE)) {
        if ((clock() - lastRead) / CLOCKS_PER_SEC <= (PIPE_TIMEOUT / 1000)) {
            //Run channel switch to server channel
            if (CEngine::getInstance()->getClient()->shouldSwitchTS3Channel()) {
                CEngine::getInstance()->getClient()->moveToServerTS3Channel();
            }
            return acre::Result::ok;
        }
        LOG("No read message for %d seconds, disconnecting", (PIPE_TIMEOUT / 1000));
    }

    // Kill the write pipe along with ourselves, because we master shutdown/startup
    this->shutdown();

    //Run channel switch to original channel
    CEngine::getInstance()->getClient()->moveToPreviousTS3Channel();
    CEngine::getInstance()->getSoundEngine()->onClientGameDisconnected();
    LOG("Client disconnected");
    CEngine::getInstance()->getClient()->unMuteAll();
    static_cast<CTBDClient *>(CEngine::getInstance()->getClient())->releaseMicrophone();
    static_cast<CPeerServer *>(CEngine::getInstance()->getExternalServer())->onGameDisconnected();

    // Clear the send queue since client disconnected
    IMessage *msg = nullptr;
    while (this->m_sendQueue.try_pop(msg)) {
        delete msg;
    }

    // send an event that we have disconnected
    if (CEngine::getInstance()->getExternalServer()->getConnected()) {
        CEngine::getInstance()->getExternalServer()->sendMessage(
            CTextMessage::formatNewMessage("ext_reset",
                "%d,",
                CEngine::getInstance()->getSelf()->getId()
            )
        );
    }
    CEngine::getInstance()->getSelf()->setSpeaking(false);
    return acre::Result::ok;
}

acre::Result CNamedPipeServer::sendMessage(IMessage *message) {
    if (message) {
        TRACE("sending [%s]", message->getData());
        this->m_sendQueue.push(message);
        if (!this->getConnectedWrite() && (this->m_sendQueue.unsafe_size() > MAX_QUEUE)) {
            IMessage *oldest = nullptr;
            this->m_sendQueue.try_pop(oldest);
            delete oldest;
        }
        return acre::Result::ok;
    } else {
        return acre::Result::error;
    }
}

acre::Result CNamedPipeServer::checkServer(void) {
    return acre::Result::ok;
}

//
// TBDSpeak's events
//

bool acre::NamedPipes::opened(const uint32_t connection, const std::string &listener) {
    CNamedPipeServer *const server = getServer();
    const bool write = listener == "from-ts";
    if (((write ? server->getPipeHandleWrite() : server->getPipeHandleRead()) != INVALID_HANDLE_VALUE)) {
        // There is one of each: a second game is told so by the pipe being closed
        LOG("A second game has connected, and was sent away");
        tbd_close(connection);
        return false;
    }

    if (write) {
        LOG("Client write connected");
        server->setPipeHandleWrite(toHandle(connection));
        CEngine::getInstance()->getSoundEngine()->onClientGameConnected();
        lastWrite = clock();
        server->setConnectedWrite(true);
        server->sendLoop();
    } else {
        LOG("Client read connected");
        server->setPipeHandleRead(toHandle(connection));
        CEngine::getInstance()->getClient()->updateShouldSwitchTS3Channel(false);
        CEngine::getInstance()->getClient()->unMuteAll();
        CEngine::getInstance()->getSoundEngine()->onClientGameConnected();
        lastRead = clock();
        server->setConnectedRead(true);
        static_cast<CPeerServer *>(CEngine::getInstance()->getExternalServer())->onGameConnected();
        server->sendLoop();
    }
    return true;
}

void acre::NamedPipes::closed(const uint32_t connection) {
    CNamedPipeServer *const server = getServer();
    if (server->getPipeHandleRead() == toHandle(connection)) {
        server->setPipeHandleRead(INVALID_HANDLE_VALUE);
        server->readLoop();
    } else if (server->getPipeHandleWrite() == toHandle(connection)) {
        server->setPipeHandleWrite(INVALID_HANDLE_VALUE);
        server->setConnectedWrite(false);
    }
}

void acre::NamedPipes::received(const uint32_t connection, const unsigned char *const data, const uint32_t length) {
    CNamedPipeServer *const server = getServer();
    if (server->getPipeHandleRead() != toHandle(connection)) {
        return;
    }

    std::string text((const char *)data, length);
    CTextMessage *const msg = new CTextMessage(&text[0], text.length());
    const std::string procedure = (msg->getProcedureName() != nullptr) ? msg->getProcedureName() : "";
    if (procedure.empty()) {
        delete msg;
        return;
    }
    lastRead = clock();
    messagesRead++;

    // Without a server the player has no id. The game asks every three seconds.
    if ((procedure == "getClientID") && !static_cast<CTBDClient *>(CEngine::getInstance()->getClient())->isOnline()) {
        delete msg;
        return;
    }

    const std::string sound = (procedure == "playLoadedSound") ? text : "";
    CEngine::getInstance()->getRpcEngine()->runProcedure(server, msg);
    CEngine::getInstance()->getRpcEngine()->exWorkerStep();
    if (!sound.empty()) {
        acre::Sounds::play(sound);
    }
    server->sendLoop();
}

void acre::NamedPipes::tick() {
    CNamedPipeServer *const server = getServer();
    if (server->getConnectedRead()) {
        server->readLoop();
    }
    server->sendLoop();
}

uint64_t acre::NamedPipes::countRead() { return messagesRead; }
uint64_t acre::NamedPipes::countWritten() { return messagesWritten; }
