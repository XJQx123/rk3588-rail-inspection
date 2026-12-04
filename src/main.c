#include "monitor.h"
#include <stdio.h>
#include <stdlib.h>

static void check(bool condition, const char *scenario)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", scenario);
        exit(EXIT_FAILURE);
    }
    printf("PASS: %s\n", scenario);
}

int main(void)
{
    Monitor monitor = {0};
    check(!request_command(&monitor, 0), "offline command rejected");
    heartbeat(&monitor, 10);
    check(request_command(&monitor, 20), "online command accepted");
    check(!request_command(&monitor, 25), "one in-flight command at a time");
    receive_ack(&monitor, 30, monitor.sequence - 1);
    check(monitor.command == PENDING, "stale ACK ignored");
    receive_ack(&monitor, 40, monitor.sequence);
    check(monitor.command == ACKED, "matching ACK accepted");

    check(request_command(&monitor, 50), "next command accepted");
    uint32_t expired = monitor.sequence;
    receive_ack(&monitor, 150, expired);
    check(monitor.command == ACK_TIMEOUT, "late ACK cannot clear timeout");

    check(request_command(&monitor, 290), "command before heartbeat expires");
    update(&monitor, 310);
    check(!monitor.online && monitor.command == LINK_LOST, "heartbeat lost with pending command");
    heartbeat(&monitor, 320);
    check(request_command(&monitor, 321), "command allowed after fresh heartbeat");
    receive_ack(&monitor, 322, expired);
    check(monitor.command == PENDING, "old ACK cannot confirm new command");
    return EXIT_SUCCESS;
}
