// Starts shells on pseudo-terminals. It is in C, since little is allowed between a fork and an exec.
#define _GNU_SOURCE
#include <time.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <pty.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

// ---- The keeper, which holds terminals open if this app crashes. See keeper.c. ----

static int keeper = -1;
static bool leaves; // The app ends, and what runs goes on without it.

static void tell_keeper(const char *text, int fd) {
	if (keeper < 0) return;
	struct iovec part = {(char *)text, strlen(text)};
	union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } own = {0};
	struct msghdr message = {.msg_iov = &part, .msg_iovlen = 1};
	if (fd >= 0) {
		message.msg_control = own.room, message.msg_controllen = sizeof own.room;
		struct cmsghdr *head = CMSG_FIRSTHDR(&message);
		head->cmsg_level = SOL_SOCKET, head->cmsg_type = SCM_RIGHTS, head->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(head), &fd, sizeof fd);
	}
	sendmsg(keeper, &message, MSG_NOSIGNAL | MSG_DONTWAIT);
}

// Somebody asks the app to end, which is no crash. Only what is allowed in a signal's handler is used here.
static void asked_to_end(int number) {
	if (keeper >= 0 && !leaves) send(keeper, "end", 3, MSG_NOSIGNAL | MSG_DONTWAIT);
	raise(number); // The handler is gone by now, so this ends it.
}

// Connects to the keeper, or starts it. Returns whether there is one.
bool ot_keeper_start(const char *place, const char *program) {
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	if (strlen(place) >= sizeof address.sun_path) return false;
	strcpy(address.sun_path, place);
	for (int it = 0; it < 60; it++) {
		int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
		if (fd < 0) return false;
		if (connect(fd, (struct sockaddr *)&address, sizeof address) == 0) {
			struct timeval patience = {.tv_usec = 300000};
			setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof patience);
			keeper = fd;
			struct sigaction act = {.sa_handler = asked_to_end, .sa_flags = SA_RESETHAND | SA_NODEFER};
			for (const int *number = (const int[]){SIGTERM, SIGINT, SIGHUP, 0}; *number; number++) sigaction(*number, &act, NULL);
			return true;
		}
		close(fd);
		if (it == 0) {
			if (access(program, X_OK) != 0) return false;
			// Its parent ends at once, so that it is nobody's child, and it has a session of its own.
			pid_t pid = fork();
			if (pid == 0) {
				setsid();
				if (fork() != 0) _exit(0);
				int none = open("/dev/null", O_RDWR);
				dup2(none, 0), dup2(none, 1), dup2(none, 2);
				close_range(3, ~0u, 0);
				if (chdir("/") != 0) _exit(1);
				execl(program, program, place, NULL);
				_exit(127);
			}
			if (pid > 0) waitpid(pid, NULL, 0);
		}
		usleep(5000);
	}
	return false;
}

// Asks for the shells of an app that has gone. After that, each call returns one: its process, with its terminal in fd, or 0.
void ot_keeper_ask(void) { tell_keeper("take", -1); }
int ot_keeper_next(int *fd) {
	char text[64], own[CMSG_SPACE(sizeof(int))];
	struct iovec part = {text, sizeof text - 1};
	struct msghdr message = {.msg_iov = &part, .msg_iovlen = 1, .msg_control = own, .msg_controllen = sizeof own};
	ssize_t length = keeper < 0 ? 0 : recvmsg(keeper, &message, MSG_CMSG_CLOEXEC);
	if (length <= 0) return 0;
	text[length] = 0;
	int process = 0;
	struct cmsghdr *head = CMSG_FIRSTHDR(&message);
	if (sscanf(text, "have %d", &process) != 1 || !head || head->cmsg_type != SCM_RIGHTS) return 0;
	memcpy(fd, CMSG_DATA(head), sizeof *fd);
	fcntl(*fd, F_SETFL, fcntl(*fd, F_GETFL) | O_NONBLOCK);
	return process;
}

// The app ends. With `keeps`, what runs in its terminals goes on, and the next one gets it.
void ot_keeper_end(bool keeps) {
	leaves = keeps && keeper >= 0;
	if (!leaves) tell_keeper("end", -1);
}

// Returns the terminal's descriptor, which never blocks, or -1.
int ot_pty_start(const char *file, char *const *arguments, char *const *environment, const char *folder, int columns,
		int rows, int width, int height, int *process) {
	struct winsize size = {.ws_col = columns, .ws_row = rows, .ws_xpixel = width, .ws_ypixel = height};
	int fd;
	pid_t pid = forkpty(&fd, NULL, NULL, &size);
	if (pid < 0) return -1;
	if (pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		for (int it = 1; it < 32; it++) signal(it, SIG_DFL);
		close_range(3, ~0u, 0);
		if (chdir(folder) != 0 && chdir("/") != 0) _exit(126);
		execvpe(file, arguments, environment);
		_exit(127);
	}
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	*process = pid;
	char text[32];
	snprintf(text, sizeof text, "keep %d", pid);
	tell_keeper(text, fd);
	return fd;
}

