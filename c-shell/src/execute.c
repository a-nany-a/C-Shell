#include "execute.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#define MAX_ARGS 256
#define MAX_REDIRECTIONS 64
#define MAX_COMMANDS 64
#define BUFFER_SIZE 4096
#define MAX_JOBS 256

typedef struct {
    char *argv[MAX_ARGS];
    int argc;
    char *input[MAX_REDIRECTIONS];
    int input_count;
    char *output[MAX_REDIRECTIONS];
    int append[MAX_REDIRECTIONS];
    int output_count;
} Command;

typedef struct {
    pid_t pid;
    char name[256];
    int running;
} JobProcess;

typedef struct {
    int job_number;
    pid_t pgid;
    char command_line[1025];
    JobProcess processes[MAX_COMMANDS];
    int process_count;
    int active;
} ShellJob;

static ShellJob jobs[MAX_JOBS];
static int next_job_number = 1;
static int handler_installed = 0;
static pid_t shell_pgid;
static int terminal_fd = STDIN_FILENO;
static volatile sig_atomic_t job_timed_out;
static pid_t timed_job_pgid;

static void timeout_handler(int signal_number)
{
    (void)signal_number;
    job_timed_out = 1;
    if (timed_job_pgid > 0) kill(-timed_job_pgid, SIGTERM);
}

static ShellJob *find_job_number(int number)
{
    for (int i = 0; i < MAX_JOBS; i++) {
        if (jobs[i].active && jobs[i].job_number == number) return &jobs[i];
    }
    return NULL;
}

static ShellJob *find_job_pid(pid_t pid)
{
    for (int i = 0; i < MAX_JOBS; i++) {
        for (int j = 0; jobs[i].active && j < jobs[i].process_count; j++) {
            if (jobs[i].processes[j].pid == pid) return &jobs[i];
        }
    }
    return NULL;
}

static int job_has_running_process(ShellJob *job)
{
    for (int i = 0; i < job->process_count; i++) {
        if (job->processes[i].pid > 0 && job->processes[i].running) return 1;
    }
    return 0;
}

static void update_job_status(pid_t pid, int status, int announce)
{
    ShellJob *job = find_job_pid(pid);
    if (job == NULL) return;
    for (int i = 0; i < job->process_count; i++) {
        if (job->processes[i].pid == pid) {
            if (WIFSTOPPED(status)) job->processes[i].running = 0;
            if (WIFCONTINUED(status)) job->processes[i].running = 1;
            if (WIFEXITED(status) || WIFSIGNALED(status)) job->processes[i].pid = -1;
            break;
        }
    }
    if (!job_has_running_process(job)) {
        int stopped = 0;
        for (int i = 0; i < job->process_count; i++) {
            if (job->processes[i].pid > 0) stopped = 1;
        }
        if (!stopped) {
            if (announce) {
                if (WIFSIGNALED(status)) {
                    printf("\n%s with pid %ld exited abnormally\n", job->processes[0].name,
                           (long)job->pgid);
                } else {
                    printf("\n%s with pid %ld exited normally\n", job->processes[0].name,
                           (long)job->pgid);
                }
            }
            job->active = 0;
        }
    }
}

static ShellJob *add_job(pid_t pgid, pid_t pids[], Command commands[], int count,
                         const char *command_line)
{
    for (int i = 0; i < MAX_JOBS; i++) {
        if (!jobs[i].active) {
            ShellJob *job = &jobs[i];
            memset(job, 0, sizeof(*job));
            job->job_number = next_job_number;
            next_job_number++;
            job->pgid = pgid;
            job->process_count = count;
            job->active = 1;
            strncpy(job->command_line, command_line, sizeof(job->command_line) - 1);
            for (int j = 0; j < count; j++) {
                job->processes[j].pid = pids[j];
                job->processes[j].running = 1;
                strncpy(job->processes[j].name, commands[j].argv[0],
                        sizeof(job->processes[j].name) - 1);
            }
            return job;
        }
    }
    return NULL;
}

static void command_line_from_tokens(TokenList *tokens, char line[], size_t size)
{
    Token *token = tokens->head;
    size_t used = 0;
    line[0] = '\0';
    while (token != NULL && token->type != TOKEN_SEMI && token->type != TOKEN_AMP) {
        const char *part = token->value;
        if (token->type == TOKEN_PIPE) part = "|";
        else if (token->type == TOKEN_LT) part = "<";
        else if (token->type == TOKEN_GT) part = ">";
        else if (token->type == TOKEN_GTGT) part = ">>";
        if (used > 0 && used + 1 < size) line[used++] = ' ';
        if (part != NULL) {
            size_t length = strlen(part);
            if (length >= size - used) length = size - used - 1;
            memcpy(line + used, part, length);
            used += length;
        }
        line[used] = '\0';
        token = token->next;
    }
}

