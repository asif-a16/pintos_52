#include "threads/thread.h"
#include <debug.h>
#include <stddef.h>
#include <random.h>
#include <stdio.h>
#include <string.h>
#include "threads/flags.h"
#include "threads/interrupt.h"
#include "threads/intr-stubs.h"
#include "threads/palloc.h"
#include "threads/switch.h"
#include "threads/synch.h"
#include "threads/vaddr.h"
#include "threads/fixedpoint.h"
#include "devices/timer.h"
#include "threads/malloc.h"
#include "vm/frame.h"
#include "vm/page.h"
#include "vm/mmap.h"
#include "devices/swap.h"

#include <hash.h>
#include "filesys/file.h"

#ifdef USERPROG
#include "userprog/process.h"
#endif

/* MAX function to choose between 2 values */
#define MAX(x,y) (((x) >= (y)) ? (x) : (y))

/* Random value for struct thread's `magic' member.
   Used to detect stack overflow.  See the big comment at the top
   of thread.h for details. */
#define THREAD_MAGIC 0xcd6abf4b

#ifdef USERPROG
  static unsigned fd_hash (const struct hash_elem *e, void *aux UNUSED);
  static bool fd_hash_compare (const struct hash_elem *a,
                               const struct hash_elem *b, void *aux UNUSED);
#endif

/* List of processes in THREAD_READY state, that is, processes
   that are ready to run but not actually running. */
static struct list ready_list;

/* List of all processes.  Processes are added to this list
   when they are first scheduled and removed when they exit. */
static struct list all_list;

/* Idle thread. */
static struct thread *idle_thread;

/* Initial thread, the thread running init.c:main(). */
static struct thread *initial_thread;

/* Lock used by allocate_tid(). */
static struct lock tid_lock;

/*System load average*/
static int32_t load_avg;

/* List of ready thread queues for the advanced scheduler */
static struct list bsd_ready_threads[PRI_MAX + 1];

/* Stack frame for kernel_thread(). */
struct kernel_thread_frame 
  {
    void *eip;                  /* Return address. */
    thread_func *function;      /* Function to call. */
    void *aux;                  /* Auxiliary data for function. */
  };

/* Statistics. */
static long long idle_ticks;    /* # of timer ticks spent idle. */
static long long kernel_ticks;  /* # of timer ticks in kernel threads. */
static long long user_ticks;    /* # of timer ticks in user programs. */

/* Scheduling. */
#define TIME_SLICE 4            /* # of timer ticks to give each thread. */
static unsigned thread_ticks;   /* # of timer ticks since last yield. */

#define FD_INITIAL 2
#define MMAP_INITIAL 0

/* If false (default), use round-robin scheduler.
   If true, use multi-level feedback queue scheduler.
   Controlled by kernel command-line option "-mlfqs". */
bool thread_mlfqs;

static void kernel_thread (thread_func *, void *aux);

static void idle (void *aux UNUSED);
static struct thread *running_thread (void);
static struct thread *next_thread_to_run (void);
static void init_thread (struct thread *, const char *name, int priority,
                         int nice, int32_t recent_cpu);
static bool is_thread (struct thread *) UNUSED;
static void *alloc_frame (struct thread *, size_t size);
static void schedule (void);
void thread_schedule_tail (struct thread *prev);
static tid_t allocate_tid (void);

// #ifdef USERPROG
/* Allocates and initializes a new pcr for the given child TID.
   Returns a pointer to the pcr, or NULL if allocation fails. */
struct pcr *
pcr_init (tid_t child)
{
  struct pcr *pcr = (struct pcr *) malloc (sizeof (struct pcr));

  if (pcr == NULL) {
    return NULL;
  }

  pcr->child_tid = child;
  pcr->is_parent_dead = false;
  pcr->is_child_dead = false;
  pcr->is_child_loaded = false;
  sema_init (&pcr->sema, 0);
  lock_init (&pcr->lock);

  return pcr;
}

