#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/synch.h"

static struct lock fs_global_lock;

static void syscall_handler (struct intr_frame *);

/* The halt() function that calls shutdown_power_off(). */
static void
halt(void) {
  shutdown_power_off();
}

void
syscall_init (void) 
{
  lock_init(&fs_global_lock);
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  int syscall_num = *(int *)(f->esp);  // Extract system call number from stack

  switch (syscall_num)
  {
  case  SYS_HALT:
    halt();
    break;
  
  default:
    printf("Unknown syscall number: %d\n", syscall_num);
    break;
  }

  printf ("system call!\n");
  thread_exit ();
}
