#ifndef __linux__
#error "The process adapter is only implemented and validated for Linux"
#endif

#include "bsess.h"
#include "bsess_process.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

bool bs_process_random_bytes(void *data, size_t n)
{
    unsigned char *p = data;
    while (n) {
        ssize_t r = getrandom(p, n, 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return false;
        p += (size_t)r;
        n -= (size_t)r;
    }
    return true;
}

int bs_process_pipe(int fds[2], bool nonblocking)
{
    return pipe2(fds, O_CLOEXEC | (nonblocking ? O_NONBLOCK : 0));
}

const char *bs_process_default_browser_binary(bool chrome)
{
    return chrome ? "google-chrome-stable" : "firefox";
}

const char *bs_process_default_driver_binary(void)
{
    return "geckodriver";
}

char *bs_process_executable_path(const char *binary)
{
    if (strchr(binary, '/')) {
        char *absolute = realpath(binary, NULL);
        if (absolute && access(absolute, X_OK) == 0)
            return absolute;
        free(absolute);
        return NULL;
    }
    const char *path = getenv("PATH");
    char *paths = strdup(path ? path : "/run/current-system/sw/bin:/usr/bin:/bin");
    if (!paths)
        return NULL;
    char *save = NULL, *found = NULL;
    for (char *dir = strtok_r(paths, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
        char *candidate = NULL;
        if (asprintf(&candidate, "%s/%s", dir, binary) < 0)
            candidate = NULL;
        if (candidate && access(candidate, X_OK) == 0) {
            struct stat st;
            if (!stat(candidate, &st) && S_ISREG(st.st_mode))
                found = realpath(candidate, NULL);
        }
        free(candidate);
        if (found)
            break;
    }
    free(paths);
    return found;
}

unsigned long long bs_process_start(pid_t pid, pid_t *group)
{
    char path[64], buf[4096];
    snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    char *p = strrchr(buf, ')');
    if (!p || p[1] != ' ')
        return 0;
    p += 2;
    char *save = NULL, *tok = strtok_r(p, " ", &save);
    for (int field = 3; tok; ++field, tok = strtok_r(NULL, " ", &save)) {
        if (field == 3 && (!strcmp(tok, "Z") || !strcmp(tok, "X")))
            return 0;
        if (field == 5 && group)
            *group = (pid_t)strtol(tok, NULL, 10);
        if (field == 22)
            return strtoull(tok, NULL, 10);
    }
    return 0;
}

bool bs_process_matches(pid_t pid, unsigned long long start, bool group_leader)
{
    pid_t group = 0;
    unsigned long long actual = bs_process_start(pid, &group);
    return actual && actual == start && (!group_leader || group == pid);
}

static pid_t process_parent(pid_t pid)
{
    char path[64], buf[4096];
    snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    char *p = strrchr(buf, ')');
    long parent = 0;
    if (!p || sscanf(p + 1, " %*c %ld", &parent) != 1 || parent <= 0 || parent > INT_MAX)
        return 0;
    return (pid_t)parent;
}

int bs_process_enable_subreaper(void)
{
    return prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0);
}

void bs_process_reap_owned_descendants(void)
{
    /* Subreaping includes crash handlers that deliberately leave the original
     * process group. They are signalled only after becoming our direct child. */
    char path[96];
    snprintf(path, sizeof(path), "/proc/self/task/%ld/children", (long)getpid());
    double until = bs_now() + 3;
    while (bs_now() < until) {
        int status;
        pid_t r;
        do {
            r = waitpid(-1, &status, WNOHANG);
        } while (r > 0 || (r < 0 && errno == EINTR));
        if (r < 0 && errno == ECHILD)
            return;
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            char children[16384];
            ssize_t n = read(fd, children, sizeof(children) - 1);
            close(fd);
            if (n > 0) {
                children[n] = '\0';
                char *save = NULL;
                for (char *p = strtok_r(children, " \n", &save); p;
                     p = strtok_r(NULL, " \n", &save)) {
                    long pid = strtol(p, NULL, 10);
                    if (pid <= 1 || pid > INT_MAX)
                        continue;
                    int target = (int)syscall(SYS_pidfd_open, (pid_t)pid, 0);
                    if (target < 0)
                        continue;
                    if (process_parent((pid_t)pid) == getpid())
                        syscall(SYS_pidfd_send_signal, target, SIGKILL, NULL, 0);
                    close(target);
                }
            }
        }
        struct timespec t = {.tv_nsec = 20000000};
        nanosleep(&t, NULL);
    }
}

bs_process_signal_result bs_process_signal_verified(pid_t pid, unsigned long long start,
                                                    bool group_leader, int signal_number)
{
    int pidfd = (int)syscall(SYS_pidfd_open, pid, 0);
    if (pidfd < 0 || !bs_process_matches(pid, start, group_leader)) {
        if (pidfd >= 0)
            close(pidfd);
        return BS_PROCESS_SIGNAL_UNVERIFIED;
    }
    int sent = (int)syscall(SYS_pidfd_send_signal, pidfd, signal_number, NULL, 0);
    close(pidfd);
    return sent ? BS_PROCESS_SIGNAL_FAILED : BS_PROCESS_SIGNAL_SENT;
}
