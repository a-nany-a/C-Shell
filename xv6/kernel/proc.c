#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#ifdef SCHEDULER_MLFQ

static void mlfq_trace(struct proc *p)
{
#ifdef SCHEDULER_STATS
  // Trace the measured workload children only; the schedulertest parent is a
  // coordinator and would otherwise appear as an unrelated extra series.
  if (!p->stats_enabled || !p->stats_report)
    return;
#endif
  printk("MLFQ %d %d %d\n", ticks, p->pid, p->mlfq_queue);
}

#endif

struct cpu cpus[NCPU];

struct proc proc[NPROC];

struct proc *initproc;

int nextpid = 1;
struct spinlock pid_lock;

#ifdef SCHEDULER_MLFQ
static uint mlfq_next_order = 1;
#endif
#ifdef SCHEDULER_FIFO
static uint fifo_next_order = 1;
#endif

#ifdef SCHEDULER_STATS
static void scheduler_stats_enter_ready(struct proc *p)
{
  if (p->stats_enabled)
    p->ready_since = ticks;
}

static void scheduler_stats_start_running(struct proc *p)
{
  if (!p->stats_enabled)
    return;
  if (p->first_run_tick == 0)
    p->first_run_tick = ticks;
  if (ticks >= p->ready_since)
    p->waiting_ticks += ticks - p->ready_since;
}

void scheduler_stats_tick(void)
{
  struct proc *p = myproc();

  if (p == 0)
    return;

  acquire(&p->lock);
  if (p->stats_enabled && p->state == RUNNING)
    p->cpu_ticks++;
  release(&p->lock);
}
#endif

extern void forkret(void);
static void freeproc(struct proc *p);
extern char trampoline[];
struct spinlock wait_lock;

void proc_mapstacks(pagetable_t kpgtbl) // Allocate a page for each process's kernel stack. Map it high in memory, followed by an invalid guard page.
{
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    char *pa = kalloc();
    if (pa == 0)
      panic("kalloc");
    uint64 va = KSTACK((int)(p - proc));
    kvmmap(kpgtbl, va, (uint64)pa, PGSIZE, PTE_R | PTE_W);
  }
}

// initialize the proc table.
void procinit(){
  struct proc *p;
  initlock(&pid_lock, "nextpid");
  initlock(&wait_lock, "wait_lock");
  for (p = proc; p < &proc[NPROC]; p++) {
    initlock(&p->lock, "proc");
    p->state = UNUSED;
    p->kstack = KSTACK((int)(p - proc));
  }
}

// Must be called with interrupts disabled, to prevent race with process being moved to a different CPU.
int cpuid(){
  int id = r_tp();
  return id;
}

struct cpu *mycpu()
{
  int id = cpuid();
  struct cpu *c = &cpus[id];
  return c;
}

// Return the current struct proc *, or zero if none.
struct proc *myproc(void){
  push_off();
  struct cpu *c = mycpu();
  struct proc *p = c->proc;
  pop_off();
  return p;
}

int allocpid(){
  int pid;
  acquire(&pid_lock);
  pid = nextpid;
  nextpid = nextpid + 1;
  release(&pid_lock);
  return pid;
}

#ifdef SCHEDULER_MLFQ
static int mlfq_time_slice(int queue)
{
  if (queue == 0)
    return 1;
  if (queue == 1)
    return 4;
  if (queue == 2)
    return 8;
  return 16;
}

// Record that p has joined the end of its current ready queue.
// This number lets scheduler() choose the oldest process in a queue.
static void mlfq_enqueue(struct proc *p)
{
  p->mlfq_ready_order = mlfq_next_order;
  mlfq_next_order++;
  // The trace records the queue after every runnable-state transition.  This
  // makes a demotion visible at the tick at which it happens.
  mlfq_trace(p);
}

static int mlfq_has_higher_priority_work(int queue)
{
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    if (p->state == RUNNABLE && p->mlfq_queue < queue)
      return 1;
  }
  return 0;
}

// Move every live process to queue 0 once every 48 timer ticks.
void mlfq_priority_boost(uint tick)
{
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->state != UNUSED && p->state != ZOMBIE) {
      p->mlfq_queue = 0;
      p->mlfq_ticks_used = 0;
      p->mlfq_boost_tick = tick;
      if (p->state == RUNNABLE)
        mlfq_enqueue(p);
      else
        mlfq_trace(p);
    }
    release(&p->lock);
  }
}

