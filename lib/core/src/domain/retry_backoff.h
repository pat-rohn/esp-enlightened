#ifndef RETRY_BACKOFF_H
#define RETRY_BACKOFF_H

#include <stdint.h>

#include "deadline.h"

namespace timing
{
    // Spaces out retries of something that keeps failing (a broker, a
    // server, a bus). The first failure pauses `minMs`, each further one
    // doubles the pause up to `maxMs`; a success starts over. Times are
    // millis() values and survive the rollover.
    class RetryBackoff
    {
    public:
        RetryBackoff(uint32_t minMs, uint32_t maxMs)
            : m_MinMs(minMs), m_MaxMs(maxMs < minMs ? minMs : maxMs),
              m_DelayMs(0), m_NextTry(0), m_Failures(0)
        {
        }

        // True when no pause is running: never failed, succeeded since,
        // or the pause after the last failure is over.
        bool ready(uint32_t now) const
        {
            return m_Failures == 0 || deadlineReached(now, m_NextTry);
        }

        void fail(uint32_t now)
        {
            if (m_DelayMs < m_MinMs)
            {
                m_DelayMs = m_MinMs;
            }
            else
            {
                m_DelayMs = m_DelayMs >= m_MaxMs / 2 ? m_MaxMs : m_DelayMs * 2;
            }
            m_NextTry = now + m_DelayMs;
            if (m_Failures < UINT32_MAX)
            {
                ++m_Failures;
            }
        }

        void succeed()
        {
            m_DelayMs = 0;
            m_Failures = 0;
        }

        // The pause after the last failure, 0 after a success.
        uint32_t delayMs() const { return m_DelayMs; }
        // Failures since the last success.
        uint32_t failures() const { return m_Failures; }

    private:
        uint32_t m_MinMs;
        uint32_t m_MaxMs;
        uint32_t m_DelayMs;
        uint32_t m_NextTry;
        uint32_t m_Failures;
    };
}

#endif
