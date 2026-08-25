#include <stdio.h>
#include <unistd.h>
#include <limits.h>
#include <pwd.h>
#include <sys/types.h>
#include <string.h>
#include "prompt.h"

void display_prompt(char *home)
{
    char hostname[256]; //computer name
    char cwd[PATH_MAX]; //to store current working directory
    char display_path[PATH_MAX];

    struct passwd *pw = getpwuid(getuid()); //user details

    if (pw == NULL) {
        fprintf(stderr, "getpwuid failed\n");
        return;
    }

    if (gethostname(hostname, sizeof(hostname)) == -1) {
        perror("gethostname");
        return;
    }

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        perror("getcwd");
        return;
    }

    hostname[sizeof(hostname) - 1] = '\0';

    if(strcmp(cwd, home) == 0){
        strcpy(display_path, "~");
    }
    else if(strncmp(cwd, home, strlen(home)) == 0 &&
               cwd[strlen(home)] == '/'){
        snprintf(display_path, sizeof(display_path), "~%s",
                 cwd + strlen(home));
    }
    else{
        strcpy(display_path, cwd);
    }

    printf("<%s@%s:%s> ", pw->pw_name, hostname, display_path);

    fflush(stdout); // to force the prompt to appear immediately
}