/* Gets the pcr with the matching child_tid. */
struct pcr *
get_relation (tid_t child_tid, struct hash *children)
{
  struct pcr pcr_temp;
  pcr_temp.child_tid = child_tid; // Temporary structure for lookup
 
  struct hash_elem *pcr_elem = hash_find (children, &pcr_temp.elem);

  if (pcr_elem == NULL) {
    return NULL;
  }
  

  return hash_entry (pcr_elem, struct pcr, elem);
}

unsigned
pcr_hash (const struct hash_elem *e, void *aux UNUSED)
{
  struct pcr *pcr = hash_entry (e, struct pcr, elem);

  return hash_int (pcr->child_tid);
}

/* Compares two pcr elements based on child TID for ordering in hash table. */
bool
pcr_hash_cmp (const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED)
{
  struct pcr *fst = hash_entry (a, struct pcr, elem);
  struct pcr *snd = hash_entry (b, struct pcr, elem);

  return fst->child_tid < snd->child_tid;
}

/* Frees memory allocated to a pcr if both parent and child are dead. */
void
free_pcr (struct hash_elem *e, void *aux UNUSED)
{
  struct pcr *pcr = hash_entry (e, struct pcr, elem);
  bool should_free = false;

  lock_acquire (&pcr->lock);
  pcr->is_parent_dead = true;

  if (pcr->is_child_dead) {
    should_free = true;
  }

  lock_release (&pcr->lock);

  if (should_free) {
    free (pcr);
  }
}

// #endif

/* Initializes the threading system by transforming the code
   that's currently running into a thread.  This can't work in
   general and it is possible in this case only because loader.S
   was careful to put the bottom of the stack at a page boundary.

   Also initializes the run queue and the tid lock.

   After calling this function, be sure to initialize the page
   allocator before trying to create any threads with
   thread_create().

   It is not safe to call thread_current() until this function
   finishes. */
void
thread_init (void) 
{
  ASSERT (intr_get_level () == INTR_OFF);

  load_avg = 0;
  lock_init (&tid_lock);
  list_init (&ready_list);
  list_init (&all_list);

  for (int i = 0; i < PRI_MAX + 1; i++)
  {
    list_init (&bsd_ready_threads[i]);
  }

  /* Set up a thread structure for the running thread. */
  initial_thread = running_thread ();
  init_thread (initial_thread, "main", PRI_DEFAULT, NICE_DEFAULT, RCPU_DEFAULT);
  initial_thread->status = THREAD_RUNNING;
  initial_thread->tid = allocate_tid ();
}

/* Starts preemptive thread scheduling by enabling interrupts.
   Also creates the idle thread. */
void
thread_start (void) 
{
  #ifdef USERPROG
    struct thread *cur = thread_current ();
    if (!hash_init (&cur->child_pcrs, pcr_hash, pcr_hash_cmp, NULL)) {
      PANIC ("Unable to initialise child pcrs hashmap for the OS");
    }

    // Initialize the fd hashmap for each thread
    if (!hash_init (&cur->fd_hashmap, fd_hash, fd_hash_compare, NULL)) {
      PANIC ("Unable to initialise fd hashmap for the OS");
    }

    if (!frame_init()) {
      PANIC ("Unable to initialise frame table for OS.");
    }

    if (!shared_pages_init()) {
      PANIC ("unable to initialise shared pages table for OS.");
    }

    if (!hash_init (&cur->spt, spt_hash, spt_cmp, NULL)) {
      PANIC ("unable to initialise supplemental page table for OS.");
    }

    if (!hash_init(&cur->mmap_table, mmap_hash, mmap_cmp, NULL)) {
      PANIC ("Unable to initalise mmap for OS.");
    }
    swap_init ();
  #endif
  
  /* Create the idle thread. */
  struct semaphore idle_started;
  sema_init (&idle_started, 0);
  thread_create ("idle", PRI_DEFAULT, idle, &idle_started);

  /* Start preemptive thread scheduling. */
  intr_enable ();

  /* Wait for the idle thread to initialize idle_thread. */
  sema_down (&idle_started);
}

/* Returns the number of threads currently in the ready list. 
   Disables interrupts to avoid any race-conditions on the ready list. */
size_t
threads_ready (void)
{
  return list_size (&ready_list);
}

