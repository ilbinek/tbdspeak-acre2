#pragma once

#include <cstdint>
#include <string>

/*
 * What happens on the pipes, for CNamedPipeServer: see NamedPipeServer.cpp.
 */
namespace acre {
    namespace NamedPipes {
        bool opened(const uint32_t connection, const std::string &listener);
        void closed(const uint32_t connection);
        void received(const uint32_t connection, const unsigned char *const data, const uint32_t length);
        void tick();

        uint64_t countRead();
        uint64_t countWritten();
    }
}
