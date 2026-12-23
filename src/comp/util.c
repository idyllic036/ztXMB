#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "server.h"

static struct rlimit old_nofile;

int64_t now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Every client buffer and sync point costs a file descriptor here. */
void raise_fd_limit(void) {
	if (getrlimit(RLIMIT_NOFILE, &old_nofile) != 0) {
		return;
	}
	struct rlimit r = old_nofile;
	r.rlim_cur = r.rlim_max;
	setrlimit(RLIMIT_NOFILE, &r);
}

void child_prepare(void) {
	/* The event loop blocks the signals it reads through signalfd. */
	sigset_t none;
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	signal(SIGPIPE, SIG_DFL);
	if (old_nofile.rlim_max) {
		setrlimit(RLIMIT_NOFILE, &old_nofile);
	}
	setsid();
}

static void child_exec(const char *cmd) {
	child_prepare();
	execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
	_exit(127);
}

/* Child is a session leader; the caller must reap it. */
pid_t spawn_child(const char *cmd) {
	pid_t pid = fork();
	if (pid == 0) {
		child_exec(cmd);
	} else if (pid < 0) {
		wlr_log_errno(WLR_ERROR, "fork failed");
	}
	return pid;
}

void spawn_detached(const char *cmd) {
	if (!cmd || !*cmd) {
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		if (fork() == 0) {
			child_exec(cmd);
		}
		_exit(0);
	} else if (pid < 0) {
		wlr_log_errno(WLR_ERROR, "fork failed");
		return;
	}
	while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {
	}
}
