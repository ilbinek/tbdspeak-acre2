/*
 * audio.wasm: one voice at a time through ACRE2's own sound engine.
 *
 * In TeamSpeak, CSoundEngine gets the voice of each client before it is mixed
 * (onEditPlaybackVoiceDataEvent), keeps it in the client's sound channels, and
 * replaces the whole mix with theirs (onEditMixedPlaybackVoiceDataEvent). TBDSpeak
 * wants each voice by itself instead, once for every way it is heard, and mixes them.
 * So every slot has a player with a single sound channel, and a CSoundEngine of its
 * own with only that channel in its mixer; both events are called for it.
 *
 * What a channel's effects are and what their parameters are is decided in main.wasm,
 * by updateSpeakingData, as always: VoiceParameters.h is how it gets here.
 */

#include "Engine.h"
#include "AcreSettings.h"
#include "SoundEngine.h"
#include "SoundMonoChannel.h"
#include "VoiceParameters.h"

#include "tbd_audio.h"
#include <x3daudio.h>

#include <cmath>
#include <cstring>
#include <new>

// TeamSpeak asks for the mix in blocks of 10 ms, and gives a voice in blocks of 20 ms.
// It matters to effects that begin anew with every block: CBabbelEffect, CVolumeEffect.
#define MIX_BLOCK 480
#define MIX_CHANNELS 2

static_assert(TBD_FRAME % MIX_BLOCK == 0, "a frame is a whole number of blocks");

static CPlayer *players[TBD_SLOTS];
static CSoundEngine *engines[TBD_SLOTS];

// The game, for CSoundEngine: it only asks whether it is there.
class CGameConnection : public IServer {
public:
    acre::Result initialize(void) final { return acre::Result::ok; }
    acre::Result shutdown(void) final { return acre::Result::ok; }
    acre::Result sendMessage(IMessage *const) final { return acre::Result::notImplemented; }
    acre::Result handleMessage(unsigned char *const) final { return acre::Result::notImplemented; }
    acre::Result release(void) final { return acre::Result::ok; }
    void setConnected(const bool) final {}
    bool getConnected() const final { return true; }
    void setId(const acre::id_t) final {}
    acre::id_t getId() const final { return 0; }
};

int tbd_open(void) {
    static CGameConnection connection;
    CEngine *const engine = CEngine::getInstance();
    engine->setGameServer(&connection);
    engine->setSoundSystemOverride(false);
    engine->setSelf(new CSelf());
    engine->setSoundEngine(new CSoundEngine());
    return 1;
}

// The settings and the listener, as setSetting, updateSelf and setVoiceCurveModel leave them.
static void setListener(const CListenerParameters &listener) {
    CAcreSettings *const settings = CAcreSettings::getInstance();
    settings->setGlobalVolume(listener.globalVolume);
    settings->setPremixGlobalVolume(listener.premixGlobalVolume);
    settings->setDisableRadioNoise(listener.disableRadioNoise != 0.0f);

    CEngine *const engine = CEngine::getInstance();
    engine->getSelf()->setWorldPosition(acre::vec3_fp32_t(listener.position[0], listener.position[1], listener.position[2]));
    engine->getSelf()->setHeadVector(acre::vec3_fp32_t(listener.headVector[0], listener.headVector[1], listener.headVector[2]));
    engine->getSoundEngine()->setCurveModel(static_cast<acre::CurveModel>(static_cast<int32_t>(listener.curveModel)));
}

// As updateSpeakingData makes a channel.
static void openChannel(const int slot, const uint32_t flags) {
    CEngine *const engine = CEngine::getInstance();
    if (players[slot] == nullptr) {
        players[slot] = new CPlayer(slot);
        players[slot]->setSpeakingType(acre::Speaking::direct); // anything but unknown
        engines[slot] = new CSoundEngine();
        engine->speakingList.insert(std::pair<acre::id_t, CPlayer *>(slot, players[slot]));
    }

    CSoundChannelMono *&channel = players[slot]->channels[0];
    if (channel != nullptr) {
        engines[slot]->getSoundMixer()->releaseChannel(channel);
        channel = nullptr;
    }
    engines[slot]->getSoundMixer()->acquireChannel(&channel, 4800, false);
    if (flags & acre::babbel) {
        channel->setEffectInsert(0, "acre_babbel");
    }
    if (flags & acre::radio) {
        channel->setEffectInsert(2, "acre_radio");
    }
    channel->setEffectInsert(7, "acre_volume");
    if (flags & acre::positional) {
        channel->setMixdownEffectInsert(0, "acre_positional");
    }
}

static void setChannel(CSoundChannelMono *const channel, const CVoiceParameters &voice, const uint32_t flags) {
    channel->getEffectInsert(7)->setParam("volume", voice.volume);

    CSoundMonoEffect *const radio = channel->getEffectInsert(2);
    if (radio != nullptr) {
        radio->setParam("signalQuality", voice.signalQuality);
        radio->setParam("disableNoise", (flags & acre::disableNoise) ? 1.0f : 0.0f);
        radio->setParam("isLoudSpeaker", (flags & acre::loudSpeaker) ? 1.0f : 0.0f);
    }

    CSoundMixdownEffect *const position = channel->getMixdownEffectInsert(0);
    if (position != nullptr) {
        position->setParam("isWorld", (flags & acre::world) ? 1.0f : 0.0f);
        position->setParam("speakerPosX", voice.speakerPosition[0]);
        position->setParam("speakerPosY", voice.speakerPosition[1]);
        position->setParam("speakerPosZ", voice.speakerPosition[2]);
        position->setParam("headVectorX", voice.headVector[0]);
        position->setParam("headVectorY", voice.headVector[1]);
        position->setParam("headVectorZ", voice.headVector[2]);
        position->setParam("curveScale", voice.curveScale);
        position->setParam("speakingType", voice.speakingType);
    }
}

TBD_VOICE void voice(int slot, int state) {
    memset(tbd.out, 0x00, sizeof(tbd.out));

    CVoiceParameters parameters;
    CListenerParameters listener;
    memcpy(&parameters, tbd.path, sizeof(parameters));
    memcpy(&listener, tbd.params, sizeof(listener));
    if ((slot < 0) || (slot >= TBD_SLOTS) || (listener.connected == 0.0f)) {
        return;
    }

    const uint32_t flags = static_cast<uint32_t>(parameters.flags);
    if ((state & TBD_FRESH) || (players[slot] == nullptr)) {
        openChannel(slot, flags);
    }
    if (flags & acre::silent) {
        return;
    }
    setListener(listener);
    setChannel(players[slot]->channels[0], parameters, flags);

    short samples[TBD_FRAME];
    for (int i = 0; i < TBD_FRAME; ++i) {
        const int32_t sample = static_cast<int32_t>(__builtin_rintf(tbd.in[i] * 32768.0f));
        samples[i] = static_cast<short>(std::min<int32_t>(SHRT_MAX, std::max<int32_t>(SHRT_MIN, sample)));
    }
    engines[slot]->onEditPlaybackVoiceDataEvent(slot, samples, TBD_FRAME, 1);

    for (int block = 0; block < TBD_FRAME; block += MIX_BLOCK) {
        short mix[MIX_BLOCK * MIX_CHANNELS];
        engines[slot]->onEditMixedPlaybackVoiceDataEvent(mix, MIX_BLOCK, MIX_CHANNELS, SPEAKER_STEREO);
        for (int i = 0; i < MIX_BLOCK * MIX_CHANNELS; ++i) {
            tbd.out[block * MIX_CHANNELS + i] = mix[i] / 32768.0f;
        }
    }
}
