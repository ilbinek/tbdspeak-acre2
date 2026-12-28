/*
 * ACRE2 as it runs in TeamSpeak, for comparison: ACRE2Core, ACRE2Shared and ACRE2TS as
 * they are, with a TeamSpeak that is a table of functions, and a game that is the
 * extension of ACRE2Arma. It carries out a script (see scenarios.mjs) and writes down
 * what comes of it; plugin.mjs does the same with main.wasm and audio.wasm.
 *
 * reference.exe <script> <voice, 48 kHz s16 mono> <output folder>
 *
 * native.py builds it, with names of their own for the pipes, so that it never meets a
 * TeamSpeak or an Arma that is running.
 */

#define NOMINMAX
#include "compat.h"

#include "TsFunctions.h"

#include "AcreSettings.h"
#include "CommandServer.h"
#include "Engine.h"
#include "Log.h"
#include "TS3Client.h"

#include <x3daudio.h>

#include <chrono>
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

extern TS3Functions ts3Functions;

extern "C" {
    void __stdcall RVExtension(char *output, int outputSize, const char *function);
    void __stdcall RVExtensionVersion(char *output, int outputSize);
}
void ts3plugin_onPluginCommandEvent_v23(uint64, const char *, const char *, anyID, const char *, const char *);

struct Channel {
    uint64 parent;
    std::string name;
};
struct Person {
    uint64 channel;
    std::string name;
    bool talking;
};

static std::recursive_mutex lock;
static std::map<uint64, Channel> channels;
static std::map<anyID, Person> people;
static std::set<anyID> muted;
static anyID self;
static std::vector<std::string> ownCommands; // sent, and not yet back
static bool vad;
static bool key;
static bool voice;
static bool inputMuted;
static bool inputActive;
static bool talking;
static std::string configFolder;
static std::map<size_t, std::string> selfVariables;

static FILE *output;
static int line;
static std::deque<std::string> fromPlugin;

static void write(const std::string &text) {
    std::lock_guard<std::recursive_mutex> guard(lock);
    fromPlugin.push_back(text);
}

static char *copy(const std::string &text) {
    return _strdup(text.c_str());
}

//
// TeamSpeak
//