static void 
update_load_avg(void) {
  int ready_threads = (thread_current () != idle_thread);
  for (int i = 0; i < PRI_MAX + 1; i++)
  {
    ready_threads += list_size (&bsd_ready_threads[i]);
  }
}

/* Recalculates priority of a given thread. Ensures new priority
 is within range. If thread is READY and priority changes,
 puts in appropriate bsd_ready_threads queue.
 Called when recent_cpu and/or nice values are updated. */
static void
recalc_thread_priority(struct thread *t, void *aux UNUSED) {
  int old_priority = t->priority;
  int32_t rcpu_div_4 = FP_DIVIDE_INT (t->recent_cpu, 4);
  int32_t nice_mult_2 = FP_MULT_INT (INT_TO_FP (t->nice), 2);
  int32_t fp_priority = INT_TO_FP (PRI_MAX);
  fp_priority = FP_SUB (FP_SUB (fp_priority, rcpu_div_4), nice_mult_2);
  int new_priority = FP_TO_INT (fp_priority);

  /* Ensures new priority is within range */
  if (new_priority > PRI_MAX) {
    t->priority = PRI_MAX;
  } else if (new_priority < PRI_MIN) {
    t->priority = PRI_MIN;
  } else {
    t->priority = new_priority;
  }
  
  if (t->status == THREAD_READY && t->priority != old_priority) {
    list_remove (&t->elem);
    list_push_back (&bsd_ready_threads[t->priority], &t->elem);
  }
}

/* Updates recent_cpu and recalculates priority of a given thread.
  Called every second (100 timer ticks) */
static void
update_recent_cpu(struct thread *t, void *x UNUSED) {
  t->recent_cpu = FP_ADD_INT (FP_MULTIPLY (FP_DIVIDE (FP_MULT_INT (load_avg,2),
      FP_ADD_INT (FP_MULT_INT (load_avg, 2), 1)), t->recent_cpu), t->nice);
}

/* Called by the timer interrupt handler at each timer tick.
   Thus, this function runs in an external interrupt context. */
void
thread_tick (void) 
{
  struct thread *t = thread_current ();

  if (thread_mlfqs) {
    /*Each time a timer interrupt occurs, recent cpu is incremented by 1 for the
    running thread only, unless the idle thread is running*/

    int ticks = timer_ticks();

    if (t != idle_thread) {
      t->recent_cpu = FP_ADD_INT(t->recent_cpu, 1);

      if (ticks % TIME_SLICE == 0)
        recalc_thread_priority(t, NULL);
    }

    if (ticks % TIMER_FREQ == 0) {
      /*calc ready threads*/
      update_load_avg ();
      thread_foreach (update_recent_cpu,NULL);
      thread_foreach (recalc_thread_priority,NULL);
    }
  }

  /* Update statistics. */
  if (t == idle_thread) {
    idle_ticks++;
  }

#ifdef USERPROG
  else if (t->pagedir != NULL) {
    user_ticks++;
  }
#endif
  else {
    kernel_ticks++;
  }
  
  /* Enforce preemption. */
  if (++thread_ticks >= TIME_SLICE) {
    intr_yield_on_return ();
  }
}

/* Prints thread statistics. */
void
thread_print_stats (void) 
{
  printf ("Thread: %lld idle ticks, %lld kernel ticks, %lld user ticks\n",
          idle_ticks, kernel_ticks, user_ticks);
}

/* Creates a new kernel thread named NAME with the given initial
   PRIORITY, which executes FUNCTION passing AUX as the argument,
   and adds it to the ready queue.  Returns the thread identifier
   for the new thread, or TID_ERROR if creation fails.

   If thread_start() has been called, then the new thread may be
   scheduled before thread_create() returns.  It could even exit
   before thread_create() returns.  Contrariwise, the original
   thread may run for any amount of time before the new thread is
   scheduled.  Use a semaphore or some other form of
   synchronization if you need to ensure ordering.

   The code provided sets the new thread's `priority' member to
   PRIORITY, but no actual priority scheduling is implemented.
   Priority scheduling is the goal of Problem 1-3. */
