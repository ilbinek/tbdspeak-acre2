/*
 * Holds compat/X3DAudio.cpp against Microsoft's X3DAudio, with what CFilterPosition
 * passes to it: random positions and directions, both distance laws, and the
 * places where one law ends and another begins. Windows only; exits with 1 when
 * they differ by more than the tolerance.
 */
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace ours {
#include "../plugin/compat/x3daudio.h"
#include "../plugin/compat/X3DAudio.cpp"
}

#define TOLERANCE 1e-5f

typedef void(__cdecl *Initialize)(UINT32, float, uint8_t *);
typedef void(__cdecl *Calculate)(const uint8_t *, const void *, const void *, UINT32, void *);

// The same structures as Microsoft lays them out
#pragma pack(push, 1)
struct MsListener { float front[3], top[3], position[3], velocity[3]; void *cone; };
struct MsCurve { const void *points; UINT32 count; };
struct MsEmitter {
    const void *cone;
    float front[3], top[3], position[3], velocity[3], innerRadius, innerRadiusAngle;
    UINT32 channels;
    float channelRadius;
    void *azimuths;
    const MsCurve *volume;
    void *others[4];
    float scaler, doppler;
};
struct MsSettings { float *matrix, *delay; UINT32 from, to; float results[8]; };
#pragma pack(pop)

static void copy(float *to, const ours::X3DAUDIO_VECTOR &v) { to[0] = v.x; to[1] = v.y; to[2] = v.z; }

// As CFilterPosition::getUpVector
static ours::X3DAUDIO_VECTOR up(const ours::X3DAUDIO_VECTOR v) {
    const float elev = asin(v.y) + 1.5707963268f, dir = atan2(v.x, v.z);
    return ours::X3DAUDIO_VECTOR(cos(elev) * sin(dir), sin(elev), cos(elev) * cos(dir));
}

