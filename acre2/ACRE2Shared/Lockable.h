#pragma once
#include "compat.h"

#include <mutex>

#ifdef ACRE_NO_THREADS
class CLockable {
public:
    void lock( void ) {};
    void unlock( void ) {};
};
#else
class CLockable {
private:
    std::recursive_mutex m_lockable_mutex;
public:
    void lock( void ) {
        m_lockable_mutex.lock();
    };

    void unlock( void ) {
        m_lockable_mutex.unlock();
    };
};
#endif
