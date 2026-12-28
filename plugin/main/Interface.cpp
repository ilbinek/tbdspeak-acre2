#include "Interface.h"

#include "AcreSettings.h"
#include "Engine.h"
#include "NamedPipes.h"
#include "PeerServer.h"
#include "TBDClient.h"
#include "VoicePlan.h"

#include <vector>

#define MESSAGES 60
#define MESSAGE_LENGTH 200
#define NAMES 3
#define GRACE (5 * 1000000000LL)

static inline CTBDClient *getClient() { return static_cast<CTBDClient *>(CEngine::getInstance()->getClient()); }
static inline CPeerServer *getPeers() { return static_cast<CPeerServer *>(CEngine::getInstance()->getExternalServer()); }
static inline bool isGameConnected() { return CEngine::getInstance()->getGameServer()->getConnected(); }

//
// Texts: English in the sources, the others in i18n/
//

void CInterface::onLanguage(const std::string &language) {
    m_texts.clear();
    const std::string name = "i18n/" + language + ".json";
    const int32_t size = tbd_file_get(name.c_str(), nullptr, 0);
    if (size > 0) {
        std::string file(static_cast<size_t>(size), '\0');
        tbd_file_get(name.c_str(), &file[0], static_cast<uint32_t>(size));
        tbd_json list = tbd_json_items({file.data(), static_cast<uint32_t>(file.size())}), english, translated;
        char key[512], value[1024];
        while (tbd_json_next_member(&list, &english, &translated)) {
            tbd_json_string(english, key, sizeof(key));
            tbd_json_string(translated, value, sizeof(value));
            m_texts[key] = value;
        }
    }
    m_status.clear();
    this->update();
}

std::string CInterface::text(const char *const english) const {
    const auto it = m_texts.find(english);
    return ((it != m_texts.end()) && !it->second.empty()) ? it->second : english;
}

// With {} for the value
std::string CInterface::text(const char *const english, const std::string &value) const {
    std::string out = this->text(english);
    const size_t position = out.find("{}");
    return (position != std::string::npos) ? out.replace(position, 2, value) : out;
}

//
// What there is to show
//

void CInterface::onListener(const std::string &name, const bool waiting, const std::string &error, const std::string &help) {
    if (error.empty()) {
        m_errors.erase(name);
    } else {
        m_errors[name] = error;
    }
    m_waiting = waiting;
    m_help = help;
    this->update();
}

void CInterface::onShown(const uint32_t surface, const bool on) {
    if (surface == TBD_UI_SETTINGS) {
        m_settingsShown = on;
    } else if (surface == TBD_UI_WINDOW) {
        m_windowShown = on;
    }
    this->update();
}

void CInterface::onMessage(const char *const direction, const unsigned char *const text, const uint32_t length) {
    if (!m_windowShown) {
        return;
    }
    m_messages.push_back(std::string(direction) + std::string((const char *)text, std::min<uint32_t>(length, MESSAGE_LENGTH)));
    if (m_messages.size() > MESSAGES) {
        m_messages.pop_front();
    }
}

void CInterface::setPeopleChanged() {
    m_peopleChanged = tbd_now();
}

void CInterface::update() {
    this->updateStatus();
    if (m_settingsShown) {
        this->updateSettings();
    }
    if (m_windowShown) {
        this->updateWindow();
    }
}

// Those in the channel without the plugin: nobody in the game hears them, nor they the game
std::string CInterface::listMissing(size_t &missing) const {
    std::string names;
    missing = 0;
    const uint64_t channel = getClient()->getChannel();
    for (const auto &person : getClient()->getPeople()) {
        if ((person.second.channel != channel) || (person.first == getClient()->getSelfId()) || (getPeers()->getVersions().count(person.first) != 0)) {
            continue;
        }
        if (++missing <= NAMES) {
            names += (missing > 1 ? ", " : "") + person.second.name;
        }
    }
    if (missing > NAMES) {
        names += " +" + std::to_string(missing - NAMES);
    }
    return names;
}

void CInterface::updateStatus() {
    std::string status, level;
    size_t missing = 0;
    const std::string names = this->listMissing(missing);
    if (!m_errors.empty()) {
        status = this->text("ACRE2: Arma cannot connect");
        level = "bad";
    } else if (!isGameConnected()) {
        status = this->text("ACRE2: waiting for Arma");
    } else if (m_plan.isBusy()) {
        status = this->text("ACRE2: something else controls the voices");
        level = "bad";
    } else if ((missing > 0) && (tbd_now() - m_peopleChanged > GRACE)) {
        status = this->text("ACRE2: without the plugin: {}", names);
        level = "warn";
    } else {
        status = this->text("ACRE2: connected to Arma");
        level = "ok";
    }
    if (status != m_status) {
        m_status = status;
        tbd_status(status.c_str(), level.empty() ? nullptr : level.c_str());
    }
}

