/*
 * Arma, as far as a voice program can tell: the extension of ACRE2Arma (arma2ts) as it is,
 * called once a frame as addons/sys_io does. native.py builds it.
 *
 *   arma.exe                    what comes in on stdin goes to the plugin, a line a message, with
 *                               "wait <ms>" and "quit" for itself; what the plugin says is on stdout
 *   arma.exe --load <players> <seconds>
 *                               a frame's messages for so many speakers, 16 times a second, and how
 *                               long the answer to a ping behind them takes
 */

#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

extern "C" {
    void __stdcall RVExtension(char *output, int outputSize, const char *function);
}

using Clock = std::chrono::steady_clock;

static bool connected;
static Clock::time_point lastPong, lastPing, nextOpen;

static std::string call(const std::string &function) {
    static char output[10240];
    memset(output, 0, sizeof(output));
    RVExtension(output, sizeof(output), function.c_str());
    return output;
}

static void say(const std::string &text) {
    printf("%s\n", text.c_str());
    fflush(stdout);
}

// sys_io/fnc_server.sqf, fnc_serverReadLoop.sqf and fnc_ping.sqf
static std::vector<std::string> frame() {
    std::vector<std::string> messages;
    const auto now = Clock::now();
    if (!connected) {
        if (now < nextOpen) {
            return messages;
        }
        nextOpen = now + std::chrono::seconds(1);
        connected = call("0ts") == "1";
        if (connected) {
            lastPong = lastPing = now;
            say("* connected");
        }
        return messages;
    }
    for (int i = 0; i <= 50; ++i) {
        const std::string message = call("3");
        if (message == "_JERR_FALSE") {
            say("* pipe error");
            call("1");
            connected = false;
            break;
        } else if (message.empty() || message == "_JERR_NOCONNECT" || message == "_JERR_NULL") {
            break;
        }
        if (message.compare(0, 5, "pong:") == 0) {
            lastPong = now;
        }
        messages.push_back(message);
    }
    if (connected && now - lastPing > std::chrono::seconds(2)) {
        lastPing = now;
        call("2ping:");
        if (now - lastPong > std::chrono::seconds(10)) {
            say("* no pong");
            call("4");
            connected = false;
            nextOpen = now + std::chrono::seconds(2);
        }
    }
    return messages;
}

static int load(const int players, const int seconds) {
    for (int i = 0; (i < 1000) && !connected; ++i) {
        frame();
        Sleep(10);
    }
    if (!connected) {
        return 1;
    }
    std::vector<double> times;
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    char text[512];
    for (int n = 0; Clock::now() < end; ++n) {
        const auto begin = Clock::now();
        for (const std::string &m : frame()) { (void)m; }
        snprintf(text, sizeof(text), "2updateSelf:%.3f,1000,5,0,1,0,0,", 1000 + n * 0.01);
        call(text);
        for (int i = 0; i < players; ++i) {
            snprintf(text, sizeof(text), i % 3 ? "2updateSpeakingData:d,%d,0,0.8,%.3f,1010,5,0,1,0," : "2updateSpeakingData:r,%d,0,2,0.8,0.7,0,0,0,0,0,0.5,0.9,0,1,%.3f,1010,5,", 100 + i, 1000 + n * 0.02);
            call(text);
        }
        call("2ping:");
        for (bool answered = false; !answered;) {
            const std::string message = call("3");
            answered = message.compare(0, 5, "pong:") == 0;
            if (message == "_JERR_FALSE" || Clock::now() - begin > std::chrono::seconds(5)) {
                say("* the plugin is gone");
                return 1;
            }
        }
        lastPong = Clock::now();
        times.push_back(std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
        std::this_thread::sleep_until(begin + std::chrono::microseconds(62500));
    }
    std::sort(times.begin(), times.end());
    printf("%zu frames of %d messages: median %.2f ms, 99 of 100 %.2f ms, longest %.2f ms\n", times.size(), players + 2, times[times.size() / 2], times[times.size() * 99 / 100], times.back());
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && std::string(argv[1]) == "--load") {
        return load(atoi(argv[2]), atoi(argv[3]));
    }

    std::mutex lock;
    std::queue<std::string> lines;
    bool ended = false;
    std::thread([&] {
        std::string line;
        while (std::getline(std::cin, line)) {
            std::lock_guard<std::mutex> guard(lock);
            lines.push(line);
        }
        std::lock_guard<std::mutex> guard(lock);
        ended = true;
    }).detach();

    auto resume = Clock::now();
    for (;;) {
        for (const std::string &message : frame()) {
            say(message);
        }
        {
            std::lock_guard<std::mutex> guard(lock);
            while (connected && !lines.empty() && Clock::now() >= resume) {
                const std::string line = lines.front();
                lines.pop();
                if (line == "quit") {
                    call("1");
                    return 0;
                } else if (line.compare(0, 5, "wait ") == 0) {
                    resume = Clock::now() + std::chrono::milliseconds(atoi(line.c_str() + 5));
                } else {
                    call("2" + line);
                }
            }
            if (ended && lines.empty()) {
                call("1");
                return 0;
            }
        }
        Sleep(16);
    }
}
