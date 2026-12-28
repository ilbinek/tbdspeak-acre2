#pragma once

#include <cstdint>

/*
 * What main.wasm tells audio.wasm: one CVoiceParameters for each way somebody is
 * heard (a path of TBDSpeak's plan, a CSoundChannelMono of ACRE2's), and one
 * CListenerParameters for all. Everything is a float because a path has 16 of them.
 */

namespace acre {
    enum VoiceFlags : uint32_t {
        babbel = 0x01,        // effect 0 is a CBabbelEffect
        radio = 0x02,         // effect 2 is a CRadioEffect
        disableNoise = 0x04,  // its parameters
        loudSpeaker = 0x08,
        positional = 0x10,    // mixdown effect 0 is a CPositionalMixdownEffect
        world = 0x20,         // its parameter isWorld
        silent = 0x40         // muted for now: the channel stays as it is until it is heard again
    };
}

struct CVoiceParameters {
    float flags;
    float volume;
    float signalQuality;
    float speakingType;
    float speakerPosition[3];
    float headVector[3];
    float curveScale;
    float unused[5];
};
static_assert(sizeof(CVoiceParameters) == 16 * sizeof(float), "a path has 16 numbers");

struct CListenerParameters {
    float connected; // to the game, and no setSoundSystemMasterOverride
    float globalVolume;
    float premixGlobalVolume;
    float disableRadioNoise;
    float curveModel;
    float position[3];
    float headVector[3];
};
