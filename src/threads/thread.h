#ifndef THREADS_THREAD_H
#define THREADS_THREAD_H

#include <debug.h>
#include <list.h>
#include <hash.h>
#include <stdint.h>
#include "synch.h"
#include "filesys/file.h"

/* States in a thread's life cycle. */
enum thread_status
  {
    THREAD_RUNNING,     /* Running thread. */
    THREAD_READY,       /* Not running but ready to run. */
    THREAD_BLOCKED,     /* Waiting for an event to trigger. */
    THREAD_DYING        /* About to be destroyed. */
  };

/* Thread identifier type.
   You can redefine this to whatever type you like. */
typedef int tid_t;
#define TID_ERROR ((tid_t) -1)          /* Error value for tid_t. */

/* Thread priorities. */
#define PRI_MIN 0                       /* Lowest priority. */
#define PRI_DEFAULT 31                  /* Default priority. */
#define PRI_MAX 63                      /* Highest priority. */

#define NICE_MIN -20                    /* Lowest niceness. */
#define NICE_DEFAULT 0                  /* Default niceness. */
#define NICE_MAX 20                     /* Highest niceness. */

#define RCPU_DEFAULT 0                  /* Default Recent CPU. */

struct parent_child_relation            /* Struct for parent-child relation. */
  {
    tid_t child_id;                     /* Child thread's identifier. */
    int child_status;                   /* Child thread's exit status. */
    bool parent_is_dead;                /* Parent thread's dead status. */
    bool child_is_dead;                 /* Child thread's dead status. */
    bool child_is_loaded;               /* Child thread's loaded status. */
    struct hash_elem elem;              /* Hash elem for the relation. */
    struct semaphore sema;              /* Sema used to wait for child. */
    struct lock lock;                   /* Parent-child's relation lock. */
  };

struct file_descriptor_entry {
  int fd;                   // File descriptor
  struct file *file;        // Pointer to the open file
  struct hash_elem hash_elem;
};

/* A kernel thread or user process.

   Each thread structure is stored in its own 4 kB page.  The
   thread structure itself sits at the very bottom of the page
   (at offset 0).  The rest of the page is reserved for the
   thread's kernel stack, which grows downward from the top of
   the page (at offset 4 kB).  Here's an illustration:

        4 kB +---------------------------------+
             |          kernel stack           |
             |                |                |
             |                |                |
             |                V                |
             |         grows downward          |
             |                                 |
             |                                 |
             |                                 |
             |                                 |
             |                                 |
             |                                 |
             |                                 |
             |                                 |
             +---------------------------------+
             |              magic              |
             |                :                |
             |                :                |
             |               name              |
             |              status             |
        0 kB +---------------------------------+

   The upshot of this is twofold:

      1. First, `struct thread' must not be allowed to grow too
         big.  If it does, then there will not be enough room for
         the kernel stack.  Our base `struct thread' is only a
         few bytes in size.  It probably should stay well under 1
         kB.

      2. Second, kernel stacks must not be allowed to grow too
         large.  If a stack overflows, it will corrupt the thread
         state.  Thus, kernel functions should not allocate large
         structures or arrays as non-static local variables.  Use
         dynamic allocation with malloc() or palloc_get_page()
         instead.

   The first symptom of either of these problems will probably be
   an assertion failure in thread_current(), which checks that
   the `magic' member of the running thread's `struct thread' is
   set to THREAD_MAGIC.  Stack overflow will normally change this
   value, triggering the assertion. */
/* The `elem' member has a dual purpose.  It can be an element in
   the run queue (thread.c), or it can be an element in a
   semaphore wait list (synch.c).  It can be used these two ways
   only because they are mutually exclusive: only a thread in the
   ready state is on the run queue, whereas only a thread in the
   blocked state is on a semaphore wait list. */
struct thread
  {
    /* Owned by thread.c. */
    tid_t tid;                          /* Thread identifier. */
    enum thread_status status;          /* Thread state. */
    char name[16];                      /* Name (for debugging purposes). */
    uint8_t *stack;                     /* Saved stack pointer. */
    int priority;                       /* De Jure Priority (no donations). */
    int recent_cpu;                     /* Recent CPU*/
    struct list_elem allelem;           /* List element for all threads list. */
    int64_t sleep_ticks;                /* Tick which thread should wake on. */
	 struct list locks;                  /* Locks that are held by the thread. */

    /* Shared between thread.c and synch.c. */
    struct list_elem elem;              /* List element. */

    /* Additional properties for Advanced Scheduler. */
    int nice;
    /* Additional properties for User Programs. */
    int exit_status;

    struct hash fd_hashmap;   /* Hashmap for file descriptors */
    int fd_id;                /* Unique id for each file open */

  #ifdef USERPROG
    /* Owned by userprog/process.c. */
    uint32_t *pagedir;                        /* Page directory. */
    struct parent_child_relation *parent_pcr; /* Pointer to parent's PCR. */
    struct hash children_pcrs;                /* Stores PCRs for children. */
  #endif
    /* Owned by thread.c. */
    unsigned magic;                     /* Detects stack overflow. */
  };

/* If false (default), use round-robin scheduler.
   If true, use multi-level feedback queue scheduler.
   Controlled by kernel command-line option "mlfqs". */
extern bool thread_mlfqs;

/* File descriptor functions */
unsigned fd_hash(const struct hash_elem *e, void *aux UNUSED);
bool fd_hash_cmp(const struct hash_elem *a, const struct hash_elem *b,
                  void *aux UNUSED);

/* Parent-child relation functions */
struct parent_child_relation *pcr_init (tid_t);
struct parent_child_relation *get_pcr (tid_t, struct hash *);
unsigned pcr_hash (const struct hash_elem *e, void *);
bool pcr_hash_cmp (const struct hash_elem *a, const struct hash_elem *b,
                   void *);
void free_pcr (struct hash_elem *, void * UNUSED);

void thread_init (void);
void thread_start (void);
size_t threads_ready(void);

void thread_tick (void);
void thread_print_stats (void);

typedef void thread_func (void *aux);
tid_t thread_create (const char *name, int priority, thread_func *, void *);

void thread_block (void);
void thread_unblock (struct thread *);

struct thread *thread_current (void);
tid_t thread_tid (void);
const char *thread_name (void);

void thread_exit (void) NO_RETURN;
void thread_yield (void);

/* Performs some operation on thread t, given auxiliary data AUX. */
typedef void thread_action_func (struct thread *t, void *aux);
void thread_foreach (thread_action_func *, void *);

bool priority_cmp(const struct list_elem *, const struct list_elem *, void *);
struct thread *highest_ready_priority_thread (void);
int highest_ready_priority (void);

int thread_get_priority (void);
int thread_get_defacto_priority (struct thread *t);
void thread_set_priority (int);

int thread_get_nice (void);
void thread_set_nice (int);
int thread_get_recent_cpu (void);
int thread_get_load_avg (void);

#endif /* threads/thread.h */
