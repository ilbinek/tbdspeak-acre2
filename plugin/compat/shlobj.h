#pragma once

// See Windows.h. The folder of the log: the plugin's goes to TBDSpeak's.
#define CSIDL_LOCAL_APPDATA 0x001c
#define SUCCEEDED(result) ((result) >= 0)

inline long SHGetFolderPath(void *, int, void *, DWORD, char *) { return -1; }