// Called for each timer interrupt while a process is running.
void mlfq_tick()
{
  struct proc *p = myproc();

  if (p == 0)
    return;

  acquire(&p->lock);
  if (p->state != RUNNING) {
    release(&p->lock);
    return;
  }

  // Record the queue occupied by the process at this timer tick.
  mlfq_trace(p);

  // A process that was boosted on this exact tick starts fresh next tick.
  if (p->mlfq_boost_tick != ticks)
    p->mlfq_ticks_used++;

  if (p->mlfq_ticks_used >= mlfq_time_slice(p->mlfq_queue)) {
    if (p->mlfq_queue < MLFQ_LEVELS - 1)
      p->mlfq_queue++;
    p->mlfq_ticks_used = 0;
    p->state = RUNNABLE;
    mlfq_enqueue(p);
#ifdef SCHEDULER_STATS
    scheduler_stats_enter_ready(p);
#endif
    sched();
    release(&p->lock);
    return;
  }

  // A new higher-priority process may have arrived during this time slice.
  if (mlfq_has_higher_priority_work(p->mlfq_queue)) {
    p->state = RUNNABLE;
    mlfq_enqueue(p);
#ifdef SCHEDULER_STATS
    scheduler_stats_enter_ready(p);
#endif
    sched();
  }
  release(&p->lock);
}
#endif

#ifdef SCHEDULER_FIFO
static void fifo_enqueue(struct proc *p)
{
  p->fifo_ready_order = fifo_next_order;
  fifo_next_order++;
}
#endif

static struct proc *allocproc(void) {
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->state == UNUSED) {goto found;} 
    else {release(&p->lock);}
  }
  return 0;

found:
  p->pid = allocpid();
  p->state = USED;
#ifdef SCHEDULER_MLFQ
  p->mlfq_queue = 0;
  p->mlfq_ticks_used = 0;
  p->mlfq_ready_order = 0;
  p->mlfq_boost_tick = 0;
#endif
#ifdef SCHEDULER_FIFO
  p->fifo_ready_order = 0;
#endif
#ifdef SCHEDULER_STATS
  p->stats_enabled = 0;
  p->stats_report = 0;
  p->arrival_tick = 0;
  p->first_run_tick = 0;
  p->completion_tick = 0;
  p->cpu_ticks = 0;
  p->ready_since = 0;
  p->waiting_ticks = 0;
#endif

  // Allocate a trapframe page.
  if ((p->trapframe = (struct trapframe *)kalloc()) == 0) {
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // An empty user page table.
  p->pagetable = proc_pagetable(p);
  if (p->pagetable == 0) {
    freeproc(p);
    release(&p->lock);
    return 0;
  }
  memset(&p->context, 0, sizeof(p->context));
  p->context.ra = (uint64)forkret;
  p->context.sp = p->kstack + PGSIZE;

  return p;
}

// free a proc structure and the data hanging from it, including user pages. p->lock must be held.
static void freeproc(struct proc *p){
  if (p->trapframe)
    kfree((void *)p->trapframe);
  p->trapframe = 0;
  if (p->pagetable)
    proc_freepagetable(p->pagetable, p->sz);
  p->pagetable = 0;
  p->sz = 0;
  p->pid = 0;
  p->name[0] = 0;
  p->chan = 0;
  p->killed = 0;
  p->xstate = 0;
#ifdef SCHEDULER_MLFQ
  p->mlfq_queue = 0;
  p->mlfq_ticks_used = 0;
  p->mlfq_ready_order = 0;
  p->mlfq_boost_tick = 0;
#endif
#ifdef SCHEDULER_FIFO
  p->fifo_ready_order = 0;
#endif
#ifdef SCHEDULER_STATS
  p->stats_enabled = 0;
  p->stats_report = 0;
  p->arrival_tick = 0;
  p->first_run_tick = 0;
  p->completion_tick = 0;
  p->cpu_ticks = 0;
  p->ready_since = 0;
  p->waiting_ticks = 0;
#endif
  p->state = UNUSED;
}

// Create a user page table for a given process, with no user memory,
// but with trampoline and trapframe pages.
pagetable_t proc_pagetable(struct proc *p){
  pagetable_t pagetable;

  // An empty page table.
  pagetable = uvmcreate();
  if (pagetable == 0)
    return 0;
  if (mappages(pagetable, TRAMPOLINE, PGSIZE, (uint64)trampoline,
               PTE_R | PTE_X) < 0) {
    uvmfree(pagetable, 0);
    return 0;
  }

  // map the trapframe page just below the trampoline page, for trampoline.S.
  if (mappages(pagetable, TRAPFRAME, PGSIZE, (uint64)(p->trapframe),
               PTE_R | PTE_W) < 0) {
    uvmunmap(pagetable, TRAMPOLINE, 1, 0);
    uvmfree(pagetable, 0);
    return 0;
  }

  return pagetable;
}

