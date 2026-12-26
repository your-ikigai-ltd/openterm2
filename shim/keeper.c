// Keeps shells alive when openTerm2 crashes: openterm2-keeper SOCKET. A shell ends when nobody has its terminal open any more,
// so this holds each one open too. The next openTerm2 asks for those whose owner has gone. It does nothing else with them.
//
// Messages are text, some with a descriptor. From the app: "keep PROCESS" with a terminal, "drop PROCESS", "end" (let go of
// all of mine) and "take". The answers to "take" are "have PROCESS" with a terminal for each, and then "done".
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define MOST_APPS 64
#define MOST_SHELLS 4096
#define LOOK 5000 // How often it looks whether what it holds is still there, in milliseconds.

static struct { int fd, process, owner; } shells[MOST_SHELLS]; // An owner of -1 has gone.
static int apps[MOST_APPS], app_count, shell_count;

static void let_go(int at) {
	close(shells[at].fd);
	shells[at] = shells[--shell_count];
}

static void send_shell(int to, const char *text, int fd) {
	struct iovec part = {(char *)text, strlen(text)};
	union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } own = {0};
	struct msghdr message = {.msg_iov = &part, .msg_iovlen = 1};
	if (fd >= 0) {
		message.msg_control = own.room, message.msg_controllen = sizeof own.room;
		struct cmsghdr *head = CMSG_FIRSTHDR(&message);
		head->cmsg_level = SOL_SOCKET, head->cmsg_type = SCM_RIGHTS, head->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(head), &fd, sizeof fd);
	}
	sendmsg(to, &message, MSG_NOSIGNAL);
}

// Returns false when the app has gone.
static bool listen_to(int app) {
	char text[64], own[CMSG_SPACE(sizeof(int))];
	struct iovec part = {text, sizeof text - 1};
	struct msghdr message = {.msg_iov = &part, .msg_iovlen = 1, .msg_control = own, .msg_controllen = sizeof own};
	ssize_t length = recvmsg(app, &message, MSG_CMSG_CLOEXEC);
	if (length <= 0) return length < 0 && errno == EINTR;
	text[length] = 0;
	int fd = -1, process = 0;
	struct cmsghdr *head = CMSG_FIRSTHDR(&message);
	if (head && head->cmsg_level == SOL_SOCKET && head->cmsg_type == SCM_RIGHTS) memcpy(&fd, CMSG_DATA(head), sizeof fd);
	if (sscanf(text, "keep %d", &process) == 1 && fd >= 0 && shell_count < MOST_SHELLS) {
		shells[shell_count].fd = fd, shells[shell_count].process = process, shells[shell_count++].owner = app;
		return true;
	}
	if (fd >= 0) close(fd);
	if (sscanf(text, "drop %d", &process) == 1) {
		for (int it = shell_count; it-- > 0;) if (shells[it].process == process && shells[it].owner == app) let_go(it);
	} else if (strcmp(text, "end") == 0) {
		for (int it = shell_count; it-- > 0;) if (shells[it].owner == app) let_go(it);
	} else if (strcmp(text, "take") == 0) {
		for (int it = 0; it < shell_count; it++) {
			if (shells[it].owner != -1) continue;
			char about[32];
			snprintf(about, sizeof about, "have %d", shells[it].process);
			shells[it].owner = app;
			send_shell(app, about, shells[it].fd);
		}
		send_shell(app, "done", -1);
	}
	return true;
}

int main(int count, char **arguments) {
	struct sockaddr_un place = {.sun_family = AF_UNIX};
	if (count != 2 || strlen(arguments[1]) >= sizeof place.sun_path) return 2;
	strcpy(place.sun_path, arguments[1]);
	signal(SIGPIPE, SIG_IGN), signal(SIGHUP, SIG_IGN), signal(SIGINT, SIG_IGN);
	umask(077);
	int door = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
	if (door < 0) return 1;
	if (bind(door, (struct sockaddr *)&place, sizeof place) != 0) {
		// Another one may be there already, or only the socket of one that has gone.
		if (connect(door, (struct sockaddr *)&place, sizeof place) == 0) return 0;
		close(door);
		unlink(place.sun_path);
		door = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
		if (door < 0 || bind(door, (struct sockaddr *)&place, sizeof place) != 0) return 1;
	}
	if (listen(door, 8) != 0) return 1;
	struct stat mine, now;
	stat(place.sun_path, &mine);
	int idle = 0;
	for (;;) {
		struct pollfd all[MOST_APPS + 1] = {{door, POLLIN, 0}};
		for (int it = 0; it < app_count; it++) all[it + 1] = (struct pollfd){apps[it], POLLIN, 0};
		int known = app_count;
		if (poll(all, known + 1, LOOK) < 0 && errno != EINTR) return 1;
		for (int it = known; it-- > 0;) {
			if (!all[it + 1].revents || listen_to(apps[it])) continue;
			// It has ended without a word, so its shells wait for the next one.
			for (int own = 0; own < shell_count; own++) if (shells[own].owner == apps[it]) shells[own].owner = -1;
			close(apps[it]);
			apps[it] = apps[--app_count];
		}
		if (all[0].revents & POLLIN) {
			int app = accept4(door, NULL, NULL, SOCK_CLOEXEC);
			struct ucred who;
			socklen_t size = sizeof who;
			bool is_ours = app >= 0 && getsockopt(app, SOL_SOCKET, SO_PEERCRED, &who, &size) == 0 && who.uid == getuid();
			if (is_ours && app_count < MOST_APPS) apps[app_count++] = app;
			else if (app >= 0) close(app);
		}
		for (int it = shell_count; it-- > 0;) if (kill(shells[it].process, 0) != 0 && errno == ESRCH) let_go(it);
		// The folder goes away when the user has logged out, and then nobody comes back for the shells.
		if (stat(place.sun_path, &now) != 0 || now.st_ino != mine.st_ino) return 0;
		idle = app_count || shell_count ? 0 : idle + 1;
		if (idle > 1) {
			unlink(place.sun_path);
			return 0;
		}
	}
}
