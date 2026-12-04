#include "monitor.h"

void update(Monitor *monitor, uint32_t now)
{
    if (monitor->online && now - monitor->heartbeat_ms >= HEARTBEAT_TIMEOUT_MS) {
        monitor->online = false;
        if (monitor->command == PENDING) {
            monitor->command = LINK_LOST;
        }
    } else if (monitor->command == PENDING &&
               now - monitor->command_ms >= ACK_TIMEOUT_MS) {
        monitor->command = ACK_TIMEOUT;
    }
}

void heartbeat(Monitor *monitor, uint32_t now)
{
    update(monitor, now);
    monitor->heartbeat_ms = now;
    monitor->online = true;
}

bool request_command(Monitor *monitor, uint32_t now)
{
    update(monitor, now);
    if (!monitor->online || monitor->command == PENDING) {
        return false;
    }
    ++monitor->sequence;
    monitor->command_ms = now;
    monitor->command = PENDING;
    return true;
}

void receive_ack(Monitor *monitor, uint32_t now, uint32_t sequence)
{
    update(monitor, now);
    if (monitor->online && monitor->command == PENDING &&
        sequence == monitor->sequence) {
        monitor->command = ACKED;
    }
}
