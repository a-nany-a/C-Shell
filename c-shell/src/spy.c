#include "builtins.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__

char *file_type(mode_t mode)
{
    if (S_ISREG(mode)) return "REG";
    if (S_ISDIR(mode)) return "DIR";
    if (S_ISCHR(mode)) return "CHR";
    if (S_ISBLK(mode)) return "BLK";
    if (S_ISFIFO(mode)) return "FIFO";
    if (S_ISLNK(mode)) return "LNK";
    return "UNK";
}

void print_entry(pid_t pid, char *fd, char *path)
{
    struct stat info;
    char *type = "UNK";
    if (stat(path, &info) == 0) type = file_type(info.st_mode);
    printf("%ld    %s    %s    %s\n", (long)pid, fd, type, path);
}

int read_process_link(pid_t pid, char *name, char path[], size_t size)
{
    char link_name[PATH_MAX];
    ssize_t length;
    snprintf(link_name, sizeof(link_name), "/proc/%ld/%s", (long)pid, name);
    length = readlink(link_name, path, size - 1);
    if (length < 0) return -1;
    path[length] = '\0';
    return 0;
}

int already_printed(char paths[][PATH_MAX], int count, char *path)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(paths[i], path) == 0) return 1;
    }
    return 0;
}

void print_memory_maps(pid_t pid)
{
    char map_name[PATH_MAX];
    char line[4096];
    char seen[512][PATH_MAX];
    int seen_count = 0;
    FILE *maps;

    snprintf(map_name, sizeof(map_name), "/proc/%ld/maps", (long)pid);
    maps = fopen(map_name, "r");
    if (maps == NULL) return;
    while (fgets(line, sizeof(line), maps) != NULL) {
        char *path = strchr(line, '/');
        if (path != NULL) {
            path[strcspn(path, "\n")] = '\0';
            if (!already_printed(seen, seen_count, path)) {
                print_entry(pid, "mem", path);
                if (seen_count < 512) {
                    strncpy(seen[seen_count], path, PATH_MAX - 1);
                    seen[seen_count][PATH_MAX - 1] = '\0';
                    seen_count++;
                }
            }
        }
    }
    fclose(maps);
}

void print_file_descriptors(pid_t pid)
{
    char directory_name[PATH_MAX];
    DIR *directory;
    struct dirent *entry;

    snprintf(directory_name, sizeof(directory_name), "/proc/%ld/fd", (long)pid);
    directory = opendir(directory_name);
    if (directory == NULL) return;
    while ((entry = readdir(directory)) != NULL) {
        char link_name[PATH_MAX];
        char path[PATH_MAX];
        ssize_t length;
        if (entry->d_name[0] == '.') continue;
        size_t directory_length = strlen(directory_name);
        size_t entry_length = strlen(entry->d_name);
        if (directory_length + 1 + entry_length + 1 > sizeof(link_name))continue;
        memcpy(link_name, directory_name, directory_length);
        link_name[directory_length] = '/';
        memcpy(link_name + directory_length + 1, entry->d_name, entry_length + 1);
        length = readlink(link_name, path, sizeof(path) - 1);
        if (length >= 0) {
            path[length] = '\0';
            print_entry(pid, entry->d_name, path);
        }
    }
    closedir(directory);
}
#endif

void run_spy(char *argv[], int argc)
{
    pid_t pid = getpid();

    if (argc > 2) {
        printf("spy: invalid syntax\n");
        return;
    }
    if (argc == 2) {
        char *end;
        long value = strtol(argv[1], &end, 10);
        if (*argv[1] == '\0' || *end != '\0' || value <= 0) {
            printf("spy: no such process\n");
            return;
        }
        pid = (pid_t)value;
    }

#ifdef __linux__
    {
        char path[PATH_MAX];
        char process_directory[PATH_MAX];
        snprintf(process_directory, sizeof(process_directory), "/proc/%ld", (long)pid);
        if (access(process_directory, F_OK) == -1) {
            printf("spy: no such process\n");
            return;
        }
        printf("PID    FD    TYPE   PATH\n");
        if (read_process_link(pid, "cwd", path, sizeof(path)) == 0) print_entry(pid, "cwd", path);
        if (read_process_link(pid, "exe", path, sizeof(path)) == 0) print_entry(pid, "txt", path);
        print_memory_maps(pid);
        print_file_descriptors(pid);
    }
#else
    (void)pid;
    printf("spy: no such process\n");
#endif
}