static void addText(tbd_out &out, const char *const kind, const std::string &text) {
    tbd_node node = {};
    node.kind = kind;
    node.text = text.c_str();
    tbd_ui_add(&out, &node);
}

static void addValue(tbd_out &out, const std::string &label, const std::string &text) {
    tbd_node node = {};
    node.kind = "keyvalue";
    node.label = label.c_str();
    node.text = text.c_str();
    tbd_ui_add(&out, &node);
}

static void addBadge(tbd_out &out, const std::string &label, const std::string &text, const char *const level) {
    tbd_node node = {};
    node.kind = "badge";
    node.label = label.c_str();
    node.text = text.c_str();
    node.level = level;
    tbd_ui_add(&out, &node);
}

static std::string percent(const float value) {
    char text[32];
    snprintf(text, sizeof(text), "%.0f %%", value * 100.0f);
    return text;
}

void CInterface::updateSettings() {
    static tbd_out page;
    tbd_ui_begin(&page);

    if (!m_errors.empty()) {
        addBadge(page, "Arma 3", this->text("cannot connect"), "bad");
        for (const auto &error : m_errors) {
            addText(page, "text", error.second);
        }
    } else if (isGameConnected()) {
        addBadge(page, "Arma 3", this->text("connected"), "ok");
    } else {
        addBadge(page, "Arma 3", this->text("not connected"), nullptr);
        addText(page, "text", this->text("Arma connects by itself, in a multiplayer mission with the ACRE2 mod. Nothing has to be installed for it, and TeamSpeak is not needed."));
    }
    if (!m_help.empty() && (m_waiting || !m_errors.empty())) {
        addText(page, "text", m_help);
    }
    addValue(page, this->text("Version of ACRE2"), ACRE_VERSION);
    addText(page, "text", this->text("The mod compares it with its own and says so in the game if they differ."));

    addText(page, "heading", this->text("In your channel"));
    size_t missing = 0, different = 0;
    const std::string names = this->listMissing(missing);
    addValue(page, this->text("With the plugin"), std::to_string(getPeers()->getVersions().size()));
    if (missing > 0) {
        addBadge(page, this->text("Without the plugin"), names, "warn");
        addText(page, "text", this->text("Players hear nothing of them while they are in a mission."));
    }
    std::string others;
    for (const auto &version : getPeers()->getVersions()) {
        if ((version.second != ACRE_VERSION) && (++different <= NAMES)) {
            others += (different > 1 ? ", " : "") + getClient()->getName(version.first) + " (" + version.second + ")";
        }
    }
    if (different > 0) {
        addBadge(page, this->text("Another version"), others, "warn");
    }

    CAcreSettings *const settings = CAcreSettings::getInstance();
    const auto yes = [this](const bool value) { return this->text(value ? "yes" : "no"); };
    addText(page, "heading", this->text("Set in the game"));
    addText(page, "text", this->text("In Arma: Options, Addon options, ACRE2."));
    addValue(page, this->text("Volume"), percent(settings->getGlobalVolume()));
    addValue(page, this->text("Volume of voices before effects"), percent(settings->getPremixGlobalVolume()));
    addValue(page, this->text("Radio noise"), yes(!settings->getDisableRadioNoise()));
    addValue(page, this->text("Change to the channel for the game"), yes(!settings->getDisableTS3ChannelSwitch()));
    tbd_ui_set(TBD_UI_SETTINGS, &page);
}

static const char *getTypeName(const acre::Speaking type) {
    switch (type) {
        case acre::Speaking::direct: return "direct";
        case acre::Speaking::radio: return "radio";
        case acre::Speaking::intercom: return "intercom";
        case acre::Speaking::spectate: return "spectator";
        case acre::Speaking::god: return "god";
        case acre::Speaking::zeus: return "zeus";
        default: return "silent";
    }
}

