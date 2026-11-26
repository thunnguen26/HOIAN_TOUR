#include "core/Time.h"

namespace vlt {
namespace {
// A stalled frame (window drag, debugger break) should not produce a huge
// simulation step.
constexpr double kMaxDeltaSeconds = 0.25;
}  // namespace

Time::Time() : m_lastTick(Clock::now()), m_fpsSampleStart(m_lastTick) {}

void Time::tick() {
    const Clock::time_point now = Clock::now();
    const double rawDelta =
        std::chrono::duration<double>(now - m_lastTick).count();
    m_lastTick = now;

    m_deltaSeconds = rawDelta > kMaxDeltaSeconds ? kMaxDeltaSeconds : rawDelta;
    m_elapsedSeconds += m_deltaSeconds;

    ++m_fpsFrameCount;
    const double sampleDuration =
        std::chrono::duration<double>(now - m_fpsSampleStart).count();
    if (sampleDuration >= 3.0) {
        m_fps = static_cast<double>(m_fpsFrameCount) / sampleDuration;
        m_fpsSampleStart = now;
        m_fpsFrameCount = 0;
    }
}

}  // namespace vlt
