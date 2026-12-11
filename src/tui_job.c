#include "bsess_tui_job.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define TUI_DATA_LIMIT (4u * 1024u * 1024u)
#define TUI_ERROR_LIMIT (16u * 1024u)

static double now(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (double)time.tv_sec + (double)time.tv_nsec / 1e9;
}

void bs_tui_job_init(bs_tui_job *job)
{
    *job = (bs_tui_job){.pid = -1, .output = -1, .diagnostic = -1};
}

static void dispose(bs_tui_job *job)
{
    if (job->output >= 0)
        close(job->output);
    if (job->diagnostic >= 0)
        close(job->diagnostic);
    if (job->data) {
        OPENSSL_cleanse(job->data, job->data_size);
        free(job->data);
    }
    if (job->errors) {
        OPENSSL_cleanse(job->errors, job->error_size);
        free(job->errors);
    }
    bs_tui_job_init(job);
}

/* No other thread/handler may reap the owned child concurrently. A child
 * already reaped by outside code is tolerated: never signal a released PID. */
static bool child_pending(bs_tui_job *job)
{
    pid_t result;
    do {
        result = waitpid(job->pid, NULL, WNOHANG);
    } while (result < 0 && errno == EINTR);
    if (result == 0)
        return true;
    /* Reaped, ECHILD, or unable to establish ownership: fail closed. */
    job->pid = -1;
    return false;
}

void bs_tui_job_cancel(bs_tui_job *job)
{
    if (job->pid > 0 && child_pending(job)) {
        /* Only the unreaped direct child created by start owns this PID. */
        kill(job->pid, SIGTERM);
        double deadline = now() + 0.2;
        while (now() < deadline) {
            pid_t result = waitpid(job->pid, NULL, WNOHANG);
            if (result == job->pid || (result < 0 && errno == ECHILD)) {
                job->pid = -1;
                break;
            }
            if (result < 0 && errno != EINTR) {
                job->pid = -1;
                break;
            }
            (void)poll(NULL, 0, 10);
        }
        if (job->pid > 0 && child_pending(job)) {
            kill(job->pid, SIGKILL);
            while (waitpid(job->pid, NULL, 0) < 0 && errno == EINTR) {
            }
            job->pid = -1;
        }
    }
    dispose(job);
    job->outcome = BS_TUI_JOB_CANCELLED;
}

void bs_tui_job_reset(bs_tui_job *job)
{
    bs_tui_job_cancel(job);
    bs_tui_job_init(job);
}

static bool pipe_open(int descriptors[2])
{
    if (pipe(descriptors))
        return false;
    for (int i = 0; i < 2; ++i) {
        int flags = fcntl(descriptors[i], F_GETFD);
        if (flags < 0 || fcntl(descriptors[i], F_SETFD, flags | FD_CLOEXEC) < 0) {
            close(descriptors[0]);
            close(descriptors[1]);
            return false;
        }
    }
    int flags = fcntl(descriptors[0], F_GETFL);
    if (flags < 0 || fcntl(descriptors[0], F_SETFL, flags | O_NONBLOCK) < 0) {
        close(descriptors[0]);
        close(descriptors[1]);
        return false;
    }
    return true;
}