void sigchld_handler(int signal_number)
{
    int status;
    pid_t pid;

    (void)signal_number;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        update_job_status(pid, status, 1);
        fflush(stdout);
    }
}

int install_sigchld_handler(void)
{
    struct sigaction action;

    if (handler_installed) {
        return 0;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = sigchld_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGCHLD, &action, NULL) == -1) {
        return -1;
    }
    handler_installed = 1;
    return 0;
}

void command_not_found(char *name)
{
    dprintf(STDERR_FILENO,"cshell: command not found (%s)\n", name);
}

int write_all(int fd, char *buffer, int count) //Write all bytes from buffer to fd
{
    int written = 0;
    while(written < count){
        int result = write(fd,buffer + written, count - written);
        if(result < 0)return -1;
        if(result == 0)return -1;
        written += result;
    }
    return 0;
}

void run_program(Command *command)//Execute command If command contains '/' execute directly
{
    char local_path[PATH_MAX];
    char candidate[PATH_MAX];
    char *command_name = command->argv[0];
    int search_path_only = 0;

    if (strchr(command_name, '/') != NULL) { //If the command contains / treat it as a literal path
        execv(command_name, command->argv);
        command_not_found(command_name);
        _exit(127);
    }

    if (command_name[0] == '%'){ //skip the current-directory search
        search_path_only = 1;
        command_name++;
    }

    if (!search_path_only){  //First search the current directory unless '%' was used.
        int written = snprintf(local_path,sizeof(local_path),"./%s",command_name);
        if (written >= 0 && written < (int)sizeof(local_path)){
            execv(local_path, command->argv);
        }
    }

     char *path_environment = getenv("PATH");

    if (path_environment != NULL) { //Search PATH.
        char *path_copy = strdup(path_environment);
        if (path_copy != NULL){
            char *part = path_copy;
            while (part != NULL){
                char *next = strchr(part, ':');
                if (next != NULL){ *next = '\0';
                    next++;}

                int written;

                if (part[0] == '\0'){
                    written = snprintf(candidate,sizeof(candidate),"./%s",command_name);}
                else{ written = snprintf(candidate,sizeof(candidate),"%s/%s",part,command_name);
                }

                if (written >= 0 && written < (int)sizeof(candidate)) {
                execv(candidate, command->argv);}
                part = next;
            }
            free(path_copy);
        }
    }
    command_not_found(command_name);
    _exit(127);
}

int build_commands(TokenList *tokens,Command commands[],int *count) //Convert the token list for the first command group into command structure
{
     Token *token = tokens->head;
    memset(commands, 0, sizeof(Command) * MAX_COMMANDS);
    *count = 1;
    Command *command = &commands[0];
    while (token != NULL) {
        if (token->type == TOKEN_SEMI || token->type == TOKEN_AMP)break; //Ignore everything after ; or &
        if (token->type == TOKEN_WORD){
            if (command->argc >= MAX_ARGS - 1) return -1;
            command->argv[command->argc] = token->value;
            command->argc++;
            token = token->next;
            continue;
        }

        if (token->type == TOKEN_PIPE) { //Pipe
            if (command->argc == 0)return -1;
            if (*count >= MAX_COMMANDS) return -1;
            command->argv[command->argc] = NULL;
            command = &commands[*count];
            (*count)++;
            token = token->next;
            continue;
        }

        if (token->type == TOKEN_LT || token->type == TOKEN_GT || token->type == TOKEN_GTGT) { //redirection
            TokenType type = token->type; 
            token = token->next;
            if(token == NULL || token->type != TOKEN_WORD)return -1;
            if(type == TOKEN_LT){
                if(command->input_count >= MAX_REDIRECTIONS)return -1;
                command->input[command->input_count] = token->value;
                command->input_count++;
            }
            else {
                if(command->output_count >= MAX_REDIRECTIONS)return -1;
                command->output[command->output_count] =token->value;
                if (type == TOKEN_GTGT){
                    command->append[command->output_count] = 1;
                }
                else{ command->append[command->output_count] = 0;}
                command->output_count++;
            }

            token = token->next;
            continue;
        }
        return -1;
    }

    for (int i = 0; i < *count; i++) { //Every command must contain at least one WORD
        if (commands[i].argc == 0)return -1;
        commands[i].argv[commands[i].argc] = NULL;
    }
    return 0;
}

