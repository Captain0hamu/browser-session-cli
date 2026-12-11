#ifndef BSESS_TUI_JOB_H
#define BSESS_TUI_JOB_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

typedef enum {
    BS_TUI_JOB_IDLE,
    BS_TUI_JOB_RUNNING,
    BS_TUI_JOB_DONE,
    BS_TUI_JOB_CAPTURE_FAILED,
    BS_TUI_JOB_REAP_FAILED,
    BS_TUI_JOB_TIMEOUT,
    BS_TUI_JOB_CANCELLED
} bs_tui_job_outcome;

/* Owned direct child and bounded byte captures, not a request or JSON result.
 * Initialize before use; do not copy or mutate a live job. Fields are readable
 * for polling/capture inspection only. DONE means reaped AND both pipes at EOF,
 * not successful exit, valid JSON, or authenticated metadata. Captures remain
 * owned by the job until reset/cancel; data_size/error_size include embedded NULs.
 * No other thread or signal handler may concurrently reap the owned child. */
typedef struct {
    pid_t pid;
    int output, diagnostic, status;
    char *data, *errors;
    size_t data_size, error_size;
    bool exited;
    double deadline;
    bs_tui_job_outcome outcome;
} bs_tui_job;

/* init is only for new storage. reset also cancels a running job. */
void bs_tui_job_init(bs_tui_job *job);
/* executable/argv are borrowed only during start. An unreset job is rejected
 * without modifying it. On failure no child/descriptors/captures are retained;
 * message receives a static diagnostic. Timeout includes the CLI's 1s grace. */
bool bs_tui_job_start(bs_tui_job *job, const char *executable, char *const argv[],
                     long timeout_ms, const char **message);
/* Each tick reads at most 64 KiB per pipe, then checks reap/EOF/deadline.
 * Failure cancels the child and wipes captures; DONE retains exit status/data. */
bs_tui_job_outcome bs_tui_job_tick(bs_tui_job *job);
/* TERM, up to 200ms, then KILL: only this job's unreaped direct child.
 * Never signals a reaped child or a process group. Wipes all captured bytes. */
void bs_tui_job_cancel(bs_tui_job *job);
void bs_tui_job_reset(bs_tui_job *job);

#endif