int main() {
    HMODULE dll = LoadLibraryA("X3DAudio1_7.dll");
    if (dll == nullptr) {
        dll = LoadLibraryA("XAudio2_9.dll");
    }
    if (dll == nullptr) {
        printf("no X3DAudio on this computer\n");
        return 1;
    }
    const Initialize initialize = (Initialize)GetProcAddress(dll, "X3DAudioInitialize");
    const Calculate calculate = (Calculate)GetProcAddress(dll, "X3DAudioCalculate");
    uint8_t theirs[X3DAUDIO_HANDLE_BYTESIZE];
    ours::X3DAUDIO_HANDLE handle;
    initialize(3, X3DAUDIO_SPEED_OF_SOUND, theirs);
    ours::X3DAudioInitialize(3, X3DAUDIO_SPEED_OF_SOUND, handle);

    std::vector<ours::X3DAUDIO_DISTANCE_CURVE_POINT> points;
    for (int i = 0; i <= 150; ++i) {
        points.push_back({(float)i, (i < 9) ? 1.0f : (i == 150) ? 0.0f : 81.0f / (float)(i * i) * 0.8f});
    }
    ours::X3DAUDIO_DISTANCE_CURVE curve = {points.data(), (uint32_t)points.size()};
    const MsCurve msCurve = {points.data(), (UINT32)points.size()};
    ours::X3DAUDIO_CONE cone = {X3DAUDIO_PI / 4, X3DAUDIO_PI / 2, 1.2f, 1.0f, 0, 0, 0, 0};

    std::mt19937 random(1);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const auto direction = [&] {
        for (;;) {
            ours::X3DAUDIO_VECTOR v(unit(random), unit(random), unit(random));
            const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (l > 0.1f) {
                return ours::X3DAUDIO_VECTOR(v.x / l, v.y / l, v.z / l);
            }
        }
    };
    const float reach[] = {0.0f, 0.5f, 1.0f, 2.0f, 5.0f, 40.0f, 300.0f};

    float worst = 0.0f;
    const int runs = 1000000;
    for (int i = 0; i < runs; ++i) {
        ours::X3DAUDIO_LISTENER listener = {};
        ours::X3DAUDIO_EMITTER emitter = {};
        listener.OrientFront = (i % 5 == 0) ? ours::X3DAUDIO_VECTOR(0, 1, 0) : direction();
        listener.OrientTop = up(listener.OrientFront);
        if (i % 3 != 0) {
            listener.Position = ours::X3DAUDIO_VECTOR(unit(random) * 100, unit(random) * 100, unit(random) * 100);
        }
        const float range = reach[i % 7];
        const ours::X3DAUDIO_VECTOR offset = (i % 11 == 0) ? ours::X3DAUDIO_VECTOR(2.0f * (float)(i % 3 - 1), 0, 0)
                                                           : ours::X3DAUDIO_VECTOR(unit(random) * range, unit(random) * range, unit(random) * range);
        emitter.Position = ours::X3DAUDIO_VECTOR(listener.Position.x + offset.x, listener.Position.y + offset.y, listener.Position.z + offset.z);
        emitter.OrientFront = direction();
        emitter.OrientTop = up(emitter.OrientFront);
        emitter.pCone = &cone;
        emitter.ChannelCount = 1;
        emitter.ChannelRadius = emitter.DopplerScaler = 1.0f;
        emitter.CurveDistanceScaler = (i % 2 == 0) ? 1.0f : 0.1f + std::fabs(unit(random)) * 1.5f;
        emitter.InnerRadius = 2.0f;
        emitter.InnerRadiusAngle = X3DAUDIO_PI / 4.0f;
        emitter.pVolumeCurve = (i % 4 < 2) ? &curve : nullptr;

        float a[2] = {}, b[2] = {};
        ours::X3DAUDIO_DSP_SETTINGS settings = {};
        settings.SrcChannelCount = 1;
        settings.DstChannelCount = 2;
        settings.pMatrixCoefficients = a;
        ours::X3DAudioCalculate(handle, &listener, &emitter, X3DAUDIO_CALCULATE_MATRIX | X3DAUDIO_CALCULATE_EMITTER_ANGLE, &settings);

        MsListener l = {};
        MsEmitter e = {};
        MsSettings s = {};
        copy(l.front, listener.OrientFront);
        copy(l.top, listener.OrientTop);
        copy(l.position, listener.Position);
        copy(e.front, emitter.OrientFront);
        copy(e.top, emitter.OrientTop);
        copy(e.position, emitter.Position);
        e.cone = &cone;
        e.innerRadius = emitter.InnerRadius;
        e.innerRadiusAngle = emitter.InnerRadiusAngle;
        e.channels = 1;
        e.channelRadius = e.doppler = 1.0f;
        e.volume = emitter.pVolumeCurve ? &msCurve : nullptr;
        e.scaler = emitter.CurveDistanceScaler;
        s.matrix = b;
        s.from = 1;
        s.to = 2;
        calculate(theirs, &l, &e, X3DAUDIO_CALCULATE_MATRIX | X3DAUDIO_CALCULATE_EMITTER_ANGLE, &s);

        const float d = std::max({std::fabs(a[0] - b[0]), std::fabs(a[1] - b[1]),
            std::fabs(settings.EmitterToListenerDistance - s.results[5]) / std::max(1.0f, s.results[5])});
        if (d > worst || d != d) {
            worst = d;
            if (!(d <= TOLERANCE)) {
                printf("run %d: %.7f %.7f, theirs %.7f %.7f (offset %g %g %g)\n", i, a[0], a[1], b[0], b[1], offset.x, offset.y, offset.z);
                if (d != d || d > 100 * TOLERANCE) {
                    return 1;
                }
            }
        }
    }
    printf("X3DAudio: %d calculations, largest difference %.2g\n", runs, worst);
    return (worst <= TOLERANCE) ? 0 : 1;
}
