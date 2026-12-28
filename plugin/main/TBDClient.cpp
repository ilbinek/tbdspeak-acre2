#include "TBDClient.h"

#include "AcreSettings.h"
#include "Engine.h"
#include "Log.h"
#include "Types.h"

#include <algorithm>
#include <numeric>
#include <sstream>

// Arma writes numbers with six digits: 1234567 would come back as 1.23457e+006
#define LARGEST_ID 999999

CTBDClient::CTBDClient() :
    m_InputActive(false),
    m_InputEnabled(true),
    m_OnRadio(false),
    m_Talking(false),
    m_RadioPTTDown(false),
    m_IntercomPTTDown(false),
    m_GodPTTDown(false),
    m_ZeusPTTDown(false),
    m_MainPTTDown(false),
    m_DirectFirst(false),
    m_PreviousTSChannel(INVALID_TBD_CHANNEL),
    m_ShouldSwitchTS3Channel(false),
    m_state(acre::State::stopped),
    m_vad(false),
    m_online(false),
    m_connection(0),
    m_selfId(0) {
}

acre::Result CTBDClient::initialize(void) {
    setPreviousTSChannel(INVALID_TBD_CHANNEL);
    return acre::Result::ok;
}

//
// Who is heard
//

acre::Result CTBDClient::setMuted(const acre::id_t id_, const bool muted_) {
    TRACE("MUTE: %d, %d", id_, muted_);
    if (!muted_) {
        m_muted.erase(id_);
    } else if (m_people.count(id_) != 0) {
        m_muted.insert(id_);
    }
    return acre::Result::ok;
}

acre::Result CTBDClient::setMuted(std::list<acre::id_t>, const bool) {
    return acre::Result::ok;
}

acre::Result CTBDClient::getMuted(const acre::id_t) {
    return acre::Result::ok;
}

acre::Result CTBDClient::unMuteAll(void) {
    m_muted.clear();
    return acre::Result::ok;
}

//
// Start and stop
//

acre::Result CTBDClient::start(const acre::id_t id_) {
    CEngine::getInstance()->start(id_);
    this->setInputActive(false);
    this->setDirectFirst(false);
    this->setRadioPTTDown(false);
    this->setIntercomPTTDown(false);
    this->setGodPTTDown(false);
    this->setZeusPTTDown(false);
    this->setOnRadio(false);
    this->setState(acre::State::running);
    return acre::Result::ok;
}

acre::Result CTBDClient::stop() {
    this->setState(acre::State::stopping);
    CEngine::getInstance()->stop();
    this->setState(acre::State::stopped);
    return acre::Result::ok;
}

//
// The microphone
//

void CTBDClient::updateMicrophone() {
    tbd_mic_set(!this->getInputEnabled(), this->getInputActive());
}

acre::Result CTBDClient::enableMicrophone(const bool status_) {
    if (this->getInputEnabled() != status_) {
        this->setInputEnabled(status_);
        this->updateMicrophone();
    }
    return acre::Result::ok;
}

acre::Result CTBDClient::microphoneOpen(const bool status_) {
    if (this->getInputActive() != status_) {
        this->setInputActive(status_);
        this->updateMicrophone();
    }
    return acre::Result::ok;
}

void CTBDClient::releaseMicrophone() {
    this->setRadioPTTDown(false);
    this->setIntercomPTTDown(false);
    this->setGodPTTDown(false);
    this->setZeusPTTDown(false);
    this->setOnRadio(false);
    this->setDirectFirst(false);
    this->microphoneOpen(false);
    this->enableMicrophone(true);
}

void CTBDClient::onMicrophone(const bool pushToTalk_, const bool key_, const bool sending_) {
    m_vad = !pushToTalk_;
    this->setMainPTTDown(key_ && pushToTalk_);
    if (this->getTalking() != sending_) {
        this->onTalkStatusChange(sending_);
    }
}

//
// Speaking. These three are CTS3Client's and TsCallbacks_speaking.cpp's. One thing is different: the player's
// own key and microphoneOpen() are the same switch in TeamSpeak and two here. Whoever lets go of a radio's key
// while they hold their own goes on speaking directly, instead of being cut off.
//

acre::Result CTBDClient::localStartSpeaking(const acre::Speaking speakingType_) {
    this->localStartSpeaking(speakingType_, "");
    return acre::Result::ok;
}

