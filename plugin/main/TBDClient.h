#pragma once

#include "compat.h"

#include "IClient.h"
#include "Macros.h"
#include "Types.h"

#include "tbd_plugin.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#define INVALID_TBD_CHANNEL 0
#define DEFAULT_TBD_CHANNEL "ACRE"

/*
 * TBDSpeak, for ACRE2Core: the sibling of CTS3Client. What TeamSpeak is asked for
 * with a function comes in events here, and the client remembers it.
 */
class CTBDClient : public IClient {
public:
    struct Channel {
        uint64_t parent;
        std::string name;
        bool heading;
    };
    struct Person {
        uint64_t channel;
        std::string name;
    };

    CTBDClient();
    ~CTBDClient() {}

    acre::Result initialize(void) final;

    // For the player only, and only within the plugin: whom they have muted themselves in TBDSpeak stays muted
    acre::Result setMuted(const acre::id_t id_, const bool muted_) final;
    acre::Result setMuted(std::list<acre::id_t> idList_, const bool muted_) final;
    acre::Result getMuted(const acre::id_t id_) final;
    acre::Result unMuteAll(void) final;
    bool isMuted(const acre::id_t id_) const { return m_muted.count(id_) != 0; }
    size_t getMutedCount() const { return m_muted.size(); }

    acre::Result stop() final;
    acre::Result start(const acre::id_t id_) final;

    acre::Result enableMicrophone(const bool status_) final;
    acre::Result microphoneOpen(const bool status_) final;
    // Gives the microphone back to the player: the game is gone, and with it the end of whatever it has begun
    void releaseMicrophone();

    acre::Result localStartSpeaking(const acre::Speaking speakingType_) final;
    acre::Result localStartSpeaking(const acre::Speaking speakingType_, const std::string radioId_) final;
    acre::Result localStopSpeaking(const acre::Speaking speakingType_) final;
    // What TeamSpeak tells its plugins with onTalkStatusChangeEvent: the player begins or ceases to be heard
    void onTalkStatusChange(const bool talking_);

    std::string getTempFilePath(void) final;
    std::string getConfigFilePath(void) final;

    std::string getUniqueId() final;
    std::string getServerName(void) final;
    std::string getChannelName(void) final;
    std::string getChannelUniqueID(void) final;

    acre::Result playSound(std::string path_, acre::vec3_fp32_t position_, const float32_t volume_, const int32_t looping_) final;

    acre::Result moveToServerTS3Channel() final;
    acre::Result moveToPreviousTS3Channel() final;
    uint64_t findChannelByNames(std::vector<std::string> details_);
    int32_t getWordMatches(const std::string &string1_, const std::string &string2_);
    int32_t levenshteinDistance(const std::string &string1_, const std::string &string2_);
    std::string removeSubstrings(std::string string_, const std::string &substring_);
    acre::Result updateTs3ChannelDetails(const std::vector<std::string> details_) final;
    acre::Result updateShouldSwitchTS3Channel(const bool state_) final;
    bool shouldSwitchTS3Channel() final;

    void setState(const acre::State value) final { m_state = value; }
    acre::State getState() const final { return m_state; }

    // TBDSpeak's events
    void onServer(const tbd_server &server_);
    void onPeople(const tbd_people &people_);
    void onGameIdentified();
    void onMicrophone(const bool pushToTalk_, const bool key_, const bool sending_);

    bool getVAD() const { return m_vad; }
    bool isOnline() const { return m_online; }
    acre::id_t getSelfId() const { return m_selfId; }
    uint64_t getChannel() const;
    const std::map<uint64_t, Channel> &getChannels() const { return m_channels; }
    const std::map<acre::id_t, Person> &getPeople() const { return m_people; }
    std::string getName(const acre::id_t id_) const;

    DECLARE_MEMBER(bool, InputActive);
    DECLARE_MEMBER(bool, InputEnabled);
    DECLARE_MEMBER(bool, OnRadio);
    DECLARE_MEMBER(bool, Talking);
    DECLARE_MEMBER(bool, RadioPTTDown);
    DECLARE_MEMBER(bool, IntercomPTTDown);
    DECLARE_MEMBER(bool, GodPTTDown);
    DECLARE_MEMBER(bool, ZeusPTTDown);
    DECLARE_MEMBER(bool, MainPTTDown);
    DECLARE_MEMBER(bool, DirectFirst);
    DECLARE_MEMBER(uint64_t, PreviousTSChannel);
    DECLARE_MEMBER(std::vector<std::string>, Ts3ChannelDetails);
    DECLARE_MEMBER(bool, ShouldSwitchTS3Channel);

private:
    void updateMicrophone();

    acre::State m_state;
    std::set<acre::id_t> m_muted;

    bool m_vad;
    bool m_online;
    uint32_t m_connection;
    acre::id_t m_selfId;
    std::string m_serverName;
    std::string m_serverId;
    std::map<uint64_t, Channel> m_channels;
    std::map<acre::id_t, Person> m_people;
};
