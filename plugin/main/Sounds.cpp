#include "Sounds.h"

#include "AcreSettings.h"
#include "Engine.h"
#include "Log.h"
#include "PositionalMixdownEffect.h"
#include "TextMessage.h"
#include "Wave.h"

#include <x3daudio.h>

#include "tbd_plugin.h"

#include <algorithm>
#include <cctype>
#include <list>
#include <memory>
#include <vector>

#define BLOCK 480
#define SAMPLE_RATE 48000

// The loudest a CFilterPosition makes something. TBDSpeak's gains end at 1, so it goes into the samples.
#define LOUDEST 1.2f

// As many as TBDSpeak plays at once; a name is used again once its sound is over
#define SOUNDS 16

// To find out a place's volume for each ear
#define PROBE 16384

struct CSound {
    uint32_t id;
    int64_t end;
    std::shared_ptr<CPositionalMixdownEffect> position;
    float boost;
};

static std::list<CSound> playing;
static uint32_t count;

static void setPlace(tbd_sound &sound, CSound &played) {
    short probe[2] = {PROBE, PROBE};
    played.position->process(probe, 1, 2, SPEAKER_STEREO);
    sound.placed = 1;
    sound.left = std::min(1.0f, static_cast<float>(probe[0]) / PROBE / played.boost);
    sound.right = std::min(1.0f, static_cast<float>(probe[1]) / PROBE / played.boost);
}

// Everything that is in the mixer and not somebody's voice: nobody's voice ever gets there
static std::vector<short> mixDown(const size_t samples) {
    CEngine *const engine = CEngine::getInstance();
    CAcreSettings *const settings = CAcreSettings::getInstance();
    std::vector<short> mix(((samples + BLOCK - 1) / BLOCK + 1) * BLOCK); // with one more block, in which the channel is released

    settings->setDisablePosition(true);
    for (size_t i = 0; i < mix.size(); i += BLOCK) {
        engine->getSoundEngine()->onEditMixedPlaybackVoiceDataEvent(&mix[i], BLOCK, 1, SPEAKER_FRONT_LEFT);
    }
    settings->setDisablePosition(false);
    mix.resize(samples);
    return mix;
}

static void put(std::string &out, const uint32_t value, const int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out += static_cast<char>(value >> (8 * i));
    }
}

static std::string toWave(const std::vector<short> &samples) {
    const uint32_t size = static_cast<uint32_t>(samples.size() * sizeof(short));
    std::string wave = "RIFF";
    put(wave, 36 + size, 4);
    wave += "WAVEfmt ";
    put(wave, 16, 4);
    put(wave, 1, 2); // PCM
    put(wave, 1, 2); // channel
    put(wave, SAMPLE_RATE, 4);
    put(wave, SAMPLE_RATE * sizeof(short), 4);
    put(wave, sizeof(short), 2);
    put(wave, 16, 2);
    wave += "data";
    put(wave, size, 4);
    wave.append((const char *)samples.data(), size);
    return wave;
}

// CSoundPlayback::isValidId
static bool isValidName(const std::string &name) {
    return !name.empty() && (name.length() <= 128) && std::all_of(name.begin(), name.end(), [](const unsigned char c) {
        return (c < 0x80) && (std::isalnum(c) || (c == '_') || (c == '-'));
    });
}

void acre::Sounds::play(const std::string &message) {
    CEngine *const engine = CEngine::getInstance();
    if (engine->getSoundSystemOverride() || !engine->getGameServer()->getConnected()) {
        return;
    }

    std::string text = message;
    const CTextMessage parsed(&text[0], text.length());
    const std::string item = parsed.getParameterAsString(0);
    CWave wave;
    if (!isValidName(item) || !wave.Load(engine->getClient()->getTempFilePath() + "\\" + item)) {
        return; // the game has been told
    }

    std::vector<short> samples = mixDown(wave.GetSize() / sizeof(short));
    int32_t loudest = 1;
    for (const short sample : samples) {
        loudest = std::max(loudest, std::abs(static_cast<int32_t>(sample)));
    }

    CSound played;
    played.boost = std::min(LOUDEST, static_cast<float>(SHRT_MAX) / loudest);
    for (short &sample : samples) {
        sample = static_cast<short>(sample * played.boost);
    }

    // The place, as CSoundPlayback::playSound sets it
    const bool isWorld = parsed.getParameterAsInt(8) == 1;
    played.position = std::make_shared<CPositionalMixdownEffect>();
    played.position->setParam("speakerPosX", parsed.getParameterAsFloat(1));
    played.position->setParam("speakerPosZ", parsed.getParameterAsFloat(2));
    played.position->setParam("speakerPosY", parsed.getParameterAsFloat(3));
    played.position->setParam("headVectorX", parsed.getParameterAsFloat(4));
    played.position->setParam("headVectorZ", parsed.getParameterAsFloat(5));
    played.position->setParam("headVectorY", parsed.getParameterAsFloat(6));
    played.position->setParam("isWorld", isWorld ? 1.0f : 0.0f);
    if (isWorld) {
        played.position->setParam("speakingType", static_cast<float32_t>(acre::Speaking::radio));
    }

    const std::string name = "sound " + std::to_string(count % SOUNDS);
    const std::string file = toWave(samples);
    if (samples.empty() || (tbd_sound_load(name.c_str(), file.data(), static_cast<uint32_t>(file.size())) != TBD_OK)) {
        LOG("The sound [%s] could not be loaded", item.c_str());
        return;
    }
    count++;

    tbd_sound sound;
    tbd_sound_init(&sound, name.c_str());
    setPlace(sound, played);
    const int32_t id = tbd_sound_play(&sound);
    if (id <= 0) {
        LOG("The sound [%s] could not be played, [%d]", parsed.getParameterAsString(0).c_str(), id);
        return;
    }
    played.id = static_cast<uint32_t>(id);
    played.end = tbd_now() + static_cast<int64_t>(samples.size()) * 1000000000 / SAMPLE_RATE;
    playing.push_back(played);
}

void acre::Sounds::move() {
    const int64_t now = tbd_now();
    playing.remove_if([now](const CSound &sound) { return sound.end < now; });
    for (CSound &played : playing) {
        tbd_sound sound;
        tbd_sound_init(&sound, "");
        setPlace(sound, played);
        tbd_sound_move(played.id, &sound);
    }
}
