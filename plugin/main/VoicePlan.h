#pragma once

#include "compat.h"

#include "Types.h"
#include "VoiceParameters.h"

#include "tbd_plugin.h"

#include <string>

/*
 * How everybody sounds, for TBDSpeak: made from CEngine's speakingList and the sound
 * channels of the players in it, which updateSpeakingData fills as in TeamSpeak. The
 * samples go through the same effects in audio.wasm.
 */
class CVoicePlan {
public:
    // Something may have changed
    void setChanged() { m_changed = true; }
    // Tells TBDSpeak, if something has changed or it has not been told for a while
    void update();
    // Everybody sounds as in any channel again
    void release();

    // Whether something else has the voices, the game integration of TBDSpeak perhaps
    bool isBusy() const { return m_busy; }
    // The paths of the last plan that go through audio.wasm
    uint32_t getVoiceCount() const { return m_voices; }

private:
    void setListener();
    void add(const acre::id_t id);

    bool m_changed = false;
    bool m_taken = false;
    bool m_busy = false;
    int64_t m_last = 0;
    uint32_t m_voices = 0;
    uint32_t m_channels = 0;
    CListenerParameters m_listener = {};
    tbd_plan m_plan = {};
};
