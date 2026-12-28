#include "VoicePlan.h"

#include "AcreSettings.h"
#include "Engine.h"
#include "Log.h"
#include "SoundMonoChannel.h"
#include "TBDClient.h"

// TBDSpeak wants the whole plan several times a second; the game sends positions 16 times a second
#define REPEAT (250 * 1000000LL)
#define SHORTEST (15 * 1000000LL)

// The number of a sound channel, kept with its volume. TBDSpeak keeps the effects of a path for as long as
// its name is in the plan, and a new channel begins with new effects.
#define CHANNEL_NUMBER "tbdNumber"

static void getVoice(CSoundChannelMono *const channel, CVoiceParameters &voice) {
    uint32_t flags = 0;
    if (channel->getEffectInsert(0) != nullptr) {
        flags |= acre::babbel;
    }
    CSoundMonoEffect *const radio = channel->getEffectInsert(2);
    if (radio != nullptr) {
        flags |= acre::radio;
        flags |= (radio->getParam("disableNoise") != 0.0f) ? acre::disableNoise : 0;
        flags |= (radio->getParam("isLoudSpeaker") > 0.0f) ? acre::loudSpeaker : 0;
        voice.signalQuality = radio->getParam("signalQuality");
    }
    voice.volume = channel->getEffectInsert(7)->getParam("volume");
    CSoundMixdownEffect *const position = channel->getMixdownEffectInsert(0);
    if (position != nullptr) {
        flags |= acre::positional;
        flags |= (position->getParam("isWorld") != 0.0f) ? acre::world : 0;
        voice.speakingType = position->getParam("speakingType");
        voice.speakerPosition[0] = position->getParam("speakerPosX");
        voice.speakerPosition[1] = position->getParam("speakerPosY");
        voice.speakerPosition[2] = position->getParam("speakerPosZ");
        voice.headVector[0] = position->getParam("headVectorX");
        voice.headVector[1] = position->getParam("headVectorY");
        voice.headVector[2] = position->getParam("headVectorZ");
        voice.curveScale = position->getParam("curveScale");
    }
    voice.flags = static_cast<float>(flags);
}

void CVoicePlan::add(const acre::id_t id) {
    static_assert(sizeof(CVoiceParameters) == sizeof(tbd_path::params), "a path has 16 numbers");

    CEngine *const engine = CEngine::getInstance();
    CTBDClient *const client = static_cast<CTBDClient *>(engine->getClient());
    tbd_path path;
    bool heard = false;

    tbd_plan_voice(&m_plan, id);
    const auto it = engine->speakingList.find(id);
    if (it != engine->speakingList.end()) {
        // TeamSpeak has no voice for ACRE2 of somebody who is muted, and ACRE2 none for its channels of somebody
        // the game does not want to be heard: either way their effects go on later from where they were.
        const bool silent = client->isMuted(id) || (it->second->getSpeakingType() == acre::Speaking::unknown);
        for (CSoundChannelMono *const channel : it->second->channels) {
            if ((channel == nullptr) || (channel->getEffectInsert(7) == nullptr)) {
                continue;
            }
            CSoundMonoEffect *const volume = channel->getEffectInsert(7);
            if (volume->getParam(CHANNEL_NUMBER) == 0.0f) {
                m_channels = (m_channels % 9999999) + 1; // a float holds it exactly
                volume->setParam(CHANNEL_NUMBER, static_cast<float>(m_channels));
            }
            char name[16];
            snprintf(name, sizeof(name), "%u", static_cast<uint32_t>(volume->getParam(CHANNEL_NUMBER)));

            CVoiceParameters voice = {};
            getVoice(channel, voice);
            if (silent) {
                voice.flags += static_cast<float>(acre::silent);
            } else {
                m_voices++;
            }
            tbd_path_init(&path, name);
            path.effect = TBD_EFFECT_CUSTOM;
            memcpy(path.params, &voice, sizeof(voice));
            tbd_plan_path(&m_plan, &path);
            heard = true;
        }
    }
    if (!heard) {
        tbd_path_init(&path, "silent");
        path.gain = 0.0;
        tbd_plan_path(&m_plan, &path);
    }
}

void CVoicePlan::setListener() {
    CEngine *const engine = CEngine::getInstance();
    CAcreSettings *const settings = CAcreSettings::getInstance();
    const acre::vec3_fp32_t position = engine->getSelf()->getWorldPosition();
    const acre::vec3_fp32_t direction = engine->getSelf()->getHeadVector();

    CListenerParameters listener = {};
    listener.connected = 1.0f;
    listener.globalVolume = settings->getGlobalVolume();
    listener.premixGlobalVolume = settings->getPremixGlobalVolume();
    listener.disableRadioNoise = settings->getDisableRadioNoise() ? 1.0f : 0.0f;
    listener.curveModel = static_cast<float>(engine->getSoundEngine()->getCurveModel());
    listener.position[0] = position.x;
    listener.position[1] = position.y;
    listener.position[2] = position.z;
    listener.headVector[0] = direction.x;
    listener.headVector[1] = direction.y;
    listener.headVector[2] = direction.z;
    if (memcmp(&listener, &m_listener, sizeof(listener)) != 0) {
        m_listener = listener;
        tbd_audio_params(&listener, sizeof(listener));
    }
}

void CVoicePlan::update() {
    CEngine *const engine = CEngine::getInstance();
    CTBDClient *const client = static_cast<CTBDClient *>(engine->getClient());
    if (!engine->getGameServer()->getConnected() || !client->isOnline()) {
        this->release();
        return;
    }

    const int64_t now = tbd_now();
    if ((now - m_last < SHORTEST) || (!m_changed && (now - m_last < REPEAT))) {
        return;
    }
    m_last = now;
    m_changed = false;

    if (!m_taken) {
        m_busy = tbd_voice_take() != TBD_OK;
        if (m_busy) {
            m_changed = true;
            return;
        }
        m_taken = true;
    }

    this->setListener();
    m_voices = 0;
    tbd_plan_begin(&m_plan, 1.0);
    const uint64_t channel = client->getChannel();
    for (const auto &person : client->getPeople()) {
        if ((person.second.channel != channel) || (person.first == client->getSelfId())) {
            continue;
        }
        // While the game has not begun, everybody sounds as in any channel, but for those it has muted
        if (!engine->getSoundSystemOverride() || client->isMuted(person.first)) {
            this->add(person.first);
        }
    }
    const int32_t result = tbd_plan_set(&m_plan);
    if (result != TBD_OK) {
        LOG("The voices could not be set, [%d]", result);
        m_taken = false; // something else may have them now
        m_changed = true;
    }
}

void CVoicePlan::release() {
    if (m_taken) {
        tbd_voice_release();
        m_taken = false;
    }
    m_busy = false;
    m_voices = 0;
    m_changed = true;
    m_last = 0;
}
