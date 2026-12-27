// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
//
// q20-touchfuzz: tells the kernel how much of a touch position is noise.
//
// The Q10's maXTouch reports a resting finger as positions that go back and forth by a step or two, and the kernel
// driver passes them on (fuzz 0). While a list is being dragged every such step moves it, so it trembles under a
// finger held still. With a fuzz of N the input core drops changes below N/2, and smooths those up to 2N
// (input_defuzz_abs_event); larger movements pass unchanged.
//
//   q20-touchfuzz set N        sets the fuzz of both axes; only for the panel with 1024 steps (the Q10): the
//                              Classic's driver and range are different, and there nothing is changed
//   q20-touchfuzz stat SEC     prints how much a held finger moves. Only sizes of changes, never a position:
//                              positions would show what is typed on the lock screen.
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define PANEL "q20-touchscreen"
#define Q10_MAX 1023

static int open_panel(void)
{
    DIR *dir = opendir("/dev/input");
    struct dirent *entry;

    if (!dir)
        return -1;
    while ((entry = readdir(dir))) {
        char path[300], name[64] = "";
        int fd;

        if (strncmp(entry->d_name, "event", 5))
            continue;
        snprintf(path, sizeof(path), "/dev/input/%s", entry->d_name);
        fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) > 0 && !strcmp(name, PANEL)) {
            closedir(dir);
            return fd;
        }
        close(fd);
    }
    closedir(dir);
    return -1;
}

static int set_fuzz(int fd, int fuzz)
{
    static const int axes[] = {ABS_MT_POSITION_X, ABS_MT_POSITION_Y};

    for (int i = 0; i < 2; i++) {
        struct input_absinfo info;

        if (ioctl(fd, EVIOCGABS(axes[i]), &info) < 0) {
            perror("read axis");
            return 1;
        }
        if (info.maximum != Q10_MAX) {
            printf("range %d: not the Q10's panel, nothing changed\n", info.maximum);
            return 0;
        }
        info.fuzz = fuzz;
        if (ioctl(fd, EVIOCSABS(axes[i]), &info) < 0) {
            perror("set axis");
            return 1;
        }
    }
    printf("fuzz %d\n", fuzz);
    return 0;
}

static int statistics(int fd, int seconds)
{
    static const char *const label[] = {"1", "2", "3", "4", "5-8", "more"};
    int step[6] = {0}, back = 0, last[2] = {-1, -1}, dir[2] = {0, 0}, moves = 0;
    time_t end = time(NULL) + seconds;
    struct input_event ev;

    while (time(NULL) < end) {
        struct pollfd p = {.fd = fd, .events = POLLIN};

        if (poll(&p, 1, 500) <= 0 || read(fd, &ev, sizeof(ev)) != (ssize_t)sizeof(ev))
            continue;
        if (ev.type != EV_ABS)
            continue;
        if (ev.code == ABS_MT_TRACKING_ID) {        // another touch: do not compare across it
            last[0] = last[1] = -1;
            dir[0] = dir[1] = 0;
        } else if (ev.code == ABS_MT_POSITION_X || ev.code == ABS_MT_POSITION_Y) {
            int axis = ev.code == ABS_MT_POSITION_Y;

            if (last[axis] >= 0 && ev.value != last[axis]) {
                int d = ev.value - last[axis], size = abs(d), sign = d > 0 ? 1 : -1;

                step[size <= 4 ? size - 1 : size <= 8 ? 4 : 5]++;
                moves++;
                if (dir[axis] && dir[axis] != sign && size <= 4)
                    back++;
                dir[axis] = sign;
            }
            last[axis] = ev.value;
        }
    }
    printf("changes %d, small ones that turn back %d\n", moves, back);
    for (int i = 0; i < 6; i++)
        printf("  step %s: %d\n", label[i], step[i]);
    return 0;
}

int main(int argc, char **argv)
{
    int fd, value;

    if (argc != 3 || (value = atoi(argv[2])) < 0 || value > 3600 ||
        (strcmp(argv[1], "set") && strcmp(argv[1], "stat"))) {
        fprintf(stderr, "usage: q20-touchfuzz set N | stat SECONDS\n");
        return 2;
    }
    fd = open_panel();
    if (fd < 0) {
        fprintf(stderr, "no " PANEL "\n");
        return 1;
    }
    if (!strcmp(argv[1], "set"))
        return value > 32 ? 2 : set_fuzz(fd, value);
    return statistics(fd, value);
}