int check_files(Command commands[], int count)
{
    for (int i = 0; i < count; i++){ //check input files
        for (int j = 0;j < commands[i].input_count;j++) {
            int fd = open(commands[i].input[j], O_RDONLY);
            if (fd == -1){
                dprintf(STDERR_FILENO,"cshell: no such file or directory\n");
                return -1;
            }
            close(fd);
        }
    }

    for (int i = 0; i < count; i++) { //check output files
        for (int j = 0; j < commands[i].output_count;j++) {
            int fd = open(commands[i].output[j],O_WRONLY | O_CREAT, 0644);
            if (fd == -1) {
                dprintf(STDERR_FILENO,"cshell: unable to create file for writing\n");
                return -1;
            }
            close(fd);
        }
    }
    return 0;
}
 void copy_inputs( Command *command, int write_fd)  //read all input redirection files in order and write their contents into write_fd
{
    char buffer[BUFFER_SIZE];
    for (int i = 0; i < command->input_count; i++) {
        int fd = open(command->input[i], O_RDONLY);
        if (fd == -1)_exit(1);
        while (1){
            int bytes_read = read(fd, buffer, sizeof(buffer));
            if (bytes_read < 0){
                close(fd);
                _exit(1);
            }
            if (bytes_read == 0)break;
            if (write_all(write_fd,buffer, bytes_read) == -1) {
                close(fd);
                _exit(1);
            }
        }
        close(fd);
    }
}

void tee_output( Command *command,int read_fd,int next_fd) //copy command output to every output file
{
    char buffer[BUFFER_SIZE];
    int files[MAX_REDIRECTIONS];
    for (int i = 0;i < command->output_count;i++) {
        int flags = O_WRONLY | O_CREAT;

        if (command->append[i]){flags |= O_APPEND;}

        else {flags |= O_TRUNC;}
        files[i] = open(command->output[i],flags, 0644);
        if (files[i] == -1){
            for (int j = 0; j < i; j++) {
                close(files[j]);}
            close(read_fd);
            if (next_fd >= 0){
                close(next_fd);
            }
            _exit(1);
        }
    }

    while (1){
        int bytes_read =read(read_fd, buffer, sizeof(buffer));
        if (bytes_read < 0)break;
        if (bytes_read == 0)break;
        for (int i = 0;i < command->output_count;i++) {
            if (write_all(files[i],buffer,bytes_read) == -1) break;
        }

        if (next_fd >= 0) {
            if (write_all(next_fd,buffer, bytes_read) == -1)break;
        }
    }

    for (int i = 0;i < command->output_count;i++) {close(files[i]); }
    close(read_fd);
    if (next_fd >= 0) {
        close(next_fd);}
}

void close_unused_fds(int pipes[][2],int input_pipes[][2],int tee_pipes[][2],int count,int keep_one,int keep_two)//lose every pipe file descriptor except the descriptor requested to remain open
{
    for (int i = 0; i + 1 < count; i++) {
        if (pipes[i][0] != keep_one &&pipes[i][0] != keep_two) {
            close(pipes[i][0]); }

        if (pipes[i][1] != keep_one &&pipes[i][1] != keep_two) {
            close(pipes[i][1]);}
    }

    for (int i = 0; i < count; i++) {
        if (input_pipes[i][0] >= 0 &&input_pipes[i][0] != keep_one && input_pipes[i][0] != keep_two) {
            close(input_pipes[i][0]);}

        if (input_pipes[i][1] >= 0 &&input_pipes[i][1] != keep_one &&input_pipes[i][1] != keep_two) {
            close(input_pipes[i][1]);}

        if (tee_pipes[i][0] >= 0 &&tee_pipes[i][0] != keep_one && tee_pipes[i][0] != keep_two) {
            close(tee_pipes[i][0]);}

        if (tee_pipes[i][1] >= 0 &&tee_pipes[i][1] != keep_one &&tee_pipes[i][1] != keep_two) {
            close(tee_pipes[i][1]);}
    }
}

void shell_job_control_init(void)
{
    struct sigaction action;

    shell_pgid = getpgrp();
    signal(SIGTTOU, SIG_IGN);
    memset(&action, 0, sizeof(action));
    action.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTSTP, &action, NULL);
}

