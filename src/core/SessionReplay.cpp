// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session replay (paced re-send of captured payloads).
#include "core/Session.h"

namespace ioview {

bool Session::replayEntries(const QVector<TrafficEntry> &entries, int intervalMs)
{
    if (!isOpen() || entries.isEmpty())
        return false;
    stopReplay();
    m_replayQueue = entries;
    m_replayIndex = 0;
    m_replaying = true;
    if (intervalMs <= 0) {
        while (m_replayIndex < m_replayQueue.size()) {
            if (!send(m_replayQueue[m_replayIndex++].payload)) {
                stopReplay();
                return false;
            }
        }
        m_replaying = false;
        m_replayQueue.clear();
        return true;
    }
    m_replayTimer.setInterval(intervalMs);
    onReplayTimeout(); // first entry now, the rest paced
    if (m_replaying)
        m_replayTimer.start();
    return true;
}

void Session::stopReplay()
{
    m_replayTimer.stop();
    m_replaying = false;
    m_replayQueue.clear();
    m_replayIndex = 0;
}

void Session::onReplayTimeout()
{
    if (!m_replaying || m_replayIndex >= m_replayQueue.size() || !isOpen()) {
        stopReplay();
        return;
    }
    if (!send(m_replayQueue[m_replayIndex++].payload)) {
        stopReplay();
        return;
    }
    if (m_replayIndex >= m_replayQueue.size())
        stopReplay();
}

} // namespace ioview

