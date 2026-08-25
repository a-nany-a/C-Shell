#include "execute.h"
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#define MAX_ARGS 256
#define MAX_REDIRECTIONS 64
#define MAX_COMMANDS 64
#define BUFFER_SIZE 4096

typedef struct{
    char *argv[MAX_ARGS];
    int argc;
    char *input[MAX_REDIRECTIONS];
    int input_count;
    char *output[MAX_REDIRECTIONS];
    int append[MAX_REDIRECTIONS];
    int output_count;
} Command;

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

void execute(TokenList *tokens) //execute first command group
{
    Command commands[MAX_COMMANDS];
    int command_count = 0;
    int pipes[MAX_COMMANDS - 1][2];
    int input_pipes[MAX_COMMANDS][2];
    int tee_pipes[MAX_COMMANDS][2];

    pid_t children[MAX_COMMANDS * 3];
    int child_count = 0;

    if (build_commands(tokens,commands,&command_count) == -1) {
        dprintf(STDERR_FILENO,"cshell: invalid syntax\n");
                return;}

    if (check_files(commands, command_count) == -1) {return;}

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
            return;
        }
    }

    for (int i = 0; i < command_count;i++){ //create special pipes for input and output redirection
        if (commands[i].input_count > 0) {
            if (pipe(input_pipes[i]) == -1) {
                perror("pipe");
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
                return;
            }
        }

        if (commands[i].output_count > 0) {
            if (pipe(tee_pipes[i]) == -1){
                perror("pipe");
                close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
                return;}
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
                return;
            }

            if (pid == 0) {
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
                return;
            }

            if (pid == 0) {
                int next_fd = -1;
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
            return;
        }

        if (pid == 0) {
            int input_fd = -1;
            int output_fd = -1;
            if (commands[i].input_count > 0) {
                input_fd = input_pipes[i][0];}
            else if (i > 0) {input_fd = pipes[i - 1][0];}

            if (commands[i].output_count > 0) {
                output_fd = tee_pipes[i][1];}
            else if (i + 1 < command_count) {
                output_fd = pipes[i][1];}

            if (input_fd >= 0) {
                if (dup2(input_fd,STDIN_FILENO) == -1)_exit(1);}

            if (output_fd >= 0) {
                if (dup2(output_fd,
                         STDOUT_FILENO) == -1)_exit(1);
            }

            close_unused_fds(pipes,input_pipes,tee_pipes,command_count, -1,-1);
            run_program(&commands[i]);
            _exit(127);
        }

        children[child_count] = pid;
        child_count++;
    }

    close_unused_fds(pipes,input_pipes,tee_pipes,command_count,-1,-1);

    for (int i = 0; i < child_count;i++){
        while (waitpid(children[i], NULL, 0) == -1)continue;
    }
}
