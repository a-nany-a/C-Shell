#include "builtins.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define MAX_FRECENCY 256

typedef struct{
    char path[PATH_MAX];
    int visits;
    long last_visit;
} FrecencyEntry;

int directory(char *path){
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

int load_frecency(ShellState *state,FrecencyEntry entries[]){
    FILE *file = fopen(state->frecency_file,"r");
    int count = 0;
    if (file == NULL)return 0;
    while (count < MAX_FRECENCY && fscanf(file,"%1023[^\t]\t%d\t%ld\n",entries[count].path,&entries[count].visits,&entries[count].last_visit) == 3)count++;
    fclose(file);
    return count;
}

void save_frecency(ShellState *state,FrecencyEntry entries[],int count){
    FILE *file = fopen(state->frecency_file,"w");
    if (file == NULL)return;
    for (int i = 0;i < count;i++)fprintf(file,"%s\t%d\t%ld\n",entries[i].path,entries[i].visits,entries[i].last_visit);
    fclose(file);
}

void record_hop(ShellState *state,char *path){
    FrecencyEntry entries[MAX_FRECENCY];
    int count = load_frecency(state,entries);
    for (int i = 0;i < count;i++){
        if (strcmp(entries[i].path,path) == 0){
            entries[i].visits++;
            entries[i].last_visit = time(NULL);
            save_frecency(state,entries,count);
            return;
        }
    }
    if (count < MAX_FRECENCY){
        snprintf(entries[count].path,sizeof(entries[count].path),"%s",path);
        entries[count].visits = 1;
        entries[count].last_visit = time(NULL);
        count++;
    }
    save_frecency(state,entries,count);
}

int frecency_match(ShellState *state,char *name,char *destination){
    FrecencyEntry entries[MAX_FRECENCY];
    int count = load_frecency(state,entries);
    long best = -1;
    for (int i = 0;i < count;i++){
        long score = entries[i].last_visit + entries[i].visits * 3600L;
        if (strstr(entries[i].path,name) != NULL && directory(entries[i].path) && score > best){
            best = score;
            snprintf(destination,PATH_MAX,"%s",entries[i].path);
        }
    }
    return best >= 0;
}

int hop_one(ShellState *state,char *argument){
    char destination[PATH_MAX],old[PATH_MAX],current[PATH_MAX];
    if (argument == NULL || strcmp(argument,"~") == 0)snprintf(destination,sizeof(destination),"%s",state->home);
    else if (strcmp(argument,".") == 0)return 0;
    else if (strcmp(argument,"-") == 0){
        if (!state->has_previous_directory)return -1;
        snprintf(destination,sizeof(destination),"%s",state->previous_directory);
    }
    else if (directory(argument))snprintf(destination,sizeof(destination),"%s",argument);
    else if (!frecency_match(state,argument,destination))return -1;
    if (getcwd(old,sizeof(old)) == NULL || chdir(destination) == -1 || getcwd(current,sizeof(current)) == NULL)return -1;
    if (strcmp(old,current) == 0)return 0;
    snprintf(state->previous_directory,sizeof(state->previous_directory),"%s",old);
    state->has_previous_directory = 1;
    record_hop(state,current);
    return 0;
}

void run_hop(char *argv[],int argc,ShellState *state){
    if (argc == 1){
        if (hop_one(state,NULL) == -1)printf("hop: no such directory\n");
        return;
    }
    for (int i = 1;i < argc;i++)if (hop_one(state,argv[i]) == -1)printf("hop: no such directory\n");
}