tid_t
thread_create (const char *name, int priority,
               thread_func *function, void *aux) 
{
  struct thread *t;
  struct kernel_thread_frame *kf;
  struct switch_entry_frame *ef;
  struct switch_threads_frame *sf;
  tid_t tid;
  enum intr_level old_level;

  ASSERT (function != NULL);

  /* Allocate thread. */
  t = palloc_get_page (PAL_ZERO);
  if (t == NULL) {
    return TID_ERROR;
  }

  /* Initialize thread. */
  struct thread *cur = thread_current ();
  init_thread (t, name, priority, cur->nice, cur->recent_cpu);
  tid = t->tid = allocate_tid ();

  #ifdef USERPROG
    struct pcr *pcr = pcr_init (t->tid);
    if (pcr == NULL) {
      return TID_ERROR;
    }

    t->parent_pcr = pcr;
    hash_insert (&cur->child_pcrs, &pcr->elem);
  #endif

  /* Prepare thread for first run by initializing its stack.
     Do this atomically so intermediate values for the 'stack' 
     member cannot be observed. */
  old_level = intr_disable ();

  /* Stack frame for kernel_thread(). */
  kf = alloc_frame (t, sizeof *kf);
  kf->eip = NULL;
  kf->function = function;
  kf->aux = aux;

  /* Stack frame for switch_entry(). */
  ef = alloc_frame (t, sizeof *ef);
  ef->eip = (void (*) (void)) kernel_thread;

  /* Stack frame for switch_threads(). */
  sf = alloc_frame (t, sizeof *sf);
  sf->eip = switch_entry;
  sf->ebp = 0;

  #ifdef USERPROG
  if (!hash_init (&t->fd_hashmap, fd_hash, fd_hash_compare, NULL)
      || !hash_init (&t->child_pcrs, pcr_hash, pcr_hash_cmp, NULL)
      || !hash_init (&t->spt, spt_hash, spt_cmp, NULL)
      || !hash_init (&t->mmap_table, mmap_hash, mmap_cmp, NULL))
    return TID_ERROR;
  #endif

  intr_set_level (old_level);

  /* Add to run queue. */
  thread_unblock (t);
  if (t->priority > thread_get_priority ()) {
    thread_yield ();
  }

  return tid;
}

/* Puts the current thread to sleep.  It will not be scheduled
   again until awoken by thread_unblock().

   This function must be called with interrupts turned off.  It
   is usually a better idea to use one of the synchronization
   primitives in synch.h. */
void
thread_block (void) 
{
  ASSERT (!intr_context ());
  ASSERT (intr_get_level () == INTR_OFF);

  thread_current ()->status = THREAD_BLOCKED;
  schedule ();
}

/* Transitions a blocked thread T to the ready-to-run state.
   This is an error if T is not blocked.  (Use thread_yield() to
   make the running thread ready.)

   This function does not preempt the running thread.  This can
   be important: if the caller had disabled interrupts itself,
   it may expect that it can atomically unblock a thread and
   update other data. */
void
thread_unblock (struct thread *t) 
{
  enum intr_level old_level;

  ASSERT (is_thread (t));

  old_level = intr_disable ();
  ASSERT (t->status == THREAD_BLOCKED);

  if (thread_mlfqs) {
    list_push_back (&bsd_ready_threads[t->priority], &t->elem);
  } else {
    list_push_back (&ready_list, &t->elem);
  }

  t->status = THREAD_READY;
  intr_set_level (old_level);
}

/* Returns the name of the running thread. */
const char *
thread_name (void) 
{
  return thread_current ()->name;
}

/* Returns the running thread.
   This is running_thread() plus a couple of sanity checks.
   See the big comment at the top of thread.h for details. */
struct thread *
thread_current (void) 
{
  struct thread *t = running_thread ();
  
  /* Make sure T is really a thread.
     If either of these assertions fire, then your thread may
     have overflowed its stack.  Each thread has less than 4 kB
     of stack, so a few big automatic arrays or moderate
     recursion can cause stack overflow. */
  ASSERT (is_thread (t));
  ASSERT (t->status == THREAD_RUNNING);

  return t;
}

