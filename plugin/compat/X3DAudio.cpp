#include "x3daudio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

/*
 * How it was found: the header's documentation says what distance curves, cones
 * and the inner radius do, and that energy goes to the speakers around the
 * emitter. The laws below were fitted to what X3DAudioCalculate returns for two
 * speakers, which are at the listener's sides (90 degrees) whatever the header's
 * names say:
 *
 *  - Between two directions, a sound is shared by sine and cosine (equal power),
 *    divided by their sum, so that the shares add up to 1.
 *  - Within the inner radius, the same law shares it between the direction the
 *    emitter is in and the opposite one, half and half in the middle; and within
 *    half of it, part goes to all speakers alike. The inner radius is a
 *    cone rather than a cylinder: InnerRadiusAngle makes it wider above the
 *    listener and narrower below.
 *  - Between the two angles of a cone the volume is linear in the cosine of the
 *    angle, not in the angle.
 *
 * test/x3daudio_test.cpp holds it against Microsoft's: they differ by less than
 * one part in 100000.
 */

namespace {
    const float HALF_PI = X3DAUDIO_PI / 2.0f;

    inline float dot(const X3DAUDIO_VECTOR &a, const X3DAUDIO_VECTOR &b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    // Share of the second of two directions, for a position between them from 0 to 1.
    inline float share(const float position) {
        const float s = std::sin(position * HALF_PI);
        const float c = std::cos(position * HALF_PI);
        return s / (s + c);
    }

    float distanceVolume(const float distance, const X3DAUDIO_DISTANCE_CURVE *const curve) {
        if (curve == nullptr) {
            return (distance > 1.0f) ? (1.0f / distance) : 1.0f;
        }
        const X3DAUDIO_DISTANCE_CURVE_POINT *const points = curve->pPoints;
        // The first point beyond the distance; the points are in ascending order
        const X3DAUDIO_DISTANCE_CURVE_POINT *const end = points + curve->PointCount;
        const X3DAUDIO_DISTANCE_CURVE_POINT *const next = std::upper_bound(points, end, distance,
            [](const float d, const X3DAUDIO_DISTANCE_CURVE_POINT &p) { return d < p.Distance; });
        if (next == end) {
            return end[-1].DSPSetting;
        }
        if (next == points) {
            return points[0].DSPSetting;
        }
        const float part = (distance - next[-1].Distance) / (next->Distance - next[-1].Distance);
        return next[-1].DSPSetting + (next->DSPSetting - next[-1].DSPSetting) * part;
    }

    float coneVolume(const float distance, const float cosine, const X3DAUDIO_CONE &cone) {
        const float inner = std::cos(cone.InnerAngle / 2.0f);
        const float outer = std::cos(cone.OuterAngle / 2.0f);
        if ((distance <= 1e-7f) || (cosine >= inner)) {
            return cone.InnerVolume;
        }
        if (cosine <= outer) {
            return cone.OuterVolume;
        }
        return cone.OuterVolume + (cone.InnerVolume - cone.OuterVolume) * (cosine - outer) / (inner - outer);
    }
} /* namespace */

void X3DAudioInitialize(const uint32_t SpeakerChannelMask, const float SpeedOfSound, X3DAUDIO_HANDLE Instance) {
    std::memset(Instance, 0x00, X3DAUDIO_HANDLE_BYTESIZE);
    std::memcpy(Instance, &SpeakerChannelMask, sizeof(SpeakerChannelMask));
    std::memcpy(Instance + 12, &SpeedOfSound, sizeof(SpeedOfSound));
}

void X3DAudioCalculate(const X3DAUDIO_HANDLE, const X3DAUDIO_LISTENER *const pListener, const X3DAUDIO_EMITTER *const pEmitter,
    const uint32_t Flags, X3DAUDIO_DSP_SETTINGS *const pDSPSettings) {
    const X3DAUDIO_VECTOR offset(pEmitter->Position.x - pListener->Position.x, pEmitter->Position.y - pListener->Position.y,
        pEmitter->Position.z - pListener->Position.z);
    const float distance = std::sqrt(dot(offset, offset));
    pDSPSettings->EmitterToListenerDistance = distance;

    // Cosine of the angle between where the emitter faces and the listener
    const float cosine = (distance > 0.0f) ? (-dot(offset, pEmitter->OrientFront) / distance) : 0.0f;
    if (Flags & X3DAUDIO_CALCULATE_EMITTER_ANGLE) {
        pDSPSettings->EmitterToListenerAngle = std::acos(std::max(-1.0f, std::min(1.0f, cosine)));
    }
    if (!(Flags & X3DAUDIO_CALCULATE_MATRIX)) {
        return;
    }

    float volume = distanceVolume(distance / pEmitter->CurveDistanceScaler, pEmitter->pVolumeCurve);
    if (pEmitter->pCone != nullptr) {
        volume *= coneVolume(distance, cosine, *pEmitter->pCone);
    }

    // Left handed: right is top x front
    const X3DAUDIO_VECTOR &front = pListener->OrientFront;
    const X3DAUDIO_VECTOR &top = pListener->OrientTop;
    const X3DAUDIO_VECTOR right(top.y * front.z - top.z * front.y, top.z * front.x - top.x * front.z, top.x * front.y - top.y * front.x);

    // Only the plane of the listener's ears counts
    const float x = dot(right, offset);
    const float y = dot(front, offset);
    const float radius = std::sqrt(x * x + y * y);

    float toRight = 0.5f;
    if (radius > 1e-7f) {
        // From the left ear (0) to the right one (1); front and back are the same
        toRight = share(0.5f + std::atan2(x, std::fabs(y)) / X3DAUDIO_PI);
        // Wider towards the listener's top, narrower below
        const float inner = pEmitter->InnerRadius + dot(top, offset) * std::sin(pEmitter->InnerRadiusAngle);
        if (radius < inner) {
            const float opposite = share(0.5f * (1.0f - radius / inner));
            toRight = toRight * (1.0f - opposite) + (1.0f - toRight) * opposite;
        }
        const float closeness = 2.0f * radius / pEmitter->InnerRadius;
        if (closeness < 1.0f) {
            toRight = 0.5f * (1.0f - closeness) + toRight * closeness;
        }
    }

    pDSPSettings->pMatrixCoefficients[0] = (1.0f - toRight) * volume;
    pDSPSettings->pMatrixCoefficients[1] = toRight * volume;
}
