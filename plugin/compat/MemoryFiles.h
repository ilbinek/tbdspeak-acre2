#pragma once

/*
 * Files for ACRE2Core where there are none: acre2.ini and the sounds the game sends.
 * They are kept in memory for as long as the plugin runs; main.wasm puts acre2.ini
 * into TBDSpeak's store.
 */

#include <map>
#include <sstream>
#include <string>

namespace acre {
    class MemoryFiles {
    public:
        static std::map<std::string, std::string> &all() {
            static std::map<std::string, std::string> files;
            return files;
        }
    };

    class ofstream : public std::ostringstream {
    public:
        ofstream() {}
        ofstream(const std::string &path, std::ios::openmode mode) { open(path, mode); }
        ~ofstream() { close(); }

        void open(const std::string &path, std::ios::openmode) {
            m_path = path;
            m_open = true;
        }
        bool is_open() const { return m_open; }
        void close() {
            if (m_open) {
                MemoryFiles::all()[m_path] = str();
                m_open = false;
            }
        }

    private:
        std::string m_path;
        bool m_open = false;
    };

    class ifstream : public std::istringstream {
    public:
        void open(const std::string &path, std::ios::openmode) {
            const auto it = MemoryFiles::all().find(path);
            m_open = it != MemoryFiles::all().end();
            if (m_open) {
                str(it->second);
            }
        }
        bool is_open() const { return m_open; }
        void close() { m_open = false; }

    private:
        bool m_open = false;
    };
}