bool bs_tui_job_start(bs_tui_job *job, const char *executable, char *const argv[],
                     long timeout_ms, const char **message)
{
    *message = "Cannot start the CLI backend.";
    if (job->outcome != BS_TUI_JOB_IDLE)
        return false;
    int output[2], diagnostic[2];
    if (!pipe_open(output)) {
        *message = "Cannot create backend output pipe.";
        return false;
    }
    if (!pipe_open(diagnostic)) {
        close(output[0]);
        close(output[1]);
        *message = "Cannot create backend diagnostic pipe.";
        return false;
    }
    pid_t child = fork();
    if (child == 0) {
        struct sigaction action = {.sa_handler = SIG_DFL};
        sigemptyset(&action.sa_mask);
        const int signals[] = {SIGINT, SIGTERM, SIGHUP, SIGWINCH, SIGPIPE};
        for (size_t i = 0; i < sizeof signals / sizeof signals[0]; ++i)
            sigaction(signals[i], &action, NULL);
        close(output[0]);
        close(diagnostic[0]);
        int input = open("/dev/null", O_RDONLY);
        if (input < 0 || dup2(input, STDIN_FILENO) < 0 || dup2(output[1], STDOUT_FILENO) < 0 ||
            dup2(diagnostic[1], STDERR_FILENO) < 0)
            _exit(126);
        if (input > STDERR_FILENO)
            close(input);
        close(output[1]);
        close(diagnostic[1]);
        execv(executable, argv);
        static const char failure[] =
            "Cannot execute the CLI backend; restart after installation changes.\n";
        ssize_t ignored = write(STDERR_FILENO, failure, sizeof failure - 1);
        (void)ignored;
        _exit(127);
    }
    close(output[1]);
    close(diagnostic[1]);
    if (child < 0) {
        close(output[0]);
        close(diagnostic[0]);
        return false;
    }
    *job = (bs_tui_job){.pid = child,
                       .output = output[0],
                       .diagnostic = diagnostic[0],
                       .deadline = now() + (double)timeout_ms / 1000.0 + 1.0,
                       .outcome = BS_TUI_JOB_RUNNING};
    return true;
}

static bool read_pipe(int *descriptor, char **text, size_t *used, size_t maximum, bool strict)
{
    size_t budget = 65536;
    while (*descriptor >= 0 && budget) {
        char buffer[8192];
        ssize_t size = read(*descriptor, buffer, budget < sizeof buffer ? budget : sizeof buffer);
        if (size < 0) {
            if (errno == EINTR)
                continue;
            return errno == EAGAIN || errno == EWOULDBLOCK;
        }
        if (!size) {
            close(*descriptor);
            *descriptor = -1;
            return true;
        }
        size_t length = (size_t)size;
        budget -= length;
        if (strict && length > maximum - *used) {
            OPENSSL_cleanse(buffer, (size_t)size);
            return false;
        }
        if (length > maximum - *used)
            length = maximum - *used;
        if (length) {
            char *grown = realloc(*text, *used + length + 1);
            if (!grown) {
                OPENSSL_cleanse(buffer, (size_t)size);
                return false;
            }
            *text = grown;
            memcpy(*text + *used, buffer, length);
            *used += length;
            (*text)[*used] = 0;
        }
        OPENSSL_cleanse(buffer, (size_t)size);
    }
    return true;
}

bs_tui_job_outcome bs_tui_job_tick(bs_tui_job *job)
{
    if (job->outcome != BS_TUI_JOB_RUNNING)
        return job->outcome;
    bs_tui_job_outcome failure;
    if (!read_pipe(&job->output, &job->data, &job->data_size, TUI_DATA_LIMIT, true) ||
        !read_pipe(&job->diagnostic, &job->errors, &job->error_size, TUI_ERROR_LIMIT, false)) {
        failure = BS_TUI_JOB_CAPTURE_FAILED;
    } else {
        if (job->pid > 0) {
            pid_t result = waitpid(job->pid, &job->status, WNOHANG);
            if (result == job->pid) {
                job->pid = -1;
                job->exited = true;
            } else if (result < 0 && errno != EINTR) {
                /* Ownership cannot be established after a reap failure. */
                job->pid = -1;
                failure = BS_TUI_JOB_REAP_FAILED;
                goto failed;
            }
        }
        if (job->exited && job->output < 0 && job->diagnostic < 0) {
            job->outcome = BS_TUI_JOB_DONE;
            return job->outcome;
        }
        if (now() < job->deadline)
            return job->outcome;
        failure = BS_TUI_JOB_TIMEOUT;
    }
failed:
    bs_tui_job_cancel(job);
    job->outcome = failure;
    return job->outcome;
}
