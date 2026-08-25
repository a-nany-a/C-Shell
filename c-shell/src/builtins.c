#include "builtins.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MAX_ARGS 256

void shell_state_init(ShellState *state)
{
    memset(state, 0, sizeof(*state));
    if (getcwd(state->home, sizeof(state->home)) == NULL) snprintf(state->home, sizeof(state->home), ".");
    snprintf(state->frecency_file, sizeof(state->frecency_file), "%s/.cshell_frecency", state->home);
}

int run_builtin(TokenList *tokens, ShellState *state)
{
    char *argv[MAX_ARGS];
    Token *token = tokens->head;
    int argc = 0;
    while (token != NULL){
        if (token->type == TOKEN_SEMI || token->type == TOKEN_AMP) break;
        if (token->type != TOKEN_WORD || argc + 1 >= MAX_ARGS) return 0;
        argv[argc++] = token->value;
        token = token->next;
    }

    if (argc == 0) return 1;
    argv[argc] = NULL;
    if (strcmp(argv[0], "hop") == 0) run_hop(argv, argc, state);
    else if (strcmp(argv[0], "reveal") == 0) run_reveal(argv, argc, state);
    else if (strcmp(argv[0], "peek") == 0) run_peek(argv, argc);
    else if (strcmp(argv[0], "locate") == 0) run_locate(argv, argc);
    else return 0;
    return 1;
}
