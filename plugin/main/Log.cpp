#include "Log.h"

#include "tbd_plugin.h"

/*
 * ACRE2's log goes to the plugin's, which TBDSpeak shows with the plugin.
 */

Log *g_Log;

Log::Log(const char *const) {
}

Log::~Log(void) {
}

size_t Log::Write(const acre::LogLevel msgType, char *, const uint32_t, const char *format, ...) {
    char line[1024];
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    tbd_log((msgType == acre::LogLevel::Info) ? TBD_INFO : (msgType >= acre::LogLevel::Error) ? TBD_ERROR : TBD_DEBUG, "%s", line);
    return (length > 0) ? static_cast<size_t>(length) : 0;
}
