#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"

static void syscall_handler (struct intr_frame *);

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  printf ("system call!\n");

  int syscall_num = *(int *)(f->esp);  // Extract system call number from stack

  switch (syscall_num) {
    case SYS_HALT:
      halt();
      break;
    
    default:
      printf("Unknown system call number: %d\n", syscall_num);
      thread_exit();
  }
}

/* The halt() function that calls shutdown_power_off(). */
void halt(void) {
  shutdown_power_off();
}