/* Returns the running thread's tid. */
tid_t
thread_tid (void) 
{
  return thread_current ()->tid;
}

/* Deschedules the current thread and destroys it.  Never
   returns to the caller. */
void
thread_exit (void) 
{
  ASSERT (!intr_context ());

#ifdef USERPROG
  process_exit ();
#endif

  /* Remove thread from all threads list, set our status to dying,
     and schedule another process.  That process will destroy us
     when it calls thread_schedule_tail(). */
  intr_disable ();
  list_remove (&thread_current()->allelem);
  thread_current ()->status = THREAD_DYING;
  schedule ();
  NOT_REACHED ();
}

/* Yields the CPU.  The current thread is not put to sleep and
   may be scheduled again immediately at the scheduler's whim. */
void
thread_yield (void) 
{
  struct thread *cur = thread_current ();
  enum intr_level old_level;
  
  ASSERT (!intr_context ());

  old_level = intr_disable ();
  if (cur != idle_thread)
  {
    if (thread_mlfqs) {
      list_push_back (&bsd_ready_threads[cur->priority], &cur->elem);
    } else {
      list_push_back (&ready_list, &cur->elem);
    }
  }
  cur->status = THREAD_READY;
  schedule ();
  intr_set_level (old_level);
}

/* Invoke function 'func' on all threads, passing along 'aux'.
   This function must be called with interrupts off. */
void
thread_foreach (thread_action_func *func, void *aux)
{
  struct list_elem *e;

  ASSERT (intr_get_level () == INTR_OFF);

  for (e = list_begin (&all_list); e != list_end (&all_list);
       e = list_next (e))
  {
    struct thread *t = list_entry (e, struct thread, allelem);
    func (t, aux);
  }
}

/* A comparator function which compares threads by
   checking their (de facto) priority. */
bool
priority_cmp(const struct list_elem *a, const struct list_elem *b, void *x UNUSED)
{
  struct thread *thread_a = list_entry(a, struct thread, elem);
  struct thread *thread_b = list_entry(b, struct thread, elem);

  if (thread_mlfqs) {
    return thread_a->priority < thread_b->priority;
  }

  return thread_get_defacto_priority (thread_a) < thread_get_defacto_priority (thread_b);
}

/* Returns the thread in the ready list with the highest (de facto) priority. */
struct thread *
highest_ready_priority_thread (void)
{
  return list_entry (list_max (&ready_list, priority_cmp, NULL), struct thread, elem);
}

/* Returns the highest (de facto) priority in the ready list. */
int
highest_ready_priority (void)
{
  if (thread_mlfqs) {
    for (int i = PRI_MAX; i >= 0; i--) {
      if (!list_empty (&bsd_ready_threads[i])) {
        return i;
      }
    }
  } else if (!list_empty (&ready_list)) {
    return thread_get_defacto_priority (highest_ready_priority_thread ());
  }

  return -1;
}

/* Sets the current thread's priority to NEW_PRIORITY. */
void
thread_set_priority (int new_priority) 
{
  enum intr_level old_level = intr_disable ();
  thread_current ()->priority = new_priority;
  intr_set_level (old_level);

  if(thread_get_priority () <= highest_ready_priority ()) {
    thread_yield();
  }
}

/* Returns the current thread's (de facto) priority. */
int
thread_get_priority (void) 
{
  return thread_get_defacto_priority (thread_current ());
}

/* Returns the specified thread's de facto priority
   (returns t->priority if it isn't being donated to). */
int
thread_get_defacto_priority (struct thread *t)
{
  if (thread_mlfqs) {
    return (t->priority);
  }

  int donated_priority = 0;
  if (!list_empty (&t->locks)) {
    donated_priority = sema_get_priority (&list_entry (list_max (&t->locks, lock_cmp, NULL), struct lock, lock_elem)->semaphore);
  }
  return MAX (t->priority, donated_priority);
}