acre::Result CTBDClient::localStartSpeaking(const acre::Speaking speakingType_, const std::string radioId_) {
    bool stopDirectSpeaking = false;

    /* Open or close the microphone. If the microphone is still active, stop direct speaking before
     * starting the new PTT method: radio/god speaking. In theory this would not be needed for intercom since
     * at the moment it is a direct speak with audio effect. However, it is planned to have intercoms converted
     * to components and unique IDs.
     */
    if ((speakingType_ == acre::Speaking::radio) || (speakingType_ == acre::Speaking::intercom) || (speakingType_ == acre::Speaking::god) || (speakingType_ == acre::Speaking::zeus)) {
        if (speakingType_ == acre::Speaking::radio) {
            this->setRadioPTTDown(true);
            this->setOnRadio(true);
        } else if (speakingType_ == acre::Speaking::intercom) {
            this->setIntercomPTTDown(true);
        } else if (speakingType_ == acre::Speaking::god) {
            this->setGodPTTDown(true);
            this->setOnRadio(true);
        } else if (speakingType_ == acre::Speaking::zeus) {
            this->setZeusPTTDown(true);
            this->setOnRadio(true);
        }

        if (!this->getVAD()) {
            if (!this->getDirectFirst()) {
                this->microphoneOpen(true);
            } else {
                stopDirectSpeaking = true;
            }
        } else if (this->getTalking()) {
            stopDirectSpeaking = true;
        }
    }

    if (stopDirectSpeaking) {
        CEngine::getInstance()->localStopSpeaking();
    }
    CEngine::getInstance()->localStartSpeaking(speakingType_, radioId_);
    return acre::Result::ok;
}

acre::Result CTBDClient::localStopSpeaking(const acre::Speaking speakingType_) {
    bool resendDirectSpeaking = false;
    switch (speakingType_) {
        case acre::Speaking::god:
            this->setGodPTTDown(false);
            break;
        case acre::Speaking::zeus:
            this->setZeusPTTDown(false);
            break;
        case acre::Speaking::radio:
            this->setRadioPTTDown(false);
            break;
        case acre::Speaking::intercom:
            this->setIntercomPTTDown(false);
            break;
        case acre::Speaking::unknown:
            this->setRadioPTTDown(false);
            this->setIntercomPTTDown(false);
            this->setGodPTTDown(false);
            this->setZeusPTTDown(false);
            break;
        default:
            break;
    }

    if (this->getOnRadio()) {
        if (!this->getVAD()) {
            if (((speakingType_ == acre::Speaking::radio) || (speakingType_ == acre::Speaking::god) || (speakingType_ == acre::Speaking::zeus)) && this->getDirectFirst()) {
                this->setOnRadio(false);
                resendDirectSpeaking = true;
            } else {
                if (!this->getGodPTTDown() && !this->getZeusPTTDown()) {
                    this->microphoneOpen(false);
                    if (this->getMainPTTDown() && this->getTalking()) {
                        this->setOnRadio(false);
                        this->setDirectFirst(true);
                        resendDirectSpeaking = true;
                    }
                } else {
                    resendDirectSpeaking = true;
                }
            }
        } else {
            this->setOnRadio(false);
            if (this->getTalking()) {
                resendDirectSpeaking = true;
            }
        }
    } else if (speakingType_ == acre::Speaking::intercom) {
        if (!this->getVAD()) {
            if (!this->getIntercomPTTDown()) {
                this->microphoneOpen(false);
                resendDirectSpeaking = this->getMainPTTDown() && this->getTalking();
            } else {
                resendDirectSpeaking = true;
            }
        } else if (this->getTalking()) {
            resendDirectSpeaking = true;
        }
    }

    CEngine::getInstance()->localStopSpeaking();
    if (resendDirectSpeaking) {
        CEngine::getInstance()->localStartSpeaking(acre::Speaking::direct);
    }

    return acre::Result::ok;
}

// Whoever talks when the game connects, with an open microphone perhaps for the whole evening: TeamSpeak's
// plugin waits for them to stop and begin again. Not before the game has said who they are in it.
void CTBDClient::onGameIdentified() {
    if (this->getTalking() && !CEngine::getInstance()->getSelf()->getSpeaking()) {
        this->onTalkStatusChange(true);
    }
}

void CTBDClient::onTalkStatusChange(const bool talking_) {
    this->setTalking(talking_);

    if (this->getState() != acre::State::running) {
        return;
    } else if (!CEngine::getInstance()->getGameServer()->getConnected()) {
        return;
    } else if (CEngine::getInstance()->getSoundSystemOverride()) {
        return;
    } else if (this->getOnRadio()) {
        if (!this->getVAD() && !talking_) {
            if (!this->getRadioPTTDown() && !this->getGodPTTDown() && !this->getZeusPTTDown()) {
                this->setOnRadio(false);
            } else {
                this->setDirectFirst(false);
                this->microphoneOpen(true);
            }
        }
        return;
    }

    if (talking_) {
        this->setDirectFirst(true);
        this->localStartSpeaking(acre::Speaking::direct);
    } else {
        this->setDirectFirst(false);
        this->localStopSpeaking(acre::Speaking::direct);
        this->setGodPTTDown(false);
        this->setZeusPTTDown(false);
    }
}