// For whoever looks for a mistake: ACRE2's own words, in English only
void CInterface::updateWindow() {
    static tbd_out page;
    CEngine *const engine = CEngine::getInstance();
    CTBDClient *const client = getClient();
    char text[256];
    tbd_ui_begin(&page);

    CSelf *const self = engine->getSelf();
    snprintf(text, sizeof(text), "%u in, %u out, SoundSystemOverride %s", static_cast<uint32_t>(acre::NamedPipes::countRead()),
        static_cast<uint32_t>(acre::NamedPipes::countWritten()), engine->getSoundSystemOverride() ? "on" : "off");
    addValue(page, "Arma", std::string(isGameConnected() ? "connected, " : "not connected, ") + text);
    snprintf(text, sizeof(text), "id %u, netId %.40s, %s%s", self->getId(), self->getNetId().c_str(), self->getSpeaking() ? "speaking " : "silent",
        self->getSpeaking() ? getTypeName(self->getSpeakingType()) : "");
    addValue(page, "Self", text);
    snprintf(text, sizeof(text), "%.1f %.1f %.1f, head %.2f %.2f %.2f, curve model %d", self->getWorldPosition().x, self->getWorldPosition().y, self->getWorldPosition().z,
        self->getHeadVector().x, self->getHeadVector().y, self->getHeadVector().z, static_cast<int>(engine->getSoundEngine()->getCurveModel()));
    addValue(page, "Listener", text);
    snprintf(text, sizeof(text), "%s, %s, talking %d, on radio %d, direct first %d, keys: own %d radio %d intercom %d god %d zeus %d", client->getVAD() ? "voice activation" : "push to talk",
        client->getInputEnabled() ? "enabled" : "disabled", client->getTalking(), client->getOnRadio(), client->getDirectFirst(), client->getMainPTTDown(), client->getRadioPTTDown(),
        client->getIntercomPTTDown(), client->getGodPTTDown(), client->getZeusPTTDown());
    addValue(page, "Microphone", text);
    snprintf(text, sizeof(text), "%u people, %u muted, %u speaking, %u voices", static_cast<uint32_t>(client->getPeople().size()), static_cast<uint32_t>(client->getMutedCount()),
        static_cast<uint32_t>(engine->speakingList.size()), m_plan.getVoiceCount());
    addValue(page, "Channel", text);

    std::vector<std::string> texts;
    uint32_t rows = 0;
    static const char *const columns[] = {"Speaker", "Type", "Radio", "Channel", "Volume", "Quality", "Position"};
    const uint32_t columnCount = sizeof(columns) / sizeof(columns[0]);
    for (const auto &speaker : engine->speakingList) {
        for (size_t i = 0; (i < speaker.second->channels.size()) && (rows < 100); ++i) {
            CSoundChannelMono *const channel = speaker.second->channels[i];
            if ((channel == nullptr) || (channel->getEffectInsert(7) == nullptr)) {
                continue;
            }
            CSoundMonoEffect *const radio = channel->getEffectInsert(2);
            CSoundMixdownEffect *const position = channel->getMixdownEffectInsert(0);
            texts.push_back(client->getName(speaker.first) + (client->isMuted(speaker.first) ? " (muted)" : ""));
            texts.push_back(getTypeName(speaker.second->getSpeakingType()));
            texts.push_back(speaker.second->getCurrentRadioId());
            texts.push_back(std::to_string(i));
            snprintf(text, sizeof(text), "%.3f", channel->getEffectInsert(7)->getParam("volume"));
            texts.push_back(text);
            snprintf(text, sizeof(text), "%.3f", (radio != nullptr) ? radio->getParam("signalQuality") : 0.0f);
            texts.push_back((radio != nullptr) ? text : "");
            if (position != nullptr) {
                snprintf(text, sizeof(text), "%s%.1f %.1f %.1f", (position->getParam("isWorld") != 0.0f) ? "" : "at the ear ", position->getParam("speakerPosX"), position->getParam("speakerPosY"),
                    position->getParam("speakerPosZ"));
            }
            texts.push_back((position != nullptr) ? text : "");
            rows++;
        }
    }
    std::vector<tbd_cell> cells(texts.size());
    for (size_t i = 0; i < texts.size(); ++i) {
        cells[i].text = texts[i].c_str();
    }
    tbd_node table = {};
    table.kind = "table";
    table.text = "Nobody is speaking.";
    table.columns = columns;
    table.column_count = columnCount;
    table.cells = cells.data();
    table.row_count = rows;
    tbd_ui_add(&page, &table);

    std::string messages;
    for (auto it = m_messages.rbegin(); it != m_messages.rend(); ++it) {
        messages += *it + "\n";
    }
    tbd_node log = {};
    log.kind = "text";
    log.mono = 1;
    log.text = messages.c_str();
    if (!messages.empty()) {
        tbd_ui_add(&page, &log);
    }
    tbd_ui_set(TBD_UI_WINDOW, &page);
}