static void fillFunctions() {
    TS3Functions f = {};
    f.getCurrentServerConnectionHandlerID = []() -> uint64 { return 1; };
    f.freeMemory = [](void *p) -> unsigned int { free(p); return ERROR_ok; };
    f.getErrorMessage = [](unsigned int, char **e) -> unsigned int { *e = copy("error"); return ERROR_ok; };
    f.flushClientSelfUpdates = [](uint64, const char *) -> unsigned int { return ERROR_ok; };
    f.requestChannelSubscribeAll = [](uint64, const char *) -> unsigned int { return ERROR_ok; };
    f.printMessageToCurrentTab = [](const char *) {};
    f.getConnectionStatus = [](uint64, int *status) -> unsigned int { *status = STATUS_CONNECTION_ESTABLISHED; return ERROR_ok; };
    f.getServerConnectionHandlerList = [](uint64 **list) -> unsigned int { *list = (uint64 *)calloc(2, sizeof(uint64)); (*list)[0] = 1; return ERROR_ok; };
    f.getConfigPath = [](char *path, size_t size) { strcpy_s(path, size, configFolder.c_str()); };
    f.getClientID = [](uint64, anyID *id) -> unsigned int { *id = self; return ERROR_ok; };
    f.getChannelOfClient = [](uint64, anyID id, uint64 *channel) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *channel = people[id].channel;
        return ERROR_ok;
    };
    f.getChannelList = [](uint64, uint64 **list) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *list = (uint64 *)calloc(channels.size() + 1, sizeof(uint64));
        size_t i = 0;
        for (const auto &c : channels) (*list)[i++] = c.first;
        return ERROR_ok;
    };
    f.getChannelVariableAsString = [](uint64, uint64 id, size_t flag, char **value) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *value = copy(flag == CHANNEL_NAME ? channels[id].name : std::to_string(id));
        return ERROR_ok;
    };
    f.getChannelClientList = [](uint64, uint64 channel, anyID **list) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *list = (anyID *)calloc(people.size() + 1, sizeof(anyID));
        size_t i = 0;
        for (const auto &p : people) if (p.second.channel == channel) (*list)[i++] = p.first;
        return ERROR_ok;
    };
    f.getClientList = [](uint64, anyID **list) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *list = (anyID *)calloc(people.size() + 1, sizeof(anyID));
        size_t i = 0;
        for (const auto &p : people) (*list)[i++] = p.first;
        return ERROR_ok;
    };
    f.getServerVariableAsString = [](uint64, size_t flag, char **value) -> unsigned int {
        *value = copy(flag == VIRTUALSERVER_NAME ? "Test server" : "fingerprint");
        return ERROR_ok;
    };
    f.getClientVariableAsInt = [](uint64, anyID, size_t, int *value) -> unsigned int { *value = 0; return ERROR_ok; };
    f.getClientVariableAsString = [](uint64, anyID, size_t flag, char **value) -> unsigned int { *value = copy(selfVariables[flag]); return ERROR_ok; };
    f.setClientSelfVariableAsString = [](uint64, size_t flag, const char *value) -> unsigned int { selfVariables[flag] = value; return ERROR_ok; };
    f.getClientSelfVariableAsInt = [](uint64, size_t flag, int *value) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        *value = (flag == CLIENT_INPUT_MUTED) ? (inputMuted ? MUTEINPUT_MUTED : MUTEINPUT_NONE) : (flag == CLIENT_INPUT_DEACTIVATED) ? (inputActive ? INPUT_ACTIVE : INPUT_DEACTIVATED) : 0;
        return ERROR_ok;
    };
    f.setClientSelfVariableAsInt = [](uint64, size_t flag, int value) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        if (flag == CLIENT_INPUT_MUTED) inputMuted = value == MUTEINPUT_MUTED;
        if (flag == CLIENT_INPUT_DEACTIVATED) inputActive = value == INPUT_ACTIVE;
        return ERROR_ok;
    };
    f.getPreProcessorConfigValue = [](uint64, const char *, char **value) -> unsigned int { *value = copy(vad ? "true" : "false"); return ERROR_ok; };
    f.requestMuteClients = [](uint64, const anyID *ids, const char *) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        for (; *ids; ++ids) if (people.count(*ids)) muted.insert(*ids);
        return ERROR_ok;
    };
    f.requestUnmuteClients = [](uint64, const anyID *ids, const char *) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        for (; *ids; ++ids) muted.erase(*ids);
        return ERROR_ok;
    };
    f.requestClientMove = [](uint64, anyID id, uint64 channel, const char *password, const char *) -> unsigned int {
        std::lock_guard<std::recursive_mutex> guard(lock);
        people[id].channel = channel;
        write("move " + std::to_string(channel) + " " + password);
        return ERROR_ok;
    };
    f.sendPluginCommand = [](uint64, const char *, const char *command, int, const anyID *, const char *) {
        write(std::string("peers ") + command);
        std::lock_guard<std::recursive_mutex> guard(lock);
        ownCommands.push_back(command);
    };
    ts3plugin_setFunctionPointers(f);
}

//
// The game
//

static std::string readGame() {
    char text[10240] = {}; // as large as Arma's
    RVExtension(text, sizeof(text), "3");
    return text;
}

static bool gameOpen;

