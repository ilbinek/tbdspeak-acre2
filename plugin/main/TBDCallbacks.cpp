/*
 * TBDSpeak calls this for everything that happens: the sibling of ACRE2TS's
 * TsCallbacks. There are no threads; whatever ACRE2 waits for in one is a timer.
 */

#include "compat.h"

#include "AcreSettings.h"
#include "Engine.h"
#include "Interface.h"
#include "Log.h"
#include "NamedPipes.h"
#include "PeerServer.h"
#include "Sounds.h"
#include "TBDClient.h"
#include "VoicePlan.h"

#define TBD_PLUGIN_IMPLEMENTATION
#include "tbd_plugin.h"

// The names of the pipes are in plugin.json; these are for the log
#define FROM_PIPENAME "acre_comm_pipe_fromTS"
#define TO_PIPENAME   "acre_comm_pipe_toTS"

#define TIMER_TICK   1
#define TIMER_SECOND 2

#define SETTINGS_KEY "acre2.ini"

static CTBDClient *client;
static CPeerServer *peers;
static CVoicePlan plan;
static CInterface interface(plan);
static std::string savedSettings;

static std::string toString(const tbd_json value) {
    static char text[4096];
    tbd_json_string(value, text, sizeof(text));
    return text;
}

template<typename message_t>
static bool isStartOf(const char *const name, const message_t &message) {
    const size_t length = strlen(name);
    return (message.n > length) && (memcmp(message.p, name, length) == 0);
}

static std::string &settingsFile() {
    return acre::MemoryFiles::all()[client->getConfigFilePath() + "\\acre2.ini"];
}

static void loadSettings() {
    const int32_t size = tbd_store_get(SETTINGS_KEY, nullptr, 0);
    if (size > 0) {
        savedSettings.resize(static_cast<size_t>(size));
        tbd_store_get(SETTINGS_KEY, &savedSettings[0], static_cast<uint32_t>(size));
        settingsFile() = savedSettings;
    }
}

static void saveSettings() {
    if (settingsFile() != savedSettings) {
        savedSettings = settingsFile();
        tbd_store_set(SETTINGS_KEY, savedSettings.data(), static_cast<uint32_t>(savedSettings.size()));
    }
}

static void start(const std::string &language) {
    client = new CTBDClient();
    peers = new CPeerServer();
    loadSettings();
    CEngine::getInstance()->initialize(client, peers, FROM_PIPENAME, TO_PIPENAME);
    client->start(0);
    interface.onLanguage(language);
    tbd_timer_set(TIMER_TICK, 20);
    tbd_timer_set(TIMER_SECOND, 1000);
}

void tbd_on_event(const tbd_event *event) {
    if (event->kind == TBD_START) {
        start(toString(event->start.lang));
        return;
    } else if (client == nullptr) {
        return;
    }

    switch (event->kind) {
        case TBD_STOP:
            plan.release();
            client->stop();
            saveSettings();
            return;

        case TBD_TIMER:
            if (event->timer.id == TIMER_SECOND) {
                peers->repair();
                acre::NamedPipes::tick();
                interface.update();
                saveSettings();
            } else {
                acre::Sounds::move();
            }
            break;

        case TBD_NET_OPEN:
            acre::NamedPipes::opened(event->net.conn, std::string(event->net.name.p, event->net.name.n));
            plan.setChanged();
            interface.update();
            break;

        case TBD_NET_MESSAGE:
            interface.onMessage("> ", event->message.p, event->message.n);
            acre::NamedPipes::received(event->message.conn, event->message.p, event->message.n);
            if (isStartOf("getClientID:", event->message)) {
                client->onGameIdentified();
            }
            plan.setChanged();
            break;

        case TBD_NET_CLOSED:
            acre::NamedPipes::closed(event->net.conn);
            plan.setChanged();
            interface.update();
            break;

        case TBD_LISTEN:
            interface.onListener(toString(event->listen.name), event->listen.waiting != 0, toString(event->listen.error), toString(event->listen.help));
            break;

        case TBD_SERVER: {
            const acre::id_t before = client->getSelfId();
            client->onServer(event->server);
            CEngine::getInstance()->getSelf()->setId(client->getSelfId());
            if (client->getSelfId() != before) {
                peers->clear();
                // A mission is running already: to its channel
                if (client->isOnline() && CEngine::getInstance()->getGameServer()->getConnected() && !client->getTs3ChannelDetails().empty()) {
                    client->updateShouldSwitchTS3Channel(true);
                }
            }
            interface.setPeopleChanged();
            interface.update();
            break;
        }

        case TBD_PEOPLE:
            client->onPeople(event->people);
            plan.setChanged();
            interface.setPeopleChanged();
            break;

        case TBD_PEER:
            peers->onState(event->peer.id, event->peer.running != 0, std::string((const char *)event->peer.p, event->peer.n));
            acre::NamedPipes::tick();
            plan.setChanged();
            break;

        case TBD_PEER_EVENT:
            interface.onMessage("* ", event->peer.p, event->peer.n);
            peers->onEvent(event->peer.id, std::string((const char *)event->peer.p, event->peer.n));
            acre::NamedPipes::tick();
            plan.setChanged();
            break;

        case TBD_MICROPHONE:
            client->onMicrophone(event->mic.push_to_talk != 0, event->mic.key != 0, event->mic.sending != 0);
            acre::NamedPipes::tick();
            break;

        case TBD_SHOWN:
            interface.onShown(event->shown.surface, event->shown.on != 0);
            break;

        case TBD_LANGUAGE:
            interface.onLanguage(std::string(event->text.p, event->text.n));
            break;

        default:
            break;
    }
    if (peers->deliverOwn()) {
        acre::NamedPipes::tick();
    }
    plan.update();
}
