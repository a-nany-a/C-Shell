#include "builtins.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define MAX_ENTRIES 1024

int reveal_is_directory(char *path){
    struct stat info;
    return stat(path,&info) == 0 && S_ISDIR(info.st_mode);
}

void reveal_join_path(char *output,int output_size,char *left,char *right){
    if (left[0] == '\0' || strcmp(left,".") == 0)snprintf(output,output_size,"%s",right);
    else if (left[strlen(left) - 1] == '/')snprintf(output,output_size,"%s%s",left,right);
    else snprintf(output,output_size,"%s/%s",left,right);
}

void reveal_list_directory(char *path,char *prefix,int show_all,int recursive){
    DIR *stream = opendir(path);
    struct dirent *entry;
    char *names[MAX_ENTRIES];
    int count = 0;
    if (stream == NULL)return;
    while ((entry = readdir(stream)) != NULL){
        if ((!show_all && entry->d_name[0] == '.') || strcmp(entry->d_name,".") == 0 || strcmp(entry->d_name,"..") == 0)continue;
        if (count == MAX_ENTRIES)break;
        names[count] = strdup(entry->d_name);
        if (names[count] != NULL)count++;
    }
    closedir(stream);
    for (int i = 0;i < count - 1;i++){
        for (int j = i + 1;j < count;j++){
            if (strcmp(names[i],names[j]) > 0){
                char *temporary = names[i];
                names[i] = names[j];
                names[j] = temporary;
            }
        }
    }
    for (int i = 0;i < count;i++){
        char child[PATH_MAX],displayed[PATH_MAX];
        reveal_join_path(child,sizeof(child),path,names[i]);
        reveal_join_path(displayed,sizeof(displayed),prefix,names[i]);
        if (reveal_is_directory(child))printf("%s/\n",displayed);
        else printf("%s\n",displayed);
        if (recursive && reveal_is_directory(child))reveal_list_directory(child,displayed,show_all,recursive);
        free(names[i]);
    }
}

void run_reveal(char *argv[],int argc,ShellState *state){
    int show_all = 0,recursive = 0;
    char *path = NULL;
    for (int i = 1;i < argc;i++){
        if (argv[i][0] == '-' && argv[i][1] != '\0' && path == NULL){
            for (int j = 1;argv[i][j] != '\0';j++){
                if (argv[i][j] == 'a')show_all = 1;
                else if (argv[i][j] == 't')recursive = 1;
                else {
                    printf("reveal: invalid syntax\n");
                    return;}
            }
        }
        else if (path == NULL)path = argv[i];
        else {
            printf("reveal: invalid syntax\n");
            return;}
    }
    if (path == NULL){
        char cwd[PATH_MAX];
        if (getcwd(cwd,sizeof(cwd)) == NULL)return;
        reveal_list_directory(cwd,"",show_all,recursive);
        return;
    }
    if (strcmp(path,"~") == 0)path = state->home;
    else if (strcmp(path,"-") == 0){
        if (!state->has_previous_directory){
            printf("reveal: no such directory\n");
            return;}
        path = state->previous_directory;
    }
    if (!reveal_is_directory(path)){
       printf("reveal: no such directory\n");
       return;}
    reveal_list_directory(path,"",show_all,recursive);
}
