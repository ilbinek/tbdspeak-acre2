#pragma once

#include "Types.h"
#include "Lockable.h"
#include "Macros.h"

#include <queue>
#include <thread>

template<typename T> class TEntrantWorker : public CLockable {
public:
    TEntrantWorker() {
        this->setRunning(false);
    }
    ~TEntrantWorker() {

    }

    acre::Result startWorker(void) {
        LOCK(this);
        setShuttingDown(false);
        std::queue<T>().swap(m_processQueue); // Clear the queue
#ifndef ACRE_NO_THREADS
        m_workerThread = std::thread(&TEntrantWorker::exWorkerThread, this);
#endif
        setRunning(true);
        UNLOCK(this);
        return acre::Result::ok;
    }

    acre::Result stopWorker(void) {
        setShuttingDown(true);
        setRunning(false);
#ifndef ACRE_NO_THREADS
        if (m_workerThread.joinable()) {
            m_workerThread.join();
        }
#endif
        LOCK(this)
        std::queue<T>().swap(m_processQueue); // Clear the queue
        UNLOCK(this);
        setShuttingDown(false);

        return acre::Result::ok;
    }

#ifdef ACRE_NO_THREADS
    // For whoever calls startWorker() to call after adding to the queue
    acre::Result exWorkerStep() {
        while (!getShuttingDown() && !m_processQueue.empty()) {
            const T item = m_processQueue.front();
            m_processQueue.pop();
            exProcessItem(item);
        }
        return acre::Result::ok;
    }
#else
    acre::Result exWorkerThread() {
        while (!getShuttingDown()) {
            LOCK(this);
            if (!m_processQueue.empty()) {
                const T item = m_processQueue.front();
                m_processQueue.pop();
                exProcessItem(item);
            }
            UNLOCK(this);
            Sleep(1);
        }
        return acre::Result::ok;
    }
#endif

    virtual acre::Result exProcessItem(T) = 0;

    virtual inline void setShuttingDown(const bool value) { m_shuttingDown = value; }
    virtual inline bool getShuttingDown() const { return m_shuttingDown; }
    virtual inline void setRunning(const bool value) { m_running = value; }
    virtual inline bool getRunning() const { return m_running; }

protected:
#ifndef ACRE_NO_THREADS
    std::thread m_workerThread;
#endif
    std::queue<T> m_processQueue;

    bool m_shuttingDown;
    bool m_running;
};
