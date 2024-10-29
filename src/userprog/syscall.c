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
#include "devices/shutdown.h"
#include "devices/input.h"

static struct lock fs_global_lock;
typedef tid_t pid_t;

static void syscall_handler (struct intr_frame *);
typedef void (*syscall_func)(struct intr_frame *f, uint32_t *stack_pointer);

static void halt_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void exit_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void exec_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void wait_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void create_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void remove_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void open_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void filesize_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void read_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void write_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void seek_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void tell_handler (struct intr_frame *f, uint32_t *stack_pointer);
static void close_handler (struct intr_frame *f, uint32_t *stack_pointer);

static syscall_func syscall_table[13] = {
  halt_handler,
  exit_handler,
  exec_handler,
  wait_handler,
  create_handler,
  remove_handler,
  open_handler,
  filesize_handler,
  read_handler,
  write_handler,
  seek_handler,
  tell_handler,
  close_handler
};

static void
halt_handler(struct intr_frame *f UNUSED, uint32_t *stack_pointer UNUSED)
{
  halt();
}

/* The halt() function that calls shutdown_power_off(). */
static void
halt(void) 
{
  shutdown_power_off();
}

/* Freeing function for each file descriptor entry */
void free_fd_entry(struct hash_elem *e, void *aux UNUSED) {
  struct file_descriptor_entry *f_entry =
    hash_entry(e, struct file_descriptor_entry, hash_elem);
  file_close(f_entry->file);
  //free(f_entry);
}

static void
exit_handler(struct intr_frame *f UNUSED, uint32_t *stack_pointer)
{
  if (!is_user_vaddr(stack_pointer + 1)) { 
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the exit status from the user stack.
  int status = *(int *)(stack_pointer + 1);

  exit(status);
  NOT_REACHED();
}

/* Terminates the current user program, sending its exit status to the kernel.
If the process’s parent waits for it (see below), this is the status that will
be returned. Conventionally, a status of 0 indicates success and nonzero values
indicate errors. */
static void
exit(int status) 
{
  printf ("%s: exit(%d)\n", thread_name (), status);
  struct thread *cur = thread_current ();

  struct parent_child_relation *parent = cur->parent_pcr;
  if (parent != NULL)
  {
    parent->child_status = status;
  } else {
    cur->status = status;
  }

  hash_destroy (&cur->open_files, free_fd_entry);
  thread_exit ();
}

static void
exec_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Retrieve the command line argument from the stack.
  const char *cmd_line = *(const char **)(stack_pointer + 1);

  f->eax = exec(cmd_line);
}

static pid_t
exec(const char *cmd_line)
{
  if (cmd_line == NULL || !is_user_vaddr(cmd_line)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  lock_acquire(&fs_global_lock);
  tid_t tid = process_execute(cmd_line);
  lock_release(&fs_global_lock);

  if (tid == TID_ERROR) {
    return EXIT_ERROR;
  }

  return tid;
}

static void
wait_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  if (!is_user_vaddr(stack_pointer + 1)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the child_tid argument from the stack.
  tid_t child_tid = *(tid_t *)(stack_pointer + 1);

  f->eax = wait(child_tid);
}

static int
wait(pid_t pid) 
{
  return process_wait(pid);
}

static void
create_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Check if the first argument (pointer to filename) and second argument (file size) are valid
  if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1)) || 
    !is_user_vaddr(stack_pointer + 2)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Retrieve the file name from the stack
  const char *file = *(const char **)(stack_pointer + 1);

  // Retrieve the file size from the stack
  unsigned initial_size = *(unsigned *)(stack_pointer + 2);

  // Validate the file name
  if (file == NULL || !file[0]) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = filesys_create(file, initial_size);
}

static bool 
create (const char *file, unsigned initial_size) 
{
  if (!is_user_vaddr(file))
  {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }
  
  lock_acquire(&fs_global_lock);
  bool if_success = filesys_create(file, initial_size);
  lock_release(&fs_global_lock);
  return if_success;
}

static void
remove_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first argument (pointer to the filename)
  if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Retrieve the file name from the stack
  const char *file = *(const char **)(stack_pointer + 1);

  if (file == NULL || !file[0]) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = filesys_remove(file);
}

static bool
remove (const char *file ) 
{
  if (!is_user_vaddr(file))
  {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }
  
  lock_acquire(&fs_global_lock);
  bool if_success = filesys_remove(file);
  lock_release(&fs_global_lock);
  return if_success;
}

static void
open_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first argument (pointer to the filename)
  if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Retrieve the file name from the stack
  const char *file = *(const char **)(stack_pointer + 1);

  if (file == NULL || !file[0]) {
    f->eax = EXIT_ERROR;
    return;
  }

  f->eax = open(file);
}

