#ifndef RAIL_MONITOR_H
#define RAIL_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

enum { HEARTBEAT_TIMEOUT_MS = 300, ACK_TIMEOUT_MS = 100 };

typedef enum { IDLE, PENDING, ACKED, ACK_TIMEOUT, LINK_LOST } CommandState;

typedef struct {
    bool online;
    uint32_t heartbeat_ms;
    uint32_t command_ms;
    uint32_t sequence;
    CommandState command;
} Monitor;

void update(Monitor *monitor, uint32_t now);
void heartbeat(Monitor *monitor, uint32_t now);
bool request_command(Monitor *monitor, uint32_t now);
void receive_ack(Monitor *monitor, uint32_t now, uint32_t sequence);

#endif