//
// Files: see MemoryFiles.h
//

std::string CTBDClient::getConfigFilePath(void) {
    return "config";
}

std::string CTBDClient::getTempFilePath(void) {
    return "temp";
}

acre::Result CTBDClient::playSound(std::string, acre::vec3_fp32_t, const float32_t, const int32_t) {
    // ACRE2 plays through CSoundPlayback, see Sounds.cpp
    return acre::Result::notImplemented;
}

//
// The server
//

void CTBDClient::onServer(const tbd_server &server_) {
    char text[TBD_NAME_SIZE];

    m_online = server_.connected != 0;
    if (!m_online || (m_connection != server_.connection)) {
        // People have other ids on the next connection
        m_people.clear();
        m_muted.clear();
        setPreviousTSChannel(INVALID_TBD_CHANNEL);
    }
    m_connection = server_.connection;
    m_selfId = m_online ? server_.self : 0;
    tbd_json_string(server_.name, text, sizeof(text));
    m_serverName = text;
    tbd_json_string(server_.fingerprint, text, sizeof(text));
    m_serverId = text;

    if (m_selfId > LARGEST_ID) {
        LOG("WARNING! The server has given out so many ids (%u) that Arma cannot write them in full: people will be mixed up until it is restarted.", m_selfId);
    }

    std::map<uint64_t, Channel> channels;
    tbd_json list = server_.channels;
    static tbd_channel channel;
    while (tbd_next_channel(&list, &channel)) {
        channels[channel.id] = {channel.parent, channel.name, channel.heading != 0};
    }
    // As ts3plugin_onUpdateChannelEditedEvent: one may have got the name the game asked for
    const bool edited = std::any_of(channels.begin(), channels.end(), [this](const std::pair<const uint64_t, Channel> &c) {
        const auto it = m_channels.find(c.first);
        return (it == m_channels.end()) || (it->second.name != c.second.name);
    });
    m_channels.swap(channels);
    if (edited && !this->getTs3ChannelDetails().empty()) {
        this->updateShouldSwitchTS3Channel(true);
    }
}

void CTBDClient::onPeople(const tbd_people &people_) {
    std::set<acre::id_t> gone;
    if (people_.all) {
        for (const auto &person : m_people) {
            gone.insert(person.first);
        }
    }

    tbd_json list = people_.set;
    static tbd_person person;
    while (tbd_next_person(&list, &person)) {
        m_people[person.id] = {person.channel, person.name};
        gone.erase(person.id);
    }

    list = people_.gone;
    uint32_t id;
    while (tbd_next_id(&list, &id)) {
        gone.insert(id);
    }
    for (const acre::id_t left : gone) {
        m_people.erase(left);
        m_muted.erase(left);
    }
}

uint64_t CTBDClient::getChannel() const {
    const auto it = m_people.find(m_selfId);
    return (it != m_people.end()) ? it->second.channel : INVALID_TBD_CHANNEL;
}

std::string CTBDClient::getName(const acre::id_t id_) const {
    const auto it = m_people.find(id_);
    return (it != m_people.end()) ? it->second.name : std::to_string(id_);
}

std::string CTBDClient::getUniqueId() {
    return m_serverId;
}

std::string CTBDClient::getServerName(void) {
    return m_serverName;
}

std::string CTBDClient::getChannelName(void) {
    const auto it = m_channels.find(this->getChannel());
    return (it != m_channels.end()) ? it->second.name : "";
}

std::string CTBDClient::getChannelUniqueID(void) {
    const uint64_t channel = this->getChannel();
    return (channel != INVALID_TBD_CHANNEL) ? std::to_string(channel) : "";
}

//
// The channel for the game. The rules are CTS3Client's.
//

acre::Result CTBDClient::moveToServerTS3Channel() {
    const uint64_t currentChannelId = this->getChannel();
    if (!m_online || (currentChannelId == INVALID_TBD_CHANNEL)) {
        return acre::Result::error; // once there is a server
    }

    if (!CAcreSettings::getInstance()->getDisableTS3ChannelSwitch()) {
        const std::vector<std::string> details = getTs3ChannelDetails();
        if (details.size() == 3) {
            if (getPreviousTSChannel() == INVALID_TBD_CHANNEL) {
                setPreviousTSChannel(currentChannelId);
            }

            const uint64_t channelId = findChannelByNames(details);
            if ((channelId != INVALID_TBD_CHANNEL) && (channelId != currentChannelId)) {
                std::string password = "acre";
                if (details.at(1) != "" && details.at(0) != "") {
                    password = details.at(1);
                }
                LOG("Moving to the channel [%s]", m_channels[channelId].name.c_str());
                tbd_self_channel(channelId, password.c_str());
            }
        }
    }
    setShouldSwitchTS3Channel(false);
    return acre::Result::ok;
}

