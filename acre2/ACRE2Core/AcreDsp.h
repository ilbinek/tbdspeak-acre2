#pragma once
#include "DspFilters/Dsp.h"

#define PINK_NOISE_NUM_STAGES 3
#define PI_2     1.57079632679489661923f

namespace Dsp {
    void normalize(float *samples, int count);
    void denormalize(float *samples, int count);

    void foldback(float *samples, int count, float value);

    float whitenoise();

    class RingModulate {
    private:
        // The sine of one turn, which begins at 0 again after 534 samples
        struct Turn {
            decltype(sin(1.0f * PI_2)) sine[1024];
            int length = 0;
            Turn() {
                float phase = 0;
                do {
                    sine[length++] = sin(phase * PI_2);
                    phase += (90.0f * 1.0f / (float)48000);
                } while (phase <= 1.0f && length < 1024);
            }
        };
    public:
        int position = 0;
        void mix(float *buffer, int numSamples, float value) {
            static const Turn turn;
            
            value = (1.0f - value) * 0.20f;

            for (int x = 0; x < numSamples; x++) {
                float multiple = buffer[x] * turn.sine[position];
                if (++position >= turn.length) position = 0;
                buffer[x] = buffer[x] * (1.0f - value) + multiple * value;
            }
        }
    };

    class PinkNoise {
    public:
        PinkNoise();
        void clear();

        float tick();

    protected:
        float state[PINK_NOISE_NUM_STAGES];
        static const float A[PINK_NOISE_NUM_STAGES];
        static const float P[PINK_NOISE_NUM_STAGES];

    };
}