// Free a process's page table, and free the physical memory it refers to.
void proc_freepagetable(pagetable_t pagetable, uint64 sz){
  uvmunmap(pagetable, TRAMPOLINE, 1, 0);
  uvmunmap(pagetable, TRAPFRAME, 1, 0);
  uvmfree(pagetable, sz);
}

// Set up first user process.
void userinit(){
  struct proc *p;

  p = allocproc();
  initproc = p;

  p->cwd = namei("/");

  p->state = RUNNABLE;
#ifdef SCHEDULER_MLFQ
  mlfq_enqueue(p);
#endif
#ifdef SCHEDULER_FIFO
  fifo_enqueue(p);
#endif
  release(&p->lock);
}

// Grow or shrink user memory by n bytes. Return 0 on success, -1 on failure.
int growproc(int n){
  uint64 sz;
  struct proc *p = myproc();

  sz = p->sz;
  if (n > 0) {
    if (sz + n > TRAPFRAME) {
      return -1;
    }
    if ((sz = uvmalloc(p->pagetable, sz, sz + n, PTE_W)) == 0) {
      return -1;
    }
  } else if (n < 0) {
    sz = uvmdealloc(p->pagetable, sz, sz + n);
  }
  p->sz = sz;
  return 0;
}

// Create a new process, copying the parent. Sets up child kernel stack to return as if from fork() system call.
int kfork(){
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();
  // Allocate process.
  if ((np = allocproc()) == 0) {
    return -1;
  }
  // Copy user memory from parent to child.
  if (uvmcopy(p->pagetable, np->pagetable, p->sz) < 0) {
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  np->sz = p->sz;
  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);
  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;
  // increment reference counts on open file descriptors.
  for (i = 0; i < NOFILE; i++)
    if (p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);

  safestrcpy(np->name, p->name, sizeof(p->name));
  pid = np->pid;
  release(&np->lock);
  acquire(&wait_lock);
  np->parent = p;
  release(&wait_lock);
  acquire(&np->lock);
  np->state = RUNNABLE;
#ifdef SCHEDULER_STATS
  np->stats_enabled = p->stats_enabled;
  // The program that execs schedulertest only launches and waits for the
  // fixed workload.  Report the workload children, not that coordinator.
  np->stats_report = p->stats_enabled;
  if (np->stats_enabled) {
    np->arrival_tick = ticks;
    np->first_run_tick = 0;
    np->completion_tick = 0;
    np->cpu_ticks = 0;
    np->ready_since = ticks;
    np->waiting_ticks = 0;
  }
#endif
#ifdef SCHEDULER_MLFQ
  mlfq_enqueue(np);
#endif
#ifdef SCHEDULER_FIFO
  fifo_enqueue(np);
#endif
#ifdef SCHEDULER_STATS
  scheduler_stats_enter_ready(np);
#endif
  release(&np->lock);

  return pid;
}