static int
open (const char *file) 
{
  if (!is_user_vaddr(file))
  {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  lock_acquire(&fs_global_lock);
  struct file *f = filesys_open(file);
  lock_release(&fs_global_lock);
  
  if (f == NULL) { return EXIT_ERROR; }

  struct thread *cur = thread_current();
  f->fd = cur->fd_id++;
  
  if (hash_insert(&cur->open_files, &f->hash_elem) == NULL) { return f->fd; }
  NOT_REACHED();
}

static void
filesize_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first argument (file descriptor)
  if (!is_user_vaddr(stack_pointer + 1)) {
      exit(EXIT_ERROR);
      NOT_REACHED();
  }

  // Retrieve the file descriptor from the stack
  int fd = *(int *)(stack_pointer + 1);

  f->eax = filesize (fd);
}

static int 
filesize (int fd) 
{
  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  int file_len = file_length(f);
  lock_release(&fs_global_lock);

  return file_len;
}

static void
read_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first three arguments (fd, buffer, and size)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2) ||
      !is_user_vaddr(stack_pointer + 3)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  void *buffer = *(void **)(stack_pointer + 2);
  unsigned size = *(unsigned *)(stack_pointer + 3);

  // Validate the buffer
  if (!is_user_vaddr(buffer) || !is_user_vaddr(buffer + size)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = read (fd, buffer, size);
}

static int
read (int fd, void *buffer, unsigned size) {
  // Validate the buffer pointer
  if (buffer == NULL || !is_user_vaddr(buffer) ||
    !is_user_vaddr(buffer + size)) {
      exit(EXIT_ERROR);
      NOT_REACHED();
  }

  // Handle reading from standard input
  if (fd == STDIN_FILENO) {
    unsigned i;
    char *buf = (char *) buffer;
    for (i = 0; i < size; i++) {
      buf[i] = input_getc();  // Read one character at a time from the keyboard
    }
    return size;  // Return the number of bytes read
  }

  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  int bytes_read = file_read(f, buffer, size);
  lock_release(&fs_global_lock);

  return bytes_read;
}

static void
write_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first three arguments (fd, buffer, and size)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2) ||
      !is_user_vaddr(stack_pointer + 3)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  const void *buffer = *(const void **)(stack_pointer + 2);
  unsigned size = *(unsigned *)(stack_pointer + 3);

  // Validate the buffer
  if (!is_user_vaddr(buffer) || !is_user_vaddr(buffer + size)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = write(fd, buffer, size);
}

