#ifndef TASK_LOCK_H
#define TASK_LOCK_H

// Guards data that loop() replaces while the async web task reads it. On the
// ESP32 they are two tasks, possibly on two cores. On the ESP8266 web callbacks
// never run at the same time as loop(), so the lock does nothing there.
//
// Hold it only to copy or assign: not across I/O, a delay or a web response.
// It is not recursive.
#ifdef ESP8266
class TaskMutex
{
public:
    void lock() {}
    void unlock() {}
};
#else
#include <mutex>
using TaskMutex = std::mutex;
#endif

class TaskLock
{
public:
    explicit TaskLock(TaskMutex &mutex) : m_Mutex(mutex) { m_Mutex.lock(); }
    ~TaskLock() { m_Mutex.unlock(); }
    TaskLock(const TaskLock &) = delete;
    TaskLock &operator=(const TaskLock &) = delete;

private:
    TaskMutex &m_Mutex;
};

#endif
