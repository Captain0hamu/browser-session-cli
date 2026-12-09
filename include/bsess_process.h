#ifndef BSESS_PROCESS_H
#define BSESS_PROCESS_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

/* No fallback to a weaker randomness or process-identity source is permitted. */
bool bs_process_random_bytes(void *data, size_t size);
int bs_process_pipe(int fds[2], bool nonblocking);

/* Platform launch names; explicit CLI/environment overrides belong to the caller. */
const char *bs_process_default_browser_binary(bool chrome);
const char *bs_process_default_driver_binary(void);
/* Allocated canonical executable path, or NULL. Preserves platform PATH policy. */
char *bs_process_executable_path(const char *binary);

/* Returns zero for absent, unreadable, zombie, or dead processes. */
unsigned long long bs_process_start(pid_t pid, pid_t *group);
bool bs_process_matches(pid_t pid, unsigned long long start, bool group_leader);
int bs_process_enable_subreaper(void);
/* Only for the dedicated supervisor: reaps/signals its own direct children. */
void bs_process_reap_owned_descendants(void);

typedef enum {
    BS_PROCESS_SIGNAL_SENT,
    BS_PROCESS_SIGNAL_UNVERIFIED,
    BS_PROCESS_SIGNAL_FAILED
} bs_process_signal_result;

/* Opens a stable process handle, rechecks identity, then signals that handle.
 * Never falls back to signalling a numeric PID. */
bs_process_signal_result bs_process_signal_verified(pid_t pid, unsigned long long start,
                                                    bool group_leader, int signal_number);

#endif