static int 
write(int fd, const void *buffer, unsigned size) {
  // Validate the buffer pointer.
  if (buffer == NULL || !is_user_vaddr(buffer)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }
  
  if (fd == STDOUT_FILENO) {
    // Writing to console (STDOUT)
    putbuf(buffer, size);
    return size;
  }

  struct file *file = process_get_file(fd);
  if (file == NULL) {
    return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  int bytes_written = file_write(file, buffer, size);
  lock_release(&fs_global_lock);
  
  return bytes_written;
}

static void
seek_handler(struct intr_frame *f UNUSED, uint32_t *stack_pointer)
{
  // Validate the first two arguments (fd and position)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  unsigned position = *(unsigned *)(stack_pointer + 2);

  seek(fd, position);
}

static void
seek (int fd, unsigned position)
{
  struct file *f = process_get_file(fd);
  if (f == NULL) {
   //return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  file_seek(f, position);
  lock_release(&fs_global_lock);
}

static void
tell_handler(struct intr_frame *f, uint32_t *stack_pointer)
{
  // Validate the first argument (fd)
  if (!is_user_vaddr(stack_pointer + 1)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the file descriptor from the stack
  int fd = *(int *)(stack_pointer + 1);

  f->eax = tell(fd);
}

static unsigned
tell (int fd)
{
  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return EXIT_ERROR;
  }

  lock_acquire(&fs_global_lock);
  unsigned position = file_tell(f);
  lock_release(&fs_global_lock);

  return position;
}

static void
close_handler(struct intr_frame *f UNUSED, uint32_t *stack_pointer)
{
  // Validate the first argument (fd)
  if (!is_user_vaddr(stack_pointer + 1)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the file descriptor from the stack
  int fd = *(int *)(stack_pointer + 1);

  close(fd);
}

static void
close (int fd)
{
  struct file *f = process_get_file(fd);
  if (f == NULL) {
    //return EXIT_ERROR;
  }

  struct thread *cur = thread_current();
  hash_delete(&cur->open_files, &f->hash_elem);
  file_close(f);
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
  if (!is_user_vaddr(f->esp) || f->esp < PHYS_BASE - 64 * 1024 * 1024) {
        exit(EXIT_ERROR);
        NOT_REACHED ();
    }
  uint32_t *stack_pointer = f->esp;

  // Extract system call number from stack
  int syscall_num = *(int *)(stack_pointer);
 
 /* Checks if system call number is valid or not*/
  if (syscall_num < 0 || syscall_num > 12 || syscall_num == NULL) {
    f->eax = -1;
    exit(EXIT_ERROR);
    NOT_REACHED ();
  }

  /* Checks if syscall_num is a user virtual address. */ 
  if (!is_user_vaddr(stack_pointer)) { 
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  switch (syscall_num)
  {
  case  SYS_HALT:
    halt();
    break;

  case SYS_EXIT: {
    if (!is_user_vaddr(stack_pointer + 1)) { 
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Extract the exit status from the user stack.
    int status = *(int *)(stack_pointer + 1);

    exit(status);
    NOT_REACHED();
    break;
  }

  case SYS_EXEC: {
    if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Retrieve the command line argument from the stack.
    const char *cmd_line = *(const char **)(stack_pointer + 1);

    f->eax = exec(cmd_line);
    break;
  }

  case SYS_WAIT: {
    if (!is_user_vaddr(stack_pointer + 1)) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Extract the child_tid argument from the stack.
    tid_t child_tid = *(tid_t *)(stack_pointer + 1);

    f->eax = wait(child_tid);
    break;
  }

  case SYS_CREATE: {
    // Check if the first argument (pointer to filename) and second argument (file size) are valid
    if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1)) || 
        !is_user_vaddr(stack_pointer + 2)) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Retrieve the file name from the stack
    const char *file = *(const char **)(stack_pointer + 1);

    // Retrieve the file size from the stack
    unsigned initial_size = *(unsigned *)(stack_pointer + 2);

    // Validate the file name
    if (file == NULL || !file[0]) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    f->eax = filesys_create(file, initial_size);
    break;
  }

  case SYS_REMOVE: {
    // Validate the first argument (pointer to the filename)
    if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Retrieve the file name from the stack
    const char *file = *(const char **)(stack_pointer + 1);

    if (file == NULL || !file[0]) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    f->eax = filesys_remove(file);
    break;
  }

  case SYS_OPEN: {
    // Validate the first argument (pointer to the filename)
    if (!is_user_vaddr(stack_pointer + 1) || !is_user_vaddr(*(char **)(stack_pointer + 1))) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Retrieve the file name from the stack
    const char *file = *(const char **)(stack_pointer + 1);

    if (file == NULL || !file[0]) {
        f->eax = EXIT_ERROR;
        break;
    }

    f->eax = open(file);
    break;
  }

  case SYS_FILESIZE: {
    // Validate the first argument (file descriptor)
    if (!is_user_vaddr(stack_pointer + 1)) {
        exit(EXIT_ERROR);
        NOT_REACHED();
    }

    // Retrieve the file descriptor from the stack
    int fd = *(int *)(stack_pointer + 1);

    f->eax = filesize (fd);
    break;
  }

  case SYS_READ: {
  // Validate the first three arguments (fd, buffer, and size)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2) ||
      !is_user_vaddr(stack_pointer + 3)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  void *buffer = *(void **)(stack_pointer + 2);
  unsigned size = *(unsigned *)(stack_pointer + 3);

  // Validate the buffer
  if (!is_user_vaddr(buffer) || !is_user_vaddr(buffer + size)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = read (fd, buffer, size);
  break;
  }

  case SYS_WRITE: {
  // Validate the first three arguments (fd, buffer, and size)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2) ||
      !is_user_vaddr(stack_pointer + 3)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  const void *buffer = *(const void **)(stack_pointer + 2);
  unsigned size = *(unsigned *)(stack_pointer + 3);

  // Validate the buffer
  if (!is_user_vaddr(buffer) || !is_user_vaddr(buffer + size)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  f->eax = write(fd, buffer, size);
  break;
  }
  
  case SYS_SEEK: {
  // Validate the first two arguments (fd and position)
  if (!is_user_vaddr(stack_pointer + 1) ||
      !is_user_vaddr(stack_pointer + 2)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the arguments from the stack
  int fd = *(int *)(stack_pointer + 1);
  unsigned position = *(unsigned *)(stack_pointer + 2);

  seek(fd, position);
  break;
  }

  case SYS_TELL: {
  // Validate the first argument (fd)
  if (!is_user_vaddr(stack_pointer + 1)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the file descriptor from the stack
  int fd = *(int *)(stack_pointer + 1);

  f->eax = tell(fd);
  break;
  }

  case SYS_CLOSE: {
  // Validate the first argument (fd)
  if (!is_user_vaddr(stack_pointer + 1)) {
    exit(EXIT_ERROR);
    NOT_REACHED();
  }

  // Extract the file descriptor from the stack
  int fd = *(int *)(stack_pointer + 1);

  close(fd);
  break;
  }

  default:
    printf("Unknown syscall number: %d\n", syscall_num);
    break;
  }
}