// Pass p's abandoned children to init.
// Caller must hold wait_lock.
void reparent(struct proc *p){
  struct proc *pp;

  for (pp = proc; pp < &proc[NPROC]; pp++) {
    if (pp->parent == p) {
      pp->parent = initproc;
      wakeup(initproc);
    }
  }
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait().
void kexit(int status){
  struct proc *p = myproc();

  if (p == initproc)
    panic("init exiting");

  // Close all open files.
  for (int fd = 0; fd < NOFILE; fd++) {
    if (p->ofile[fd]) {
      struct file *f = p->ofile[fd];
      fileclose(f);
      p->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(p->cwd);
  end_op();
  p->cwd = 0;

  acquire(&wait_lock);

  // Give any children to init.
  reparent(p);

  // Parent might be sleeping in wait().
  wakeup(p->parent);

  acquire(&p->lock);

  p->xstate = status;
#ifdef SCHEDULER_STATS
  if (p->stats_enabled && p->stats_report) {
    p->completion_tick = ticks;
    printk("STAT %d %d %d %d %d %d\n",
           p->pid, p->arrival_tick, p->first_run_tick,
           p->completion_tick, p->cpu_ticks, p->waiting_ticks);
  }
#endif
  p->state = ZOMBIE;

  release(&wait_lock);

  // Jump into the scheduler, never to return.
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int kwait(uint64 addr){
  struct proc *pp;
  int havekids, pid;
  struct proc *p = myproc();

  acquire(&wait_lock);

  for (;;) {
    // Scan through table looking for exited children.
    havekids = 0;
    for (pp = proc; pp < &proc[NPROC]; pp++) {
      if (pp->parent == p) {
        // make sure the child isn't still in exit() or swtch().
        acquire(&pp->lock);

        havekids = 1;
        if (pp->state == ZOMBIE) {
          // Found one.
          pid = pp->pid;
          if (addr != 0 &&
              copyout(p->pagetable, p->sz, addr, (char *)&pp->xstate,
                      sizeof(pp->xstate)) < 0) {
            release(&pp->lock);
            release(&wait_lock);
            return -1;
          }
          pp->parent = 0;
          freeproc(pp);
          release(&pp->lock);
          release(&wait_lock);
          return pid;
        }
        release(&pp->lock);
      }
    }

    // No point waiting if we don't have any children.
    if (!havekids || killed(p)) {
      release(&wait_lock);
      return -1;
    }

    // Wait for a child to exit.
    sleep_prepare(p); //DOC: wait-sleep
    release(&wait_lock);
    sleep();
    acquire(&wait_lock);
  }
}

void scheduler(){
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;
  for (;;) {
    intr_on();
    intr_off();

    int found = 0;
#ifdef SCHEDULER_MLFQ
    struct proc *chosen = 0;
    int best_queue = MLFQ_LEVELS;
    uint best_order = 0;

    for (p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if (p->state == RUNNABLE) {
        if (p->mlfq_queue < best_queue) {
          chosen = p;
          best_queue = p->mlfq_queue;
          best_order = p->mlfq_ready_order;
        } else if (p->mlfq_queue == best_queue &&
                   (chosen == 0 || p->mlfq_ready_order < best_order)) {
          chosen = p;
          best_order = p->mlfq_ready_order;
        }
      }
      release(&p->lock);
    }

    if (chosen != 0) {
      acquire(&chosen->lock);
      if (chosen->state == RUNNABLE) {
#ifdef SCHEDULER_STATS
        scheduler_stats_start_running(chosen);
#endif
        chosen->state = RUNNING;
        c->proc = chosen;
        swtch(&c->context, &chosen->context);
        mycpu()->intena = 0;
        c->proc = 0;
        found = 1;
      }
      release(&chosen->lock);
    }
#elif defined(SCHEDULER_FIFO)
    struct proc *chosen = 0;
    uint best_order = 0;

    for (p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if (p->state == RUNNABLE &&
          (chosen == 0 || p->fifo_ready_order < best_order)) {
        chosen = p;
        best_order = p->fifo_ready_order;
      }
      release(&p->lock);
    }

    if (chosen != 0) {
      acquire(&chosen->lock);
      if (chosen->state == RUNNABLE) {
#ifdef SCHEDULER_STATS
        scheduler_stats_start_running(chosen);
#endif
        chosen->state = RUNNING;
        c->proc = chosen;
        swtch(&c->context, &chosen->context);
        mycpu()->intena = 0;
        c->proc = 0;
        found = 1;
      }
      release(&chosen->lock);
    }
#else
    for (p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if (p->state == RUNNABLE) {
#ifdef SCHEDULER_STATS
        scheduler_stats_start_running(p);
#endif
        p->state = RUNNING;
        c->proc = p;
        swtch(&c->context, &p->context);
        mycpu()->intena = 0;
        c->proc = 0;
        found = 1;
      }
      release(&p->lock);
    }
#endif
    if (found == 0)
      asm volatile("wfi");
  }
}

void sched(){
  int intena;
  struct proc *p = myproc();

  if (!holding(&p->lock))
    panic("sched p->lock");
  if (mycpu()->noff != 1)
    panic("sched locks");
  if (p->state == RUNNING)
    panic("sched RUNNING");
  if (intr_get())
    panic("sched interruptible");

  intena = mycpu()->intena;
  swtch(&p->context, &mycpu()->context);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void yield(){
  struct proc *p = myproc();
  acquire(&p->lock);
  p->state = RUNNABLE;
#ifdef SCHEDULER_MLFQ
  mlfq_enqueue(p);
#endif
#ifdef SCHEDULER_FIFO
  fifo_enqueue(p);
#endif
#ifdef SCHEDULER_STATS
  scheduler_stats_enter_ready(p);
#endif
  sched();
  release(&p->lock);
}

// A fork child's very first scheduling by scheduler() will swtch to forkret.
void forkret(){
  extern char userret[];
  static int first = 1;
  struct proc *p = myproc();

  // Still holding p->lock from scheduler.
  release(&p->lock);

  if (__atomic_load_n(&first, __ATOMIC_ACQUIRE)) {
    // File system initialization must be run in the context of a regular process and thus cant be run from main().
    fsinit(ROOTDEV);

    // ensure other cores see first=0.
    __atomic_store_n(&first, 0, __ATOMIC_RELEASE);

    // We can invoke kexec() now that file system is initialized. Put the return value (argc) of kexec into a0.
    p->trapframe->a0 = kexec("/init", (char *[]){"/init", 0});
    if (p->trapframe->a0 == -1) {
      panic("exec");
    }
  }

  prepare_return(); // return to user space, mimicing usertrap()'s return.
  uint64 satp = MAKE_SATP(p->pagetable);
  uint64 trampoline_userret = TRAMPOLINE + (userret - trampoline);
  ((void (*)(uint64))trampoline_userret)(satp);
}

// Register current process as waiting for wakeups on chan.
void sleep_prepare(void *chan)
{
  struct proc *p = myproc();

  acquire(&p->lock);
  if (chan == 0)
    panic("sleep_prepare: zero chan");
  p->chan = chan;
  release(&p->lock);
}

// Put the thread to sleep.  Assumes sleep_prepare() was called before.
// If the channel registered by sleep_prepare() has been woken up in the meantime, do not go to sleep, and instead return immediately.
void sleep()
{
  struct proc *p = myproc();

  acquire(&p->lock);
  if (p->chan != 0) {
    p->state = SLEEPING;
    sched();
  }
  release(&p->lock);
}

// Wake up all processes sleeping on channel chan.
void wakeup(void *chan)
{
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->chan == chan) {
      // If the process is waiting for wakeups on this channel,signal that the wakeup happened by clearing p->chan.
      p->chan = 0;

      // If this waiting process has gotten so far as to actually go to sleep, also set it back to RUNNING.
      if (p->state == SLEEPING) {
        p->state = RUNNABLE;
#ifdef SCHEDULER_MLFQ
        mlfq_enqueue(p);
#endif
#ifdef SCHEDULER_FIFO
        fifo_enqueue(p);
#endif
#ifdef SCHEDULER_STATS
        scheduler_stats_enter_ready(p);
#endif
      }
    }
    release(&p->lock);
  }
}

// Kill the process with the given pid. The victim won't exit until it tries to return to user space
int kkill(int pid)
{
  struct proc *p;

  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->pid == pid) {
      p->killed = 1;
      if (p->state == SLEEPING) {
        // Wake process from sleep().
        p->state = RUNNABLE;
#ifdef SCHEDULER_MLFQ
        mlfq_enqueue(p);
#endif
#ifdef SCHEDULER_FIFO
        fifo_enqueue(p);
#endif
#ifdef SCHEDULER_STATS
        scheduler_stats_enter_ready(p);
#endif
      }
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }
  return -1;
}

void setkilled(struct proc *p)
{
  acquire(&p->lock);
  p->killed = 1;
  release(&p->lock);
}

int killed(struct proc *p)
{
  int k;
  acquire(&p->lock);
  k = p->killed;
  release(&p->lock);
  return k;
}

// Copy to either a user address, or kernel address, depending on usr_dst. Returns 0 on success, -1 on error.
int either_copyout(int user_dst, uint64 dst, void *src, uint64 len)
{
  struct proc *p = myproc();
  if (user_dst) {
    return copyout(p->pagetable, p->sz, dst, src, len);
  }
  else {
    memmove((char *)dst, src, len);
    return 0;
  }
}

// Copy from either a user address, or kernel address, depending on usr_src. Returns 0 on success, -1 on error.
int either_copyin(void *dst, int user_src, uint64 src, uint64 len){
  struct proc *p = myproc();
  if (user_src) {
    return copyin(p->pagetable, p->sz, dst, src, len);} 
  else {
    memmove(dst, (char *)src, len);
    return 0;
  }
}

// Print a process listing to console
void procdump(){
  static char *states[] = {
    // clang-format off
    [UNUSED]    = "unused",
    [USED]      = "used",
    [SLEEPING]  = "sleep ",
    [RUNNABLE]  = "runble",
    [RUNNING]   = "run   ",
    [ZOMBIE]    = "zombie"
    // clang-format on
  };
  struct proc *p;
  char *state;

  printk("\n");
  for (p = proc; p < &proc[NPROC]; p++) {
    if (p->state == UNUSED)
      continue;
    if (p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
#ifdef SCHEDULER_MLFQ
    printk("tick=%d %d %s %s queue=%d used=%d ready=%d\n", ticks, p->pid, state, p->name,
           p->mlfq_queue, p->mlfq_ticks_used, p->mlfq_ready_order);
#else
    printk("%d %s %s\n", p->pid, state, p->name);
#endif
  }
}