void shell_cleanup_jobs(void)
{
    for (int i = 0; i < MAX_JOBS; i++) {
        if (jobs[i].active) kill(-jobs[i].pgid, SIGHUP);
    }
}

int shell_has_stopped_jobs(void)
{
    for (int i = 0; i < MAX_JOBS; i++) {
        if (jobs[i].active && !job_has_running_process(&jobs[i])) return 1;
    }
    return 0;
}

void run_activities(void)
{
    for (int number = 1; number < next_job_number; number++) {
        ShellJob *job = find_job_number(number);

        if (job == NULL) {
            continue;
        }

        printf("[%d] pgid %ld\n", job->job_number, (long)job->pgid);

        for (int j = 0; j < job->process_count; j++) {
            JobProcess *process = &job->processes[j];

            if (process->pid > 0) {
                if (process->running) {
                    printf("  %ld %s Running\n",
                           (long)process->pid,
                           process->name);
                } else {
                    printf("  %ld %s Stopped\n",
                           (long)process->pid,
                           process->name);
                }
            }
        }
    }
}

static int read_job_number(const char *text, int *number)
{
    char *end;
    long value;
    if (text[0] != '%') return -1;
    errno = 0;
    value = strtol(text + 1, &end, 10);
    if (errno != 0 || *end != '\0' || value <= 0 || value > INT_MAX) return -1;
    *number = (int)value;
    return 0;
}

static void wait_for_job(ShellJob *job)
{
    int status;
    pid_t pid;
    int stopped = 0;

    while ((pid = waitpid(-job->pgid, &status, WUNTRACED)) > 0) {
        update_job_status(pid, status, 0);
        if (WIFSTOPPED(status)) {
            stopped = 1;
            break;
        }
        if (!job->active) break;
    }
    if (stopped) {
        printf("[%d] + Stopped %s\n", job->job_number, job->command_line);
    }
}

void run_resume(char *argv[], int argc)
{
    int number;
    ShellJob *job;
    unsigned int timeout = 0;

    if (argc != 3 && argc != 5) {
        printf("resume: invalid syntax\n");
        return;
    }
    if (read_job_number(argv[1], &number) == -1 ||
        (strcmp(argv[2], "fg") != 0 && strcmp(argv[2], "bg") != 0)) {
        printf("resume: invalid syntax\n");
        return;
    }
    if (argc == 5) {
        char *end;
        unsigned long value;
        if (strcmp(argv[2], "fg") != 0 || strcmp(argv[3], "--timeout") != 0) {
            printf("resume: invalid syntax\n");
            return;
        }
        errno = 0;
        value = strtoul(argv[4], &end, 10);
        if (errno != 0 || *end != '\0' || value == 0 || value > UINT_MAX) {
            printf("resume: invalid syntax\n");
            return;
        }
        timeout = (unsigned int)value;
    }
    job = find_job_number(number);
    if (job == NULL) {
        printf("resume: no such job\n");
        return;
    }
    kill(-job->pgid, SIGCONT);
    for (int i = 0; i < job->process_count; i++) {
        if (job->processes[i].pid > 0) job->processes[i].running = 1;
    }
    if (strcmp(argv[2], "bg") == 0) {
        printf("[%d] + Running %s\n", job->job_number, job->command_line);
        return;
    }
    printf("%s\n", job->command_line);
    {
        sigset_t set;
        sigset_t old_set;
        sigemptyset(&set);
        sigaddset(&set, SIGCHLD);
        sigprocmask(SIG_BLOCK, &set, &old_set);
    if (isatty(terminal_fd)) tcsetpgrp(terminal_fd, job->pgid);
    if (timeout > 0) {
        struct sigaction action;
        memset(&action, 0, sizeof(action));
        action.sa_handler = timeout_handler;
        sigemptyset(&action.sa_mask);
        sigaction(SIGALRM, &action, NULL);
        job_timed_out = 0;
        timed_job_pgid = job->pgid;
        alarm(timeout);
    }
    wait_for_job(job);
    if (timeout > 0) alarm(0);
    timed_job_pgid = 0;
    if (job_timed_out && job->active) {
        printf("resume: job timed out\n");
        job->active = 0;
    }
    if (isatty(terminal_fd)) tcsetpgrp(terminal_fd, shell_pgid);
        sigprocmask(SIG_SETMASK, &old_set, NULL);
    }
}