// Until everything that has been asked for is done: what was asked last is answered last
static void waitForAnswers(const int times) {
    if (!gameOpen) {
        Sleep(20);
        return;
    }
    for (int i = 0; i < times; ++i) {
        char text[64] = {};
        RVExtension(text, sizeof(text), "2ping:");
        for (int wait = 0;; ++wait) {
            const std::string message = readGame();
            if (message.rfind("pong:", 0) == 0) {
                break;
            } else if (message.empty() || message[0] == '_') {
                if (wait > 20000) {
                    fprintf(stderr, "line %d: no answer (%s)\n", line, message.c_str());
                    exit(3);
                }
                Sleep(0);
            } else {
                write("game " + message);
            }
        }
    }
}

// A channel's plugin commands go to everybody in it, and that is whoever has sent them too
static void settle(const int times = 1) {
    waitForAnswers(times);
    std::vector<std::string> commands;
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        commands.swap(ownCommands);
    }
    for (const std::string &command : commands) {
        ts3plugin_onPluginCommandEvent_v23(1, "acre2_win64", command.c_str(), self, "", "");
    }
    if (!commands.empty()) {
        waitForAnswers(1);
    }
}

// The microphone, and what TeamSpeak tells its plugins of it
static void updateMicrophone() {
    for (int i = 0; i < 10; ++i) {
        bool sending;
        {
            std::lock_guard<std::recursive_mutex> guard(lock);
            sending = !inputMuted && (vad ? voice : inputActive);
            if (sending == talking) {
                return;
            }
            talking = sending;
        }
        write(std::string("talking ") + (sending ? "1" : "0"));
        ts3plugin_onTalkStatusChangeEvent(1, sending ? STATUS_TALKING : STATUS_NOT_TALKING, 0, self);
        settle();
    }
}

//
// The sound card
//

static std::vector<short> speech;
static size_t frameNumber;
static FILE *sound;

static void play(const int frames) {
    const unsigned int speakers[2] = {SPEAKER_FRONT_LEFT, SPEAKER_FRONT_RIGHT};
    for (int f = 0; f < frames; ++f, ++frameNumber) {
        std::vector<int> mix(960, 0);
        std::vector<anyID> heard;
        {
            std::lock_guard<std::recursive_mutex> guard(lock);
            for (const auto &p : people) {
                if ((p.first != self) && p.second.talking && !muted.count(p.first) && (p.second.channel == people[self].channel)) {
                    heard.push_back(p.first);
                }
            }
        }
        for (const anyID id : heard) {
            short samples[960];
            for (int i = 0; i < 960; ++i) {
                samples[i] = speech[(frameNumber * 960 + i + id * 4801) % speech.size()];
            }
            ts3plugin_onEditPlaybackVoiceDataEvent(1, id, samples, 960, 1);
            for (int i = 0; i < 960; ++i) {
                mix[i] += samples[i];
            }
        }
        for (int block = 0; block < 960; block += 480) {
            short stereo[960];
            for (int i = 0; i < 960; ++i) {
                stereo[i] = static_cast<short>(std::min(32767, std::max(-32768, mix[block + i / 2])));
            }
            unsigned int mask = 0;
            ts3plugin_onEditMixedPlaybackVoiceDataEvent(1, stereo, 480, 2, speakers, &mask);
            fwrite(stereo, sizeof(short), 960, sound);
        }
    }
}

