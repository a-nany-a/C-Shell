#include "builtins.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define BUFFER_SIZE 4096

int nonempty(char *line,int length){
    return length != 0 && !(length == 1 && line[0] == '\n');
}

void forward(FILE *file,int numbered){
    int character,number = 1,has_text = 0;
    while ((character = fgetc(file)) != EOF){
        if (numbered && !has_text && character != '\n'){
            printf("%d ",number++);has_text = 1;}
        if (character == '\n')has_text = 0;
        putchar(character);
    }
}

int count_nonempty_lines(int fd){
    char buffer[BUFFER_SIZE];
    int count = 0,read_count,has_text = 0;
    lseek(fd,0,SEEK_SET);
    while ((read_count = read(fd,buffer,sizeof(buffer))) > 0){
        for (int i = 0;i < read_count;i++){
            if (buffer[i] == '\n'){if (has_text)count++;
                has_text = 0;}
            else has_text = 1;
        }
    }
    if (has_text)count++;
    return count;
}

void print_reversed_line(char *line,int length,int numbered,int *number){
    if (length > 0 && numbered)printf("%d ",(*number)--);
    for (int i = length - 1;i >= 0;i--)putchar(line[i]);
    putchar('\n');
}

void reverse_regular(int fd,int numbered){
    char buffer[BUFFER_SIZE],*line = NULL,*grown;
    int line_length = 0,line_capacity = 0,number = count_nonempty_lines(fd),skip_final_newline = 1;
    off_t remaining = lseek(fd,0,SEEK_END);
    while (remaining > 0){
        int wanted;
        if (remaining > BUFFER_SIZE)wanted = BUFFER_SIZE;
        else wanted = (int)remaining;
        int read_count;
        remaining -= wanted;
        if (lseek(fd,remaining,SEEK_SET) == -1)break;
        read_count = read(fd,buffer,wanted);
        for (int i = read_count - 1;i >= 0;i--){
            if (skip_final_newline && buffer[i] == '\n'){
                skip_final_newline = 0;
                continue;}
            skip_final_newline = 0;
            if (buffer[i] == '\n'){
                print_reversed_line(line,line_length,numbered,&number);
                line_length = 0;
                continue;}
            if (line_length == line_capacity){
                if (line_capacity == 0)line_capacity = 128;
                else line_capacity = line_capacity * 2;
                grown = realloc(line,line_capacity);
                if (grown == NULL){free(line);return;}
                line = grown;
            }
            line[line_length++] = buffer[i];
        }
    }
    if (line_length > 0)print_reversed_line(line,line_length,numbered,&number);
    free(line);
}

void reverse_buffer(FILE *file,int numbered){
    char *data = NULL,*grown;
    int used = 0,capacity = 0,character,number = 0;

    while ((character = fgetc(file)) != EOF){
        if (used == capacity){
            if (capacity == 0)capacity = BUFFER_SIZE;
            else capacity = capacity * 2;
            grown = realloc(data,capacity);
            if (grown == NULL){
                free(data);
                return;}
            data = grown;
        }
        data[used++] = character;
    }
    for (int i = 0;i < used;i++)if ((i == 0 || data[i - 1] == '\n') && data[i] != '\n')number++;
    while (used > 0){
        int end = used,start;
        while (end > 0 && data[end - 1] == '\n')end--;
        used = end;start = used;
        while (start > 0 && data[start - 1] != '\n')start--;
        print_reversed_line(data + start,used - start,numbered,&number);
        if (start == 0)used = 0;
        else used = start - 1;
    }
    free(data);
}

void run_peek(char *argv[],int argc){
    int numbered = 0,backwards = 0,first = 1;
    while (first < argc && argv[first][0] == '-' && argv[first][1] != '\0'){
        for (int i = 1;argv[first][i] != '\0';i++){
            if (argv[first][i] == 'n')numbered = 1;
            else if (argv[first][i] == 'r')backwards = 1;
            else {
                printf("peek: invalid syntax\n");
                return;}
        }
        first++;
    }
    int last;
    if (first == argc)last = argc + 1;
    else last = argc;
    for (int i = first;i < last;i++){
        char *name;
        FILE *file;
        if (first == argc)name = "-";
        else name = argv[i];
        if (strcmp(name,"-") == 0)file = stdin;
        else file = fopen(name,"r");
        struct stat info;
        if (file == NULL){
            printf("peek: no such file or directory\n");
            continue;}
        if (file != stdin && stat(name,&info) == 0 && S_ISDIR(info.st_mode)){
            printf("peek: is a directory\n");fclose(file);
            continue;}
        if (!backwards)forward(file,numbered);
        else if (file != stdin && fstat(fileno(file),&info) == 0 && S_ISREG(info.st_mode))
            reverse_regular(fileno(file),numbered);
        else reverse_buffer(file,numbered);
        if (file != stdin)fclose(file);
    }
}
