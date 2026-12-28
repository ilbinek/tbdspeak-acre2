/*
 * What the sound engine refers to and audio.wasm has no use for or cannot have:
 * the log (there is nowhere to write it), settings from a file (main.wasm sends
 * them), and the parts of the C and C++ libraries that would bring in files and the
 * clock, which TBDSpeak does not give to a module that processes sound.
 */

#include "AcreSettings.h"
#include "Log.h"

#include <cstdlib>
#include <ctime>

// For srand(), see compat/rand.cpp
extern "C" time_t time(time_t *) { return 0; }

// What cannot go on ends the plugin, without a word
extern "C" void abort(void) { __builtin_trap(); }
extern "C" void __cxa_pure_virtual(void) { __builtin_trap(); }
void std::__libcpp_verbose_abort(const char *, ...) noexcept { __builtin_trap(); }

Log *g_Log = nullptr;

size_t Log::Write(const acre::LogLevel, char *, const uint32_t, const char *, ...) {
    return 0;
}

CAcreSettings::CAcreSettings() :
    m_GlobalVolume(1.0f),
    m_PremixGlobalVolume(1.0f),
    m_DisablePosition(false),
    m_DisableMuting(false),
    m_EnableAudioTest(false),
    m_DisableRadioNoise(false),
    m_DisableUnmuteClients(false),
    m_DisableTS3ChannelSwitch(false) {
}

CAcreSettings::~CAcreSettings() {
}
