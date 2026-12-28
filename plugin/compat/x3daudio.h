#pragma once

/*
 * The part of Microsoft's X3DAudio that ACRE2 uses, for systems without it: the
 * matrix of a single channel emitter for a listener with two speakers.
 *
 * The structures and names are those of the documented interface, so that
 * FilterPosition.cpp is the same for both. X3DAudio.cpp says how the calculation
 * was found and test/ compares it with the original.
 */

#include <cstdint>

#define X3DAUDIO_HANDLE_BYTESIZE 20

#define X3DAUDIO_PI  3.141592654f
#define X3DAUDIO_2PI 6.283185307f

#define X3DAUDIO_SPEED_OF_SOUND 343.5f

#define X3DAUDIO_CALCULATE_MATRIX        0x00000001
#define X3DAUDIO_CALCULATE_EMITTER_ANGLE 0x00000040

#define SPEAKER_FRONT_LEFT            0x00000001
#define SPEAKER_FRONT_RIGHT           0x00000002
#define SPEAKER_FRONT_CENTER          0x00000004
#define SPEAKER_LOW_FREQUENCY         0x00000008
#define SPEAKER_BACK_LEFT             0x00000010
#define SPEAKER_BACK_RIGHT            0x00000020
#define SPEAKER_FRONT_LEFT_OF_CENTER  0x00000040
#define SPEAKER_FRONT_RIGHT_OF_CENTER 0x00000080
#define SPEAKER_BACK_CENTER           0x00000100
#define SPEAKER_SIDE_LEFT             0x00000200
#define SPEAKER_SIDE_RIGHT            0x00000400
#define SPEAKER_TOP_CENTER            0x00000800
#define SPEAKER_TOP_FRONT_LEFT        0x00001000
#define SPEAKER_TOP_FRONT_CENTER      0x00002000
#define SPEAKER_TOP_FRONT_RIGHT       0x00004000
#define SPEAKER_TOP_BACK_LEFT         0x00008000
#define SPEAKER_TOP_BACK_CENTER       0x00010000
#define SPEAKER_TOP_BACK_RIGHT        0x00020000
#define SPEAKER_STEREO                (SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT)

struct X3DAUDIO_VECTOR {
    float x, y, z;

    X3DAUDIO_VECTOR() : x(0.0f), y(0.0f), z(0.0f) {}
    X3DAUDIO_VECTOR(const float x_, const float y_, const float z_) : x(x_), y(y_), z(z_) {}
};

typedef uint8_t X3DAUDIO_HANDLE[X3DAUDIO_HANDLE_BYTESIZE];

struct X3DAUDIO_DISTANCE_CURVE_POINT {
    float Distance;
    float DSPSetting;
};

struct X3DAUDIO_DISTANCE_CURVE {
    X3DAUDIO_DISTANCE_CURVE_POINT *pPoints;
    uint32_t PointCount;
};

struct X3DAUDIO_CONE {
    float InnerAngle, OuterAngle;
    float InnerVolume, OuterVolume;
    float InnerLPF, OuterLPF;
    float InnerReverb, OuterReverb;
};

struct X3DAUDIO_LISTENER {
    X3DAUDIO_VECTOR OrientFront;
    X3DAUDIO_VECTOR OrientTop;
    X3DAUDIO_VECTOR Position;
    X3DAUDIO_VECTOR Velocity;
    X3DAUDIO_CONE *pCone; // not supported: ACRE2 has none
};

struct X3DAUDIO_EMITTER {
    X3DAUDIO_CONE *pCone;
    X3DAUDIO_VECTOR OrientFront;
    X3DAUDIO_VECTOR OrientTop;
    X3DAUDIO_VECTOR Position;
    X3DAUDIO_VECTOR Velocity;
    float InnerRadius;
    float InnerRadiusAngle;
    uint32_t ChannelCount; // 1 only
    float ChannelRadius;
    float *pChannelAzimuths;
    X3DAUDIO_DISTANCE_CURVE *pVolumeCurve;
    X3DAUDIO_DISTANCE_CURVE *pLFECurve;
    X3DAUDIO_DISTANCE_CURVE *pLPFDirectCurve;
    X3DAUDIO_DISTANCE_CURVE *pLPFReverbCurve;
    X3DAUDIO_DISTANCE_CURVE *pReverbCurve;
    float CurveDistanceScaler;
    float DopplerScaler;
};

struct X3DAUDIO_DSP_SETTINGS {
    float *pMatrixCoefficients;
    float *pDelayTimes;
    uint32_t SrcChannelCount;
    uint32_t DstChannelCount; // 2 only
    float LPFDirectCoefficient;
    float LPFReverbCoefficient;
    float ReverbLevel;
    float DopplerFactor;
    float EmitterToListenerAngle;
    float EmitterToListenerDistance;
    float EmitterVelocityComponent;
    float ListenerVelocityComponent;
};

void X3DAudioInitialize(uint32_t SpeakerChannelMask, float SpeedOfSound, X3DAUDIO_HANDLE Instance);

void X3DAudioCalculate(const X3DAUDIO_HANDLE Instance, const X3DAUDIO_LISTENER *pListener, const X3DAUDIO_EMITTER *pEmitter,
    uint32_t Flags, X3DAUDIO_DSP_SETTINGS *pDSPSettings);
