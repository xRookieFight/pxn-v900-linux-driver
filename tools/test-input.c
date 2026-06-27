// SPDX-License-Identifier: GPL-2.0
/*
 * test-input - read a PXN V900 input event device and print live axis values.
 *
 * Usage: ./test-input [/dev/input/eventX]
 *
 * With no argument it scans /dev/input/event* and picks the first device whose
 * name matches the wheel.
 */

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define WHEEL_NAME_HINT "PXN"

struct axis_state {
	int steering;
	int throttle;
	int brake;
};

static int open_by_path(const char *path)
{
	int fd = open(path, O_RDONLY);

	if (fd < 0) {
		perror(path);
		return -1;
	}

	return fd;
}

static int find_device(char *out, size_t out_len)
{
	struct dirent *de;
	DIR *d = opendir("/dev/input");

	if (!d) {
		perror("/dev/input");
		return -1;
	}

	while ((de = readdir(d))) {
		char path[512];
		char name[256] = "";
		int fd;

		if (strncmp(de->d_name, "event", 5) != 0)
			continue;

		snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
		fd = open(path, O_RDONLY);
		if (fd < 0)
			continue;

		if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 &&
		    strstr(name, WHEEL_NAME_HINT)) {
			snprintf(out, out_len, "%s", path);
			close(fd);
			closedir(d);
			return 0;
		}
		close(fd);
	}

	closedir(d);
	return -1;
}

static void print_state(const struct axis_state *s)
{
	printf("\rsteering=%6d  throttle=%4d  brake=%4d        ",
	       s->steering, s->throttle, s->brake);
	fflush(stdout);
}

int main(int argc, char **argv)
{
	char path[512];
	struct axis_state st = { 0 };
	struct input_event ev;
	int fd;

	if (argc > 1) {
		snprintf(path, sizeof(path), "%s", argv[1]);
	} else if (find_device(path, sizeof(path)) != 0) {
		fprintf(stderr, "no PXN wheel found, pass /dev/input/eventX explicitly\n");
		return 1;
	}

	printf("reading %s\n", path);

	fd = open_by_path(path);
	if (fd < 0)
		return 1;

	for (;;) {
		ssize_t n = read(fd, &ev, sizeof(ev));

		if (n != (ssize_t)sizeof(ev)) {
			perror("read");
			break;
		}

		if (ev.type != EV_ABS)
			continue;

		switch (ev.code) {
		case ABS_X:
			st.steering = ev.value;
			break;
		case ABS_RZ:
			st.throttle = ev.value;
			break;
		case ABS_Z:
			st.brake = ev.value;
			break;
		default:
			continue;
		}

		print_state(&st);
	}

	close(fd);
	return 0;
}
