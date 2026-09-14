#include "builtins.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/uio.h>
#include <asm/ptrace.h>
#include <elf.h>
#include <errno.h>

typedef struct {
    long number;
    int calls;
    long long nanoseconds;
    int order;
} SyscallStat;

char *syscall_name(long number, char buffer[], size_t size)
{
#ifdef __aarch64__
    if (number == 56)  return "openat";
    if (number == 57)  return "close";
    if (number == 63)  return "read";
    if (number == 64)  return "write";
    if (number == 93)  return "exit";
    if (number == 94)  return "exit_group";
    if (number == 101) return "nanosleep";
    if (number == 115) return "clock_nanosleep";
    if (number == 172) return "getpid";
    if (number == 214) return "brk";
    if (number == 215) return "munmap";
    if (number == 220) return "clone";
    if (number == 221) return "execve";
    if (number == 222) return "mmap";
    if (number == 226) return "mprotect";
    if (number == 261) return "prlimit64";
    if (number == 278) return "getrandom";
    if (number == 293) return "rseq";
#else
    if (number == 0)   return "read";
    if (number == 1)   return "write";
    if (number == 2)   return "open";
    if (number == 3)   return "close";
    if (number == 9)   return "mmap";
    if (number == 35)  return "nanosleep";
    if (number == 39)  return "getpid";
    if (number == 56)  return "clone";
    if (number == 57)  return "fork";
    if (number == 59)  return "execve";
    if (number == 60)  return "exit";
    if (number == 231) return "exit_group";
    if (number == 257) return "openat";
#endif

    snprintf(buffer, size, "syscall_%ld", number);
    return buffer;
}

long long elapsed_nanoseconds(struct timespec start, struct timespec end)
{return (end.tv_sec - start.tv_sec) * 1000000000LL + end.tv_nsec - start.tv_nsec;}

int compare_stats( const void *left, const void *right)
{
    const SyscallStat *a = left;
    const SyscallStat *b = right;
    if (a->calls > b->calls) return -1;
    if (a->calls < b->calls) return 1;
    if (a->order < b->order) return -1;
    if (a->order > b->order) return 1;
    return 0;
}

int trace_process(pid_t tracee)
{
    SyscallStat stats[512];
    int stat_count = 0;
    int entering = 1;
    long current_number = -1;
    struct timespec started = {0, 0};
    int status;

    memset(stats, 0, sizeof(stats));
    ptrace(PTRACE_SETOPTIONS, tracee, NULL, PTRACE_O_TRACESYSGOOD);
    ptrace(PTRACE_SYSCALL, tracee, NULL, NULL);
    while (waitpid(tracee, &status, 0) > 0) {
        if (WIFEXITED(status) || WIFSIGNALED(status)) break;
        if (WIFSTOPPED(status) && WSTOPSIG(status) == (SIGTRAP | 0x80)) {
        struct user_pt_regs registers;
        struct iovec iov;
        iov.iov_base = &registers;
        iov.iov_len = sizeof(registers);
            if (ptrace(PTRACE_GETREGSET, tracee, (void *)NT_PRSTATUS, &iov) == 0){
            if (entering) {
            current_number = (long)registers.regs[8];
            clock_gettime(CLOCK_MONOTONIC, &started);}    
            else {
                    struct timespec ended;
                    int index = -1;
                    clock_gettime(CLOCK_MONOTONIC, &ended);
                    for (int i = 0; i < stat_count; i++) {
                        if (stats[i].number == current_number) index = i;
                    }
                    if (index == -1 && stat_count < 512) {
                        index = stat_count;
                        stats[index].number = current_number;
                        stats[index].order = stat_count;
                        stat_count++;
                    }
                    if (index != -1) {
                        stats[index].calls++;
                        stats[index].nanoseconds += elapsed_nanoseconds(started, ended);
                    }
                }
                entering = !entering;
            }
        }
        ptrace(PTRACE_SYSCALL, tracee, NULL, NULL);
    }
    qsort(stats, (size_t)stat_count, sizeof(stats[0]), compare_stats);
    printf("syscall       calls   time\n");
    for (int i = 0; i < stat_count; i++) {
        char unknown[32];
        printf("%-13s %-7d %.3fs\n", syscall_name(stats[i].number, unknown, sizeof(unknown)),
               stats[i].calls, (double)stats[i].nanoseconds / 1000000000.0);
    }
    return status;
}
#endif

void run_snoop(char *argv[], int argc)
{
#ifdef __linux__
    pid_t tracee;
    int status;
    if (argc < 2) {
        printf("snoop: invalid syntax\n");
        return;
    }
    if (strcmp(argv[1], "-p") == 0) {
    char *end;
    long value;
    if (argc != 3) {
        printf("snoop: invalid syntax\n");
        return;
    }
    value = strtol(argv[2], &end, 10);
    if (*end != '\0' || value <= 0 ||
        (kill((pid_t)value, 0) == -1 && errno == ESRCH)) {
        printf("snoop: no such process\n");
        return;
    }
    tracee = (pid_t)value;
    if (ptrace(PTRACE_ATTACH, tracee, NULL, NULL) == -1) {
        printf("snoop: no such process\n");
        return;
    }
    if (waitpid(tracee, &status, 0) == -1) {
        perror("waitpid");
        return;
    }
    if (!WIFSTOPPED(status)) return;
    trace_process(tracee);
}
    else {
        tracee = fork();
        if (tracee == -1) return;
        if (tracee == 0) {
            ptrace(PTRACE_TRACEME, 0, NULL, NULL);
            raise(SIGSTOP);
            execvp(argv[1], &argv[1]);
            _exit(127);
        }
        if (waitpid(tracee, &status, 0) == -1) return;
        status = trace_process(tracee);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 127) printf("snoop: command not found\n");
    }
#else
    (void)argv;
    (void)argc;
    printf("snoop: unavailable on this system\n");
#endif
}