/* Sets the current thread's nice value to NICE. */
void
thread_set_nice (int new_nice) 
{
  struct thread* cur = thread_current();
  cur->nice = new_nice;
  recalc_thread_priority(cur, NULL);
  /*If the running thread no longer has the highest priority, yields.*/
  /*ensure ready list to be sorted by priority*/
  if (highest_ready_priority_thread()->priority > cur->priority) {
    thread_yield();
  }  
}

/* Returns the current thread's nice value. */
int
thread_get_nice (void) 
{
  return thread_current ()->nice;
}

/* Returns 100 times the system load average. */
int
thread_get_load_avg (void) 
{
  return FP_TO_INT_NEAREST(FP_MULT_INT(load_avg, 100));
}
/* Returns 100 times the current thread's recent_cpu value. */
int
thread_get_recent_cpu (void) 
{
  struct thread* curr_thread = thread_current();
  return FP_TO_INT_NEAREST(FP_MULTIPLY(curr_thread->recent_cpu, INT_TO_FP(100)));
}

/* Idle thread.  Executes when no other thread is ready to run.

   The idle thread is initially put on the ready list by
   thread_start().  It will be scheduled once initially, at which
   point it initializes idle_thread, "up"s the semaphore passed
   to it to enable thread_start() to continue, and immediately
   blocks.  After that, the idle thread never appears in the
   ready list.  It is returned by next_thread_to_run() as a
   special case when the ready list is empty. */
static void
idle (void *idle_started_ UNUSED) 
{
  struct semaphore *idle_started = idle_started_;
  idle_thread = thread_current ();
  sema_up (idle_started);

  for (;;) 
    {
      /* Let someone else run. */
      intr_disable ();
      thread_block ();

      /* Re-enable interrupts and wait for the next one.

         The `sti' instruction disables interrupts until the
         completion of the next instruction, so these two
         instructions are executed atomically.  This atomicity is
         important; otherwise, an interrupt could be handled
         between re-enabling interrupts and waiting for the next
         one to occur, wasting as much as one clock tick worth of
         time.

         See [IA32-v2a] "HLT", [IA32-v2b] "STI", and [IA32-v3a]
         7.11.1 "HLT Instruction". */
      asm volatile ("sti; hlt" : : : "memory");
    }
}

/* Function used as the basis for a kernel thread. */
static void
kernel_thread (thread_func *function, void *aux) 
{
  ASSERT (function != NULL);

  intr_enable ();       /* The scheduler runs with interrupts off. */
  function (aux);       /* Execute the thread function. */
  thread_exit ();       /* If function() returns, kill the thread. */
}

/* Returns the running thread. */
struct thread *
running_thread (void) 
{
  uint32_t *esp;

  /* Copy the CPU's stack pointer into `esp', and then round that
     down to the start of a page.  Because `struct thread' is
     always at the beginning of a page and the stack pointer is
     somewhere in the middle, this locates the curent thread. */
  asm ("mov %%esp, %0" : "=g" (esp));
  return pg_round_down (esp);
}

/* Returns true if T appears to point to a valid thread. */
static bool
is_thread (struct thread *t)
{
  return t != NULL && t->magic == THREAD_MAGIC;
}

/* Does basic initialization of T as a blocked thread named NAME. */
static void
init_thread (struct thread *t, const char *name, int priority, int nice, int32_t recent_cpu)
{
  enum intr_level old_level;

  ASSERT (t != NULL);
  ASSERT (PRI_MIN <= priority && priority <= PRI_MAX);
  ASSERT (name != NULL);

  memset (t, 0, sizeof *t);
  t->status = THREAD_BLOCKED;
  strlcpy (t->name, name, sizeof t->name);
  t->stack = (uint8_t *) t + PGSIZE;
  t->priority = priority;
  t->magic = THREAD_MAGIC;
  t->nice = nice;
  t->recent_cpu = recent_cpu;
  list_init (&t->locks);

  #ifdef USERPROG
  t->fd_next = FD_INITIAL;
  t->mapid_counter = MMAP_INITIAL;
  lock_init(&t->spt_lock);
  #endif

  old_level = intr_disable ();
  list_push_back (&all_list, &t->allelem);
  intr_set_level (old_level);
}

