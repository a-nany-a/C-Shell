TO run first 
cd c-shell
make all
./shell.out

To run docker to execute the implementation for part F

docker run -it --rm \
  --cap-add=SYS_PTRACE \
  --security-opt seccomp=unconfined \
  -v "$PWD:/workspace" \
  ubuntu:24.04

cd /workspace
apt update
apt install -y gcc make

To test spy
sleep 10
ps aux | grep sleep
find the number at the start of sleep
spy number


commands to run mlfq scheduler
make clean
make qemu SCHEDULER=MLFQ | 



Folder structure
.
├── AI usage.pdf
├── c-shell
│   ├── include
│   │   ├── builtins.h
│   │   ├── execute.h
│   │   ├── lexer.h
│   │   ├── parser.h
│   │   └── prompt.h
│   ├── Makefile
│   └── src
│       ├── builtins.c
│       ├── execute.c
│       ├── hop.c
│       ├── lexer.c
│       ├── locate.c
│       ├── main.c
│       ├── parser.c
│       ├── peek.c
│       ├── prompt.c
│       ├── reveal.c
│       ├── snoop.c
│       └── spy.c
├── README.md
└── xv6
    ├── barchart.py
    ├── compare_schedulers.py
    ├── extract_mlfq.py
    ├── extract_stats.py
    ├── fifo_raw.txt
    ├── fifo_stats.csv
    ├── fs 2.img
    ├── kernel
    │   ├── bio.c
    │   ├── buf.h
    │   ├── console.c
    │   ├── defs.h
    │   ├── elf.h
    │   ├── entry.S
    │   ├── exec.c
    │   ├── fcntl.h
    │   ├── file.c
    │   ├── file.h
    │   ├── fs.c
    │   ├── fs.h
    │   ├── kalloc.c
    │   ├── kernel 2
    │   ├── kernel.ld
    │   ├── kernelvec.S
    │   ├── log.c
    │   ├── main.c
    │   ├── memlayout.h
    │   ├── param.h
    │   ├── pipe.c
    │   ├── plic.c
    │   ├── printk.c
    │   ├── proc.c
    │   ├── proc.h
    │   ├── riscv.h
    │   ├── sleeplock.c
    │   ├── sleeplock.h
    │   ├── spinlock.c
    │   ├── spinlock.h
    │   ├── start.c
    │   ├── stat.h
    │   ├── string.c
    │   ├── swtch.S
    │   ├── syscall.c
    │   ├── syscall.h
    │   ├── sysfile.c
    │   ├── sysproc.c
    │   ├── trampoline.S
    │   ├── trap.c
    │   ├── types.h
    │   ├── uart.c
    │   ├── virtio_disk.c
    │   ├── virtio.h
    │   ├── vm.c
    │   └── vm.h
    ├── Makefile
    ├── mkfs
    │   ├── mkfs 2
    │   └── mkfs.c
    ├── mlfq_raw.txt
    ├── mlfq_stats.csv
    ├── mlfq_timeline.png
    ├── mlfq_trace.csv
    ├── plot_mlfq.py
    ├── README
    ├── report.md
    ├── rr_raw.txt
    ├── rr_stats.csv
    ├── scheduler_comparison.csv
    ├── scheduler_comparison.png
    ├── schedulertest.c
    └── user
        ├── _cat 2
        ├── _dorphan 2
        ├── _echo 2
        ├── _forktest 2
        ├── _forphan 2
        ├── _forphan 3
        ├── _forphan 4
        ├── _grep 2
        ├── _grind 2
        ├── _grind 3
        ├── _init 2
        ├── _kill 2
        ├── _ln 2
        ├── _logstress 2
        ├── _ls 2
        ├── _mkdir 2
        ├── _rm 2
        ├── _schedulertest 2
        ├── _sh 2
        ├── _sh 3
        ├── _stressfs 2
        ├── _stressfs 3
        ├── _sync 2
        ├── _test 2
        ├── _usertests 2
        ├── _usertests 3
        ├── _wc 2
        ├── _zombie 2
        ├── cat.c
        ├── dorphan.c
        ├── echo.c
        ├── forktest.c
        ├── forphan.c
        ├── grep.c
        ├── grind.c
        ├── init.c
        ├── kill.c
        ├── ln.c
        ├── logstress.c
        ├── ls.c
        ├── mkdir.c
        ├── printf.c
        ├── rm.c
        ├── schedulertest.c
        ├── sh.c
        ├── stressfs.c
        ├── sync.c
        ├── test.c
        ├── ulib.c
        ├── umalloc.c
        ├── user.h
        ├── user.ld
        ├── usertests.c
        ├── usys 2.S
        ├── usys.pl
        ├── wc.c
        └── zombie.c
