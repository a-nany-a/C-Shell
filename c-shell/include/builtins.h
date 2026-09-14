#ifndef BUILTINS_H
#define BUILTINS_H
#include <limits.h>
#include "lexer.h"
#include "parser.h"

typedef struct {
    char home[PATH_MAX];
    char previous_directory[PATH_MAX];
    int has_previous_directory;
    char frecency_file[PATH_MAX];
} ShellState;

void shell_state_init(ShellState *state);
void run_hop(char *argv[], int argc, ShellState *state);
void run_reveal(char *argv[], int argc, ShellState *state);
void run_peek(char *argv[], int argc);
void run_locate(char *argv[], int argc);
void run_spy(char *argv[], int argc);
void run_snoop(char *argv[], int argc);

int run_builtin(TokenList *tokens, ShellState *state);// Returns 1 when a builtin was run, and 0 when command is not a builtin

#endif