void run_ping(char *argv[], int argc)
{
    char *end;
    long signal_number;
    int number;
    ShellJob *job = NULL;
    pid_t target_pid = -1;

    if (argc != 3) {
        printf("ping: invalid syntax\n");
        return;
    }
    errno = 0;
    signal_number = strtol(argv[2], &end, 10);
    if (errno != 0 || *end != '\0' || signal_number < 0) {
        printf("ping: invalid syntax\n");
        return;
    }
    if (argv[1][0] == '%') {
        if (read_job_number(argv[1], &number) == 0) job = find_job_number(number);
        if (job == NULL) {
            printf("ping: no such process found\n");
            return;
        }
        kill(-job->pgid, signal_number % 64);
    } else {
        errno = 0;
        target_pid = (pid_t)strtol(argv[1], &end, 10);
        if (errno != 0 || *end != '\0' || target_pid <= 0 || find_job_pid(target_pid) == NULL) {
            printf("ping: no such process found\n");
            return;
        }
        kill(target_pid, signal_number % 64);
    }
    printf("Sent signal %s to %s\n", argv[2], argv[1]);
}

int execute(TokenList *tokens, int background) //execute first command group
{
    Command commands[MAX_COMMANDS];
    int command_count = 0;
    int pipes[MAX_COMMANDS - 1][2];
    int input_pipes[MAX_COMMANDS][2];
    int tee_pipes[MAX_COMMANDS][2];

    pid_t children[MAX_COMMANDS * 3];
    int child_count = 0;
    pid_t command_pids[MAX_COMMANDS];
    pid_t pgid = 0;
    sigset_t set;
    sigset_t old_set;
    int first_status = 0;
    int command_stopped[MAX_COMMANDS] = {0};
    char command_line[1025];

    if (install_sigchld_handler() == -1) {
        perror("sigaction");
        return 0;
    }

    sigemptyset(&set);
    sigaddset(&set, SIGCHLD);
    sigprocmask(SIG_BLOCK, &set, &old_set);

    for (int i = 0; i < MAX_COMMANDS; i++) {
        command_pids[i] = -1;
    }

    if (build_commands(tokens,commands,&command_count) == -1) {
        dprintf(STDERR_FILENO,"cshell: invalid syntax\n");
                sigprocmask(SIG_SETMASK, &old_set, NULL);
                return 0;}

    command_line_from_tokens(tokens, command_line, sizeof(command_line));

    if (check_files(commands, command_count) == -1) {
        sigprocmask(SIG_SETMASK, &old_set, NULL);
        return 0;
    }

    for (int i = 0;i < command_count;i++) {
        input_pipes[i][0] = -1;
        input_pipes[i][1] = -1;
        tee_pipes[i][0] = -1;
        tee_pipes[i][1] = -1;
    }

    for (int i = 0;i + 1 < command_count; i++) { 
        if (pipe(pipes[i]) == -1){
            perror("pipe");
            for (int j = 0; j < i; j++) { //close pipes
                close(pipes[j][0]);
                close(pipes[j][1]);
            }
            sigprocmask(SIG_SETMASK, &old_set, NULL);
            return 0;
        }
    }

    for (int i = 0; i < command_count;i++){ //create special pipes for input and output redirection
        if (commands[i].input_count > 0) {
            if (pipe(input_pipes[i]) == -1) {
                perror("pipe");
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
                sigprocmask(SIG_SETMASK, &old_set, NULL);
                return 0;
            }
        }

        if (commands[i].output_count > 0) {
            if (pipe(tee_pipes[i]) == -1){
                perror("pipe");
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
                sigprocmask(SIG_SETMASK, &old_set, NULL);
                return 0;}
        }
    }

    for (int i = 0;i < command_count;i++){
        if (commands[i].input_count > 0){
            pid_t pid = fork();
            if (pid == -1){
                perror("fork");
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count,-1,-1);
                for (int j = 0; j < child_count; j++) {
                    waitpid(children[j], NULL, 0);}
                sigprocmask(SIG_SETMASK, &old_set, NULL);
                return 0;
            }

            if (pid == 0) {
                if (pgid == 0) setpgid(0, 0);
                else setpgid(0, pgid);
                signal(SIGINT, SIG_DFL);
                signal(SIGTSTP, SIG_DFL);
                signal(SIGCHLD, SIG_DFL);
                close_unused_fds(pipes, input_pipes,tee_pipes,command_count,input_pipes[i][1], -1);
                copy_inputs(&commands[i],input_pipes[i][1]);
                close(input_pipes[i][1]);
                _exit(0);
            }
            children[child_count] = pid;
            child_count++;
        }

        if (commands[i].output_count > 0) {
            pid_t pid = fork();

            if (pid == -1) {
                perror("fork");
                close_unused_fds(pipes, input_pipes,tee_pipes,command_count,-1,-1);
                for (int j = 0; j < child_count; j++) {
                    waitpid(children[j], NULL, 0);}
                sigprocmask(SIG_SETMASK, &old_set, NULL);
                return 0;
            }

            if (pid == 0) {
                int next_fd = -1;
                if (pgid == 0) setpgid(0, 0);
                else setpgid(0, pgid);
                signal(SIGINT, SIG_DFL);
                signal(SIGTSTP, SIG_DFL);
                signal(SIGCHLD, SIG_DFL);
                if (i + 1 < command_count) {
                    next_fd = pipes[i][1];
                }
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count,tee_pipes[i][0],next_fd);
                tee_output(&commands[i],tee_pipes[i][0], next_fd);
                _exit(0);
            }
            children[child_count] = pid;
            child_count++;
        }

        pid_t pid = fork();  //actual command
        if (pid == -1){
            perror("fork");
            close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
            for (int j = 0; j < child_count; j++){
                waitpid(children[j], NULL, 0);
            }
            sigprocmask(SIG_SETMASK, &old_set, NULL);
            return 0;
        }

        if (pid == 0) {
            int input_fd = -1;
            int output_fd = -1;
            if (pgid == 0) setpgid(0, 0);
            else setpgid(0, pgid);

            /* Restore signals that the shell ignores so children respond normally */
            signal(SIGINT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGCHLD, SIG_DFL);

            if (commands[i].input_count > 0) {
                input_fd = input_pipes[i][0];}
            else if (i > 0) {input_fd = pipes[i - 1][0];}

            if (commands[i].output_count > 0) {
                output_fd = tee_pipes[i][1];}
            else if (i + 1 < command_count) {
                output_fd = pipes[i][1];}

            if (input_fd >= 0) {
                if (dup2(input_fd,STDIN_FILENO) == -1)_exit(1);}
            else if (background) {
                int null_fd = open("/dev/null", O_RDONLY);
                if (null_fd == -1 || dup2(null_fd, STDIN_FILENO) == -1) {
                    _exit(1);
                }
                close(null_fd);
            }

            if (output_fd >= 0) {
                if (dup2(output_fd,
                         STDOUT_FILENO) == -1)_exit(1);
            }

            close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
            run_program(&commands[i]);
            _exit(127);
        }

        if (pgid == 0) pgid = pid;
        setpgid(pid, pgid);
        command_pids[i] = pid;
        children[child_count] = pid;
        child_count++;
    }

    close_unused_fds(pipes,input_pipes,tee_pipes,command_count,-1,-1);

    if (background) {
        ShellJob *job = add_job(pgid, command_pids, commands, command_count, command_line);
        if (job != NULL) printf("[%d] %ld\n", job->job_number, (long)pgid);
        sigprocmask(SIG_SETMASK, &old_set, NULL);
        return 0;
    }

    if (isatty(terminal_fd)) tcsetpgrp(terminal_fd, pgid);
    for (int i = 0; i < child_count;i++){
        int status = 0;
        int waited = 0;
        pid_t result;
        result = waitpid(children[i], &status, WUNTRACED);
        while (result == -1) {
            if (errno != EINTR) break;
            result = waitpid(children[i], &status, WUNTRACED);
        }
        if (result > 0) waited = 1;
        if (waited && children[i] == command_pids[0]) {
            first_status = status;
        }
        if (waited && WIFSTOPPED(status)) {
            for (int j = 0; j < command_count; j++) {
                if (command_pids[j] == children[i]) command_stopped[j] = 1;
            }
        }
    }
    if (isatty(terminal_fd)) tcsetpgrp(terminal_fd, shell_pgid);
    sigprocmask(SIG_SETMASK, &old_set, NULL);

    for (int i = 0; i < command_count; i++) {
        if (command_stopped[i]) {
            ShellJob *job = add_job(pgid, command_pids, commands, command_count, command_line);
            if (job != NULL) {
                for (int j = 0; j < command_count; j++) {
                    if (command_stopped[j]) job->processes[j].running = 0;
                }
                printf("[%d] + Stopped %s\n", job->job_number, job->command_line);
            }
            break;
        }
    }

    if (command_count == 1 && WIFEXITED(first_status) && WEXITSTATUS(first_status) == 127) {
        return -1;
    }
    return 0;
}
