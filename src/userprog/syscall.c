#include "filesys/file.h"
#include "filesys/filesys.h"
#include "userprog/process.h"
#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/synch.h"
#include "threads/vaddr.h"

#define EXIT_ERROR -1

static struct lock fs_global_lock;
typedef tid_t  pid_t;

static void syscall_handler (struct intr_frame *);

/* The halt() function that calls shutdown_power_off(). */
static void
halt(void) 
{
  shutdown_power_off();
}

static void
exit_handler(int status) 
{
  /*Terminates the current user program, sending its exit status to the kernel. If the process’s
parent waits for it (see below), this is the status that will be returned. Conventionally, a
status of 0 indicates success and nonzero values indicate errors.*/
  struct thread *curr = thread_current ();
  curr->exit_status = status;
	thread_exit ();
  
}

static pid_t
exec(const char *cmd_line)
{
  if (!is_user_vaddr(cmd_line)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  lock_acquire(&fs_global_lock);
  int executable = process_execute(cmd_line);
  lock_release(&fs_global_lock);
  return executable;
}

static int
wait(pid_t pid) 
{
  return process_wait(pid);
}

static bool 
create (const char *file, unsigned initial_size) 
{
  lock_acquire(&fs_global_lock);
  bool if_success = filesys_create(file, initial_size);
  lock_release(&fs_global_lock);
  return if_success;
}

static bool
remove (const char *file ) 
{
  lock_acquire(&fs_global_lock);
  bool if_success = filesys_remove(file);
  lock_release(&fs_global_lock);
  return if_success;
}

static int 
open (const char *file) 
{
  lock_acquire(&fs_global_lock);
  struct file *f = filesys_open(file);
  if (f == NULL) {
    lock_release(&fs_global_lock);
    return -1; // Cannot open file
  }
  // 
  lock_release(&fs_global_lock);
  return f;
}

static int 
write(int fd, const void *buffer, unsigned size) {
  if (fd == STDOUT_FILENO) {
    // Writing to console (STDOUT)
    putbuf(buffer, size);
    return size;
  }

  struct file *file = process_get_file(fd); // TODO
  if (file == NULL) {
    return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  int bytes_written = file_write(file, buffer, size);
  lock_release(&fs_global_lock);
  
  return bytes_written;
}

static int 
filesize (int fd) 
{
  //need function to get file
  struct file *f = get_file(fd);
  if (f == NULL) {
    return -1;
  }  
  return file_length(f);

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
  uint32_t *stack_pointer = f->esp;

  // Extract system call number from stack
  int syscall_num = *(int *)(stack_pointer);

  /* Checks if syscall_num is a user virtual address. */ 
  if (!is_user_vaddr(stack_pointer)) { 
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  if (!ptr_valid (stack_pointer, 1, sizeof (uint32_t))) {
    exit (EXIT_KILLED);
    NOT_REACHED ();
  }

  switch (syscall_num)
  {
  case  SYS_HALT:
    halt();
    break;

  case  SYS_EXIT:
    exit_handler();
    break;
  
  default:
    printf("Unknown syscall number: %d\n", syscall_num);
    break;
  }

  printf ("system call!\n");
  thread_exit ();
}
