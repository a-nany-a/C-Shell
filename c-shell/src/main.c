#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <limits.h>
#include "prompt.h"
#include "lexer.h"
#include "parser.h"
#include "builtins.h"
#include "execute.h"
#include <string.h>

int main()
{
    char input[1025];
    ShellState state;

    shell_state_init(&state);
    shell_job_control_init();

    TokenList tokens;

    int eof_warning_shown = 0;
    while(1){
        display_prompt(state.home);
        if(fgets(input, sizeof(input), stdin) == NULL){ // take input
            if (errno == EINTR) {
                clearerr(stdin);
                continue;
            }
            if (shell_has_stopped_jobs() && !eof_warning_shown) {
                printf("cshell: there are stopped jobs\n");
                clearerr(stdin);
                eof_warning_shown = 1;
                continue;
            }
            break;
        }

        eof_warning_shown = 0;

        input[strcspn(input, "\n")] = '\0'; //to remove extra line added by fgets

        if (lex_line(input, &tokens) == -1) {
            printf("cshell: invalid syntax\n");
            continue;
        }

        if (parse_line(&tokens)==0) {
            printf("cshell: invalid syntax\n");
            free_tokens(&tokens);
            continue;
        }

        Token *curr = tokens.head;
        while(curr!=NULL){
        Token *end = curr;
        TokenList ptr;
        int flag = 0;
        int background = 0;
        while (end != NULL && end->type != TOKEN_SEMI && end->type != TOKEN_AMP) {
            end = end->next;}
        ptr.head = curr;
        ptr.tail = NULL;
        if (end != NULL && end->type == TOKEN_AMP) {
            background = 1;
        }
        if (!background && run_builtin(&ptr, &state)) {
            flag = 0;
        }
        else {
            flag = execute(&ptr, background);
        }
        if (flag == -1) {break; }
        if (end == NULL) {curr = NULL;}
        else {curr = end->next;}
        }
        free_tokens(&tokens);
    }

    shell_cleanup_jobs();
    return 0;
}
