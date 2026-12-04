#define _POSIX_C_SOURCE 200809L

#include "monitor.h"
#include <errno.h>
#include <inttypes.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;

static void stop(int signal_number)
{
    (void)signal_number;
    running = 0;
}

static bool parse_id(const char *value, canid_t *id)
{
    char *end;
    errno = 0;
    unsigned long number = strtoul(value, &end, 16);
    if (errno || end == value || *end || number > CAN_SFF_MASK) {
        return false;
    }
    *id = (canid_t)number;
    return true;
}

static uint32_t monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static int bind_can(const char *interface, const struct can_filter *filters)
{
    unsigned index = if_nametoindex(interface);
    if (index == 0) {
        return -1;
    }
    int fd = socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, CAN_RAW);
    if (fd < 0) {
        return -1;
    }
    struct sockaddr_can address = {.can_family = AF_CAN, .can_ifindex = (int)index};
    if (setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FILTER, filters, 3 * sizeof *filters) < 0 ||
        bind(fd, (struct sockaddr *)&address, sizeof address) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

static uint32_t decode_sequence(const struct can_frame *frame)
{
    return (uint32_t)frame->data[0] | ((uint32_t)frame->data[1] << 8) |
           ((uint32_t)frame->data[2] << 16) | ((uint32_t)frame->data[3] << 24);
}

static void report(const Monitor *monitor, const char *event)
{
    static const char *const names[] = {"idle","pending","acked","ack_timeout","link_lost"};
    printf("{\"event\":\"%s\",\"online\":%s,\"command\":\"%s\",\"sequence\":%" PRIu32 "}\n",
           event, monitor->online ? "true" : "false", names[monitor->command], monitor->sequence);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    canid_t heartbeat_id, command_id, ack_id;
    if (argc != 5 || !parse_id(argv[2], &heartbeat_id) ||
        !parse_id(argv[3], &command_id) || !parse_id(argv[4], &ack_id) ||
        heartbeat_id == command_id || heartbeat_id == ack_id || command_id == ack_id) {
        fprintf(stderr, "Usage: %s INTERFACE HEARTBEAT_HEX COMMAND_HEX ACK_HEX\n", argv[0]);
        return EXIT_FAILURE;
    }
    const canid_t mask = CAN_SFF_MASK | CAN_EFF_FLAG | CAN_RTR_FLAG;
    const struct can_filter filters[] = {{heartbeat_id, mask}, {command_id, mask}, {ack_id, mask}};
    int socket_fd = bind_can(argv[1], filters);
    if (socket_fd < 0) {
        perror("SocketCAN");
        return EXIT_FAILURE;
    }
    struct sigaction action = {.sa_handler = stop};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0) {
        perror("sigaction");
        close(socket_fd);
        return EXIT_FAILURE;
    }

    Monitor monitor = {0};
    struct pollfd fd = {.fd = socket_fd, .events = POLLIN};
    int result = EXIT_SUCCESS;
    report(&monitor, "started");
    while (running) {
        int ready = poll(&fd, 1, 20);
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready < 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            fputs("SocketCAN poll failed\n", stderr);
            result = EXIT_FAILURE;
            break;
        }
        uint32_t now = monotonic_ms();
        bool was_online = monitor.online;
        CommandState previous = monitor.command;
        update(&monitor, now);
        if (previous != monitor.command || was_online != monitor.online) {
            report(&monitor, "timeout");
        }
        if (!(fd.revents & POLLIN)) {
            continue;
        }
        struct can_frame frame;
        ssize_t size = read(socket_fd, &frame, sizeof frame);
        if (size < 0 && (errno == EAGAIN || errno == EINTR)) {
            continue;
        }
        if (size < 0) {
            perror("read CAN frame");
            result = EXIT_FAILURE;
            break;
        }
        if (size != sizeof frame) {
            continue;
        }
        if (frame.can_id == heartbeat_id) {
            was_online = monitor.online;
            heartbeat(&monitor, now);
            if (!was_online) {
                report(&monitor, "online");
            }
        } else if (frame.len >= 4 && frame.can_id == command_id) {
            if (request_command(&monitor, now)) {
                monitor.sequence = decode_sequence(&frame);
                report(&monitor, "command");
            }
        } else if (frame.len >= 4 && frame.can_id == ack_id && monitor.command == PENDING) {
            receive_ack(&monitor, now, decode_sequence(&frame));
            if (monitor.command == ACKED) {
                report(&monitor, "ack");
            }
        }
    }
    close(socket_fd);
    return result;
}
