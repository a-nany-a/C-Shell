# xv6 MLFQ Scheduler

## 1. Implementation Summary

The xv6 scheduler was extended with an optional MLFQ scheduling policy. The default xv6 scheduler remains unchanged when SCHEDULER=MLFQ is not specified. When compiled with SCHEDULER=MLFQ, the system uses four priority queues, where queue 0 has the highest priority and queue 3 has the lowest priority.

Each process stores its current MLFQ queue, the number of timer ticks consumed in its current time slice, and a ready queue ordering value used to implement ordering among processes at the same priority. A boost tick field is also maintained to handle the special case where a process is promoted during a timer interrupt.

### Queue configuration

The four queues use the following time slices:

| Queue | Priority | Time slice |
| ----- | -------- | ---------: |
| Q0    | Highest  |     1 tick |
| Q1    |          |    4 ticks |
| Q2    |          |    8 ticks |
| Q3    | Lowest   |   16 ticks |

Newly created processes are initialized in Q0. When a process consumes its complete time slice, it is demoted by 1 queue. A process already in Q3 remains in Q3. Voluntary yielding does not change the process's queue, the process is reinserted at the end of its current ready queue.

The scheduler first selects a process from the highest priority non empty queue. Among processes in the same queue the ready order value is used to select the process that has been waiting the longest. This also provides RR behavior for processes in Q3 because a process receives a new ready order value whenever it is reenqueued.

### Priority preemption

At each timer tick, the running process's MLFQ accounting is updated. If a higher priority runnable process exists, the current process is made runnable and the scheduler is invoked again. This ensures that a higher priority process is preferred over a lower priority process.

### Periodic priority boost

Every 48 timer ticks, all live processes are promoted to Q0. Their current time slice usage is reset. Runnable processes are reinserted into the ready ordering. Processes in UNUSED or ZOMBIE state are excluded from the boost.

### Process lifecycle integration

MLFQ bookkeeping was integrated with process creation, yielding, waking from sleep, and process termination. Newly created and awakened runnable processes receive a ready order value so that the scheduler can select the oldest process within a queue.

## 2. Schedulertest

schedulertest.c is used to check the scheduler. It creates multiple child processes with different CPU and sleeping behavior. The CPU-bound process provides a workload that can consume complete time slices and therefore demonstrate queue demotions, while the sleeping processes demonstrate the interaction between sleeping, waking, and MLFQ queue state.

schedulertest.c was run for sufficiently long periods to observe the periodic priority boost.
The coordinator process is excluded from the measurements. each CSV contains exactly the four forked workload children. All three comparison runs used one CPU so that the policy determines the result.

## 3. MLFQ Queue Transition Plot

The scheduler was instrumented to record queue transitions together with the timer tick and process ID. These observations were converted into a scatter plot.

The x-axis represents elapsed timer ticks, while the y-axis represents the MLFQ queue. Each process is represented using a different marker/color.

The plot demonstrates processes moving from Q0 to lower-priority queues after consuming their time slices. It also shows processes returning to Q0 during the periodic 48-tick priority boost. The transitions therefore provide experimental evidence for both the time-slice demotion rule and the periodic priority-boost rule.

![alt text](mlfq_timeline.png)

### Interpretation

The short burst child (PID 4 in this run) remains near the high priority queues, while the longer running children progress through Q1 and Q2. PIDs 6 and 7 also reach Q3. The dashed line marks the global tick 48 boost, where the active low priority processes return to Q0. The following entries then show them being demoted again as they consume fresh slices. This confirms both preservation of priority across ordinary sleep/wakeup and the periodic reset that prevents long CPU bound jobs from being stranded at low priority. Queue ordering within a level is FIFO by ready time, giving Q3 RR behavior.

## 4. Scheduler Performance Comparison

The same thing was executed using FIFO, RR, and MLFQ scheduling. For every process, arrival time, first execution time, and completion time were recorded. These measurements were used to calculate turnaround, waiting, and response times.

### Calculations

Turnaround time is calculated as:

completion time - arrival time

Response time is calculated as:

first execution time - arrival time

Waiting time represents the time a process spends waiting to receive CPU service.

### Results

| Scheduler | Average Turnaround |  Average Waiting | Average Response |
| --------- | -----------------: | ---------------: | ---------------: |
| FIFO      |              40.00 |            20.75 |             1.75 |
| RR        |              35.50 |            13.00 |             0.75 |
| MLFQ      |              38.75 |            17.25 |             0.75 |

![alt text](scheduler_comparison.png)

## 5. Comparison Discussion

FIFO has the highest average turnaround (40.00 ticks), waiting time (20.75 ticks), and response time (1.75 ticks) for this workload because a later process may wait behind the current CPU burst. RR gives every runnable process a chance at each tick and therefore has the lowest measured turnaround and waiting time here. MLFQ matches RR’s 0.75-tick average response time because all new processes enter Q0 immediately. Its turnaround and waiting time are slightly higher than RR’s in this because the longer jobs are deliberately demoted and repeatedly compete after priority boosts. In return, the MLFQ trace demonstrates preferential treatment of interactive/short burst work and avoids permanent starvation through the 48 tick reset. The exact ranking depends on the process mix, so the measurements should be read together with the fixed 1 CPU workload used here.

## Commands

```sh
#execute schedulertest each time
make clean; make qemu SCHEDULER=FIFO CPUS=1
make clean; make qemu CPUS=1
make clean; make qemu SCHEDULER=MLFQ CPUS=1

python3 extract_stats.py fifo_raw.txt fifo_stats.csv
python3 extract_stats.py rr_raw.txt rr_stats.csv
python3 extract_stats.py mlfq_raw.txt mlfq_stats.csv
python3 extract_mlfq.py mlfq_raw.txt mlfq_trace.csv
python3 plot_mlfq.py
python3 compare_schedulers.py fifo_stats.csv rr_stats.csv mlfq_stats.csv
```

## 6. Conclusion

The xv6 implementation provides an optional 4 level MLFQ scheduler while preserving the original RR scheduler as the default configuration. The implementation includes queue specific time slices, demotion after complete time slices, same queue ordering, priority based scheduling, voluntary yield handling, process creation and wakeup integration, and periodic 48 tick priority boosts. Experimental scheduler traces and performance measurements are used to verify the implementation and compare its behavior with FIFO and RR scheduling.
