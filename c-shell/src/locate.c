#include "builtins.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int executable(char *path) {
    struct stat info;
    return stat(path, &info) == 0 && !S_ISDIR(info.st_mode) && access(path, X_OK) == 0; 
}
void join(char *out, int size, char *directory, char *name) {
    if (directory[0] && directory[strlen(directory) - 1] == '/')
        snprintf(out, size, "%s%s", directory, name);
    else snprintf(out, size, "%s/%s", directory, name);
}

void run_locate(char *argv[], int argc){
    char *path = getenv("PATH");
    char cwd[PATH_MAX];
    if (argc == 1){ 
        printf("locate: invalid syntax\n");
        return; }
    if (getcwd(cwd, sizeof(cwd)) == NULL) return;
    for (int i = 1; i < argc; i++) {
        char candidate[PATH_MAX], *copy, *part; int found = 0;
        if (path == NULL)copy = strdup("");
        else copy = strdup(path);
        if (copy == NULL) continue;
        join(candidate, sizeof(candidate), cwd, argv[i]);
        if (executable(candidate)) {
            printf("%s\n", candidate);
            found = 1; }
        for (part = copy; part != NULL;){
            char *next = strchr(part, ':');
            if (next != NULL) *next++ = '\0';
            if (part[0])join(candidate, sizeof(candidate), part, argv[i]);
            else join(candidate, sizeof(candidate), cwd, argv[i]);
            if (executable(candidate)) { 
                printf("%s\n", candidate);
                found = 1; 
            } 
            part = next; }
            free(copy);
            if (!found) printf("locate: command not found (%s)\n", argv[i]); }
}