/* Allocates a SIZE-byte frame at the top of thread T's stack and
   returns a pointer to the frame's base. */
static void *
alloc_frame (struct thread *t, size_t size) 
{
  /* Stack data is always allocated in word-size units. */
  ASSERT (is_thread (t));
  ASSERT (size % sizeof (uint32_t) == 0);

  t->stack -= size;
  return t->stack;
}

/* Chooses and returns the next thread to be scheduled.  Should
   return a thread from the run queue, unless the run queue is
   empty.  (If the running thread can continue running, then it
   will be in the run queue.)  If the run queue is empty, return
   idle_thread. */
static struct thread *
next_thread_to_run (void) 
{
  if (thread_mlfqs) {
    int highest_priority = highest_ready_priority ();
    if (highest_priority == -1) {
      return idle_thread;
    }
    return list_entry (list_pop_front (&bsd_ready_threads[highest_priority]), struct thread, elem);
  }
  if (list_empty (&ready_list)) {
    return idle_thread;
  }

  struct thread *next_thread = highest_ready_priority_thread ();
  list_remove (&next_thread->elem);
  return next_thread;
}

/* Completes a thread switch by activating the new thread's page
   tables, and, if the previous thread is dying, destroying it.

   At this function's invocation, we just switched from thread
   PREV, the new thread is already running, and interrupts are
   still disabled.  This function is normally invoked by
   thread_schedule() as its final action before returning, but
   the first time a thread is scheduled it is called by
   switch_entry() (see switch.S).

   It's not safe to call printf() until the thread switch is
   complete.  In practice that means that printf()s should be
   added at the end of the function.

   After this function and its caller returns, the thread switch
   is complete. */
void
thread_schedule_tail (struct thread *prev)
{
  struct thread *cur = running_thread ();
  
  ASSERT (intr_get_level () == INTR_OFF);

  /* Mark us as running. */
  cur->status = THREAD_RUNNING;

  /* Start new time slice. */
  thread_ticks = 0;

#ifdef USERPROG
  /* Activate the new address space. */
  process_activate ();
#endif

  /* If the thread we switched from is dying, destroy its struct
     thread.  This must happen late so that thread_exit() doesn't
     pull out the rug under itself.  (We don't free
     initial_thread because its memory was not obtained via
     palloc().) */
  if (prev != NULL && prev->status == THREAD_DYING && prev != initial_thread) {
    ASSERT (prev != cur);
    palloc_free_page (prev);
  }
}

/* Schedules a new process.  At entry, interrupts must be off and
   the running process's state must have been changed from
   running to some other state.  This function finds another
   thread to run and switches to it.

   It's not safe to call printf() until thread_schedule_tail()
   has completed. */
static void
schedule (void) 
{
  struct thread *cur = running_thread ();
  struct thread *next = next_thread_to_run ();
  struct thread *prev = NULL;

  ASSERT (intr_get_level () == INTR_OFF);
  ASSERT (cur->status != THREAD_RUNNING);
  ASSERT (is_thread (next));

  if (cur != next) {
    prev = switch_threads (cur, next);
  }
  thread_schedule_tail (prev);
}

/* Returns a tid to use for a new thread. */
static tid_t
allocate_tid (void) 
{
  static tid_t next_tid = 1;
  tid_t tid;

  lock_acquire (&tid_lock);
  tid = next_tid++;
  lock_release (&tid_lock);

  return tid;
}

/* Offset of `stack' member within `struct thread'.
   Used by switch.S, which can't figure it out on its own. */
uint32_t thread_stack_ofs = offsetof (struct thread, stack);

#ifdef USERPROG
static unsigned
fd_hash (const struct hash_elem *e, void *aux UNUSED)
{
  struct fde *fde = hash_entry(e, struct fde, elem);
  return hash_int(fde->fd);
}

static bool
fd_hash_compare (const struct hash_elem *a,
                 const struct hash_elem *b, void *aux UNUSED)
{
  struct fde *fst = hash_entry(a, struct fde, elem);
  struct fde *snd = hash_entry(b, struct fde, elem);

  return fst->fd < snd->fd;
}
#endif