void ot_pty_resize(int fd, int columns, int rows, int width, int height) {
	struct winsize size = {.ws_col = columns, .ws_row = rows, .ws_xpixel = width, .ws_ypixel = height};
	ioctl(fd, TIOCSWINSZ, &size);
}

// Both return -1 at the end or on an error, and -2 if it would block.
long ot_pty_read(int fd, void *to, unsigned long room) {
	long count = read(fd, to, room);
	if (count > 0) return count;
	return count < 0 && (errno == EAGAIN || errno == EINTR) ? -2 : -1;
}

long ot_pty_write(int fd, const void *from, unsigned long length) {
	long count = write(fd, from, length);
	if (count >= 0) return count;
	return errno == EAGAIN || errno == EINTR ? -2 : -1;
}

// The process that has the keyboard: the shell itself, or what it runs.
int ot_pty_front(int fd) {
	return tcgetpgrp(fd);
}

// A descriptor that can be read once the process has ended, even if others still have the terminal open.
int ot_pty_watch(int process) {
	return syscall(SYS_pidfd_open, process, 0);
}

// How the process ended, as a shell says it, or -1 if it hasn't.
int ot_pty_status(int process) {
	int status;
	pid_t which = waitpid(process, &status, WNOHANG);
	// One that an earlier app has started isn't our child, and how it ended nobody tells us.
	if (which < 0 && errno == ECHILD) return kill(process, 0) == 0 ? -1 : 0;
	if (which != process) return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

void ot_pty_close(int fd, int end, int process) {
	close(fd);
	if (end >= 0) close(end);
	if (leaves) return;
	char text[32];
	snprintf(text, sizeof text, "drop %d", process);
	tell_keeper(text, -1);
	if (process > 0) kill(-process, SIGHUP);
}

// Watches a folder for files that were written, replaced or taken away. fd is one from before, or -1.
int ot_watch_folder(int fd, const char *path) {
	if (fd < 0) fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (fd >= 0) inotify_add_watch(fd, path, IN_CLOSE_WRITE | IN_MOVED_TO | IN_DELETE);
	return fd;
}

int ot_kill(int pid, int signal) {
	return kill(pid, signal);
}

// Whether the terminal doesn't show what is typed, as while a program asks for a password.
int ot_pty_is_silent(int fd) {
	struct termios modes;
	if (tcgetattr(fd, &modes) != 0) return 0;
	return !(modes.c_lflag & ECHO) && (modes.c_lflag & ICANON);
}

// Starts a command that reads and writes through pipes: a coprocess, or a helper. Returns its number. With `in` and `out`
// come the ends for us, which never block. Errors go there too if `all` is true.
int ot_pipe_start(const char *file, char *const *arguments, char *const *environment, const char *folder, bool all, int *in, int *out) {
	int down[2], up[2];
	if (pipe2(down, O_CLOEXEC) != 0) return -1;
	if (pipe2(up, O_CLOEXEC) != 0) {
		close(down[0]), close(down[1]);
		return -1;
	}
	pid_t pid = fork();
	if (pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		for (int it = 1; it < 32; it++) signal(it, SIG_DFL);
		setpgid(0, 0);
		dup2(down[0], 0), dup2(up[1], 1);
		if (all) dup2(up[1], 2);
		close_range(3, ~0u, 0);
		if (chdir(folder) != 0 && chdir("/") != 0) _exit(126);
		execvpe(file, arguments, environment);
		_exit(127);
	}
	close(down[0]), close(up[1]);
	if (pid < 0) {
		close(down[1]), close(up[0]);
		return -1;
	}
	fcntl(down[1], F_SETFL, O_NONBLOCK), fcntl(up[0], F_SETFL, O_NONBLOCK);
	*in = down[1], *out = up[0];
	return pid;
}

void ot_close_fd(int fd) {
	if (fd >= 0) close(fd);
}

/* A time as text, in the user's time zone. Returns how many bytes it has. */
int ot_date(int64_t time, const char *format, char *to, int room)
{
    time_t seconds = (time_t)time;
    struct tm parts;
    if (!localtime_r(&seconds, &parts))
        return 0;
    return (int)strftime(to, (size_t)room, format, &parts);
}
