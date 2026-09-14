#include "builtins.h"
#include "execute.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MAX_ARGS 256

void shell_state_init(ShellState *state)
{
    memset(state, 0, sizeof(*state));

    if (getcwd(state->home, sizeof(state->home)) == NULL)
        snprintf(state->home, sizeof(state->home), ".");

    int written = snprintf(state->frecency_file,
                           sizeof(state->frecency_file),
                           "%s/.cshell_frecency",
                           state->home);

    if (written < 0 || (size_t)written >= sizeof(state->frecency_file))
        state->frecency_file[0] = '\0';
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
    else if (strcmp(argv[0], "activities") == 0) {
        if (argc == 1) run_activities();
        else printf("activities: invalid syntax\n");
    }
    else if (strcmp(argv[0], "resume") == 0) run_resume(argv, argc);
    else if (strcmp(argv[0], "ping") == 0) run_ping(argv, argc);
    else if (strcmp(argv[0], "spy") == 0) run_spy(argv, argc);
    else if (strcmp(argv[0], "snoop") == 0) run_snoop(argv, argc);
    else return 0;
    return 1;
}