acre::Result CTBDClient::moveToPreviousTS3Channel() {
    if (!CAcreSettings::getInstance()->getDisableTS3ChannelSwitch()) {
        const uint64_t channelId = getPreviousTSChannel();
        if (m_online && (channelId != INVALID_TBD_CHANNEL) && (channelId != this->getChannel())) {
            tbd_self_channel(0, nullptr); // where they were; it needs no password
        }
        setPreviousTSChannel(INVALID_TBD_CHANNEL);
    }
    return acre::Result::ok;
}

uint64_t CTBDClient::findChannelByNames(std::vector<std::string> details_) {
    const std::string name = (details_.at(0) != "") ? details_.at(0) : details_.at(2);

    uint64_t defaultChannelId = INVALID_TBD_CHANNEL;
    std::map<uint64_t, std::string> channelMap;
    for (const auto &channel : m_channels) {
        const std::string &channelName = channel.second.name;
        if (channel.second.heading) {
            continue;
        }
        if ((channelName.find(DEFAULT_TBD_CHANNEL) != std::string::npos) || ((details_.at(0) != "") && (channelName == name))) {
            if (channelName == DEFAULT_TBD_CHANNEL) {
                defaultChannelId = channel.first;
            }
            channelMap.emplace(channel.first, channelName);
        }
    }

    uint64_t bestChannelId = INVALID_TBD_CHANNEL;
    int32_t bestMatches = 0;
    int32_t bestDistance = 10;
    for (const auto &element : channelMap) {
        const std::string &fullChannelName = element.second;
        // Full comparison
        if (fullChannelName == name) {
            bestChannelId = element.first;
            break;
        }
        const std::string cleanChannelName = removeSubstrings(fullChannelName, DEFAULT_TBD_CHANNEL);
        // Word comparison
        const int32_t matches = getWordMatches(cleanChannelName, name);
        if (matches > bestMatches) {
            bestMatches = matches;
            bestChannelId = element.first;
            continue;
        }
        // Char comparison
        const int32_t distance = levenshteinDistance(cleanChannelName, name);
        if (distance <= bestDistance) {
            bestDistance = distance;
            bestChannelId = element.first;
        }
    }
    if (bestChannelId == INVALID_TBD_CHANNEL) {
        if (details_.at(0) != "") {
            details_.at(0) = "";
            bestChannelId = findChannelByNames(details_);
        } else if (defaultChannelId != INVALID_TBD_CHANNEL) {
            bestChannelId = defaultChannelId;
        }
    }
    return bestChannelId;
}

int32_t CTBDClient::getWordMatches(const std::string &string1_, const std::string &string2_) {
    std::vector<std::string> words;
    std::string word;
    std::stringstream stringstream1(string1_);
    while (stringstream1 >> word) {
        words.push_back(word);
    }

    int32_t matches = 0;
    std::stringstream stringstream2(string2_);
    while (stringstream2 >> word) {
        matches += static_cast<int32_t>(std::count(words.begin(), words.end(), word));
    }
    return matches;
}

int32_t CTBDClient::levenshteinDistance(const std::string &string1_, const std::string &string2_) {
    const size_t length = string1_.size();
    std::vector<int32_t> column(length + 1);
    std::iota(column.begin(), column.end(), 0);

    for (size_t x = 1; x <= string2_.size(); ++x) {
        int32_t lastDiagonal = column[0];
        column[0] = static_cast<int32_t>(x);
        for (size_t y = 1; y <= length; ++y) {
            const int32_t oldDiagonal = column[y];
            column[y] = std::min({column[y] + 1, column[y - 1] + 1, lastDiagonal + (string1_[y - 1] == string2_[x - 1] ? 0 : 1)});
            lastDiagonal = oldDiagonal;
        }
    }
    return column[length];
}

std::string CTBDClient::removeSubstrings(std::string string_, const std::string &substring_) {
    for (auto position = string_.find(substring_); position != std::string::npos; position = string_.find(substring_)) {
        string_.erase(position, substring_.length());
    }
    return string_;
}

acre::Result CTBDClient::updateTs3ChannelDetails(const std::vector<std::string> details_) {
    setTs3ChannelDetails(details_);
    if (!details_.empty()) {
        updateShouldSwitchTS3Channel(true);
    }
    return acre::Result::ok;
}

acre::Result CTBDClient::updateShouldSwitchTS3Channel(const bool state_) {
    setShouldSwitchTS3Channel(state_);
    return acre::Result::ok;
}

bool CTBDClient::shouldSwitchTS3Channel() {
    return getShouldSwitchTS3Channel();
}
