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

    TokenList tokens;

    while(1){
        display_prompt(state.home);
        if(fgets(input, sizeof(input), stdin) == NULL){ // take input
            break;
        }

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

        if (!run_builtin(&tokens, &state)) {
            execute(&tokens);
        }
        free_tokens(&tokens);
    }

    return 0;
}
