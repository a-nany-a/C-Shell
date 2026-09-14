#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

static void
burn(uint64 loops)
{
  volatile uint64 x = 0;

  for (uint64 i = 0; i < loops; i++)
    x = x * 1664525 + i;

  if (x == 0xffffffffffffffffULL)
    printf("%d\n", (int)x);
}

int
main(void)
{
  // Four children have different CPU-burst lengths and different sleep times.
  // The long-running children should move through Q0 -> Q1 -> Q2 -> Q3.
  // The sleeping children exercise voluntary yield/sleep without changing
  // their MLFQ priority.
  static const uint64 burst[4] = {
    3000000ULL,
    6000000ULL,
    12000000ULL,
    24000000ULL
  };
  static const int sleep_ticks[4] = {1, 2, 3, 4};

  for (int child = 0; child < 4; child++) {
    int pid = fork();

    if (pid < 0) {
      printf("schedulertest: fork failed\n");
      exit(1);
    }

    if (pid == 0) {
      for (int round = 0; round < 8; round++) {
        burn(burst[child]);
        pause(sleep_ticks[child]);
      }
      exit(0);
    }
  }

  for (int child = 0; child < 4; child++)
    wait(0);

  printf("schedulertest: done\n");
  exit(0);
}