static void flush() {
    std::lock_guard<std::recursive_mutex> guard(lock);
    for (const std::string &text : fromPlugin) {
        fprintf(output, "%d %s\n", line, text.c_str());
    }
    fromPlugin.clear();
    fflush(output);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        return 2;
    }
    const std::string folder = argv[3];
    std::ifstream script(argv[1], std::ios::binary);
    std::ifstream wave(argv[2], std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(wave)), std::istreambuf_iterator<char>());
    speech.resize(bytes.size() / 2);
    memcpy(speech.data(), bytes.data(), speech.size() * 2);
    output = fopen((folder + "\\reference.txt").c_str(), "wb");
    sound = fopen((folder + "\\reference.raw").c_str(), "wb");
    if (!script.is_open() || speech.empty() || !output || !sound) {
        return 2;
    }

    configFolder = folder;
    _putenv_s("TMP", folder.c_str());
    _putenv_s("TEMP", folder.c_str());
    g_Log = new Log((folder + "\\reference.log").c_str());
    fillFunctions();
    ts3plugin_registerPluginID("acre2_test");
    timeBeginPeriod(1);

    std::string text;
    bool started = false;
    while (std::getline(script, text)) {
        ++line;
        if (text.empty() || text[0] == '#') {
            continue;
        }
        const size_t space = text.find(' ');
        const std::string command = text.substr(0, space);
        const std::string rest = (space == std::string::npos) ? "" : text.substr(space + 1);
        std::istringstream words(rest);
        if (command == "channel") {
            uint64 id, parent;
            int heading;
            std::string name;
            words >> id >> parent >> heading;
            std::getline(words, name);
            {
                std::lock_guard<std::recursive_mutex> guard(lock);
                channels[id] = {parent, name.substr(1)};
            }
            if (started) {
                ts3plugin_onUpdateChannelEditedEvent(1, id, 0, "", "");
                settle(3);
            }
        } else if (command == "person") {
            int id;
            uint64 channel;
            std::string name;
            words >> id >> channel;
            std::getline(words, name);
            uint64 before;
            {
                std::lock_guard<std::recursive_mutex> guard(lock);
                before = people[static_cast<anyID>(id)].channel;
                people[static_cast<anyID>(id)].channel = channel;
                people[static_cast<anyID>(id)].name = name.substr(1);
            }
            if (started) {
                ts3plugin_onClientMoveEvent(1, static_cast<anyID>(id), before, channel, 0, "");
            }
        } else if (command == "left") {
            std::lock_guard<std::recursive_mutex> guard(lock);
            people.erase(static_cast<anyID>(atoi(rest.c_str())));
        } else if (command == "self") {
            self = static_cast<anyID>(atoi(rest.c_str()));
        } else if (command == "mode") {
            vad = rest == "vad";
        } else if (command == "start") {
            started = true;
            ts3plugin_init();
            Sleep(50);
        } else if (command == "key") {
            key = rest == "1";
            if (!vad) {
                inputActive = key; // the same switch as microphoneOpen()
            }
            updateMicrophone();
        } else if (command == "voice") {
            voice = rest == "1";
            updateMicrophone();
        } else if (command == "open") {
            char answer[256] = {};
            RVExtension(answer, sizeof(answer), "0ts");
            for (int i = 0; (i < 500) && !CEngine::getInstance()->getGameServer()->getConnected(); ++i) {
                Sleep(1);
            }
            gameOpen = answer[0] == '1';
            write(std::string("opened ") + answer);
            settle(2);
        } else if (command == "close") {
            char answer[256] = {};
            gameOpen = false;
            RVExtension(answer, sizeof(answer), "4");
            Sleep(6500); // it is noticed after five seconds
        } else if (command == "rpc") {
            char answer[256] = {};
            RVExtension(answer, sizeof(answer), ("2" + rest).c_str());
            settle(rest.rfind("setTs3", 0) == 0 ? 3 : 1);
            updateMicrophone();
        } else if (command == "peer") {
            int from;
            words >> from;
            std::string message;
            std::getline(words, message);
            ts3plugin_onPluginCommandEvent_v23(1, "acre2_win64", message.substr(1).c_str(), static_cast<anyID>(from), "", "");
            settle();
        } else if (command == "talk") {
            int id, on;
            words >> id >> on;
            std::lock_guard<std::recursive_mutex> guard(lock);
            people[static_cast<anyID>(id)].talking = on != 0;
        } else if (command == "audio") {
            write("audio " + std::to_string(frameNumber) + " " + rest);
            play(atoi(rest.c_str()));
        } else {
            fprintf(stderr, "line %d: what is %s?\n", line, command.c_str());
            return 2;
        }
        flush();
    }
    fclose(output);
    fclose(sound);
    ExitProcess(0); // its threads wait for a game
}
