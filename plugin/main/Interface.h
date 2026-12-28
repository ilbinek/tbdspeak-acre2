#pragma once

#include "tbd_plugin.h"

#include <deque>
#include <map>
#include <string>

class CVoicePlan;

/*
 * What the plugin shows in TBDSpeak: its page in the settings, a line in the main
 * window, and a window to look into it.
 */
class CInterface {
public:
    explicit CInterface(const CVoicePlan &plan) : m_plan(plan) {}

    void onLanguage(const std::string &language);
    void onListener(const std::string &name, const bool waiting, const std::string &error, const std::string &help);
    void onShown(const uint32_t surface, const bool on);
    // A message of the game or to it, for the window
    void onMessage(const char *const direction, const unsigned char *const text, const uint32_t length);

    // Once a second, and when something has changed that is on the page
    void update();
    // People have come or gone: they get a moment to say that they have the plugin
    void setPeopleChanged();

private:
    std::string text(const char *const english) const;
    std::string text(const char *const english, const std::string &value) const;
    std::string listMissing(size_t &missing) const;
    void updateStatus();
    void updateSettings();
    void updateWindow();

    const CVoicePlan &m_plan;
    std::map<std::string, std::string> m_texts;
    std::map<std::string, std::string> m_errors;
    std::string m_help;
    bool m_waiting = false;
    bool m_settingsShown = false;
    bool m_windowShown = false;
    int64_t m_peopleChanged = 0;
    std::string m_status;
    std::deque<std::string> m_messages;
};
