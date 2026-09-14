#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main()
{
    printf("TEST STARTED\n");

    for(int i = 0; i < 4; i++){
        int pid = fork();

        if(pid == 0){
            printf("Child %d started, pid = %d\n", i, getpid());

            while(1);
        }
    }

    printf("Parent running, pid = %d\n", getpid());

    while(1);
}