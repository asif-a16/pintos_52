#include "userprog/syscall.h"
#include "userprog/pagedir.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/synch.h"
#include "threads/vaddr.h"
#include "devices/shutdown.h"
#include "devices/input.h"
#include "process.h"
#include "threads/malloc.h"
#include "filesys/filesys.h"
#include "vm/page.h"
#include "vm/mmap.h"

#define MAX_SYSCALL_NUM (sizeof(syscall_table) / sizeof(syscall_func))
#define STDIN_FILENO  0   // Standard input (stdin)
#define STDOUT_FILENO 1   // Standard output (stdout)
#define STDERR_FILENO 2   // Standard error (stderr)

#define CODE_ERROR -1
#define ARG_SIZE sizeof(uint32_t)

#define ONE_ARG 1
#define TWO_ARGS 2
#define THREE_ARGS 3
#define MAX_USER_PAGES 4

#define OFFSET_1 1  // First argument offset
#define OFFSET_2 2  // Second argument offset
#define OFFSET_3 3  // Third argument offset

// Extracts a value from the stack at offset and casts it to the specified type.
#define STACK_ARG(TYPE, OFFSET) (*(TYPE *)(stack_pointer + (OFFSET)))

typedef tid_t pid_t;  /* Mapping between tid_t and pid_t */

static void syscall_handler (struct intr_frame *);
typedef uint32_t (*syscall_func)(uint32_t *stack_pointer);

static uint32_t halt_handler (uint32_t *stack_pointer);
static uint32_t exit_handler (uint32_t *stack_pointer);
static uint32_t exec_handler (uint32_t *stack_pointer);
static uint32_t wait_handler (uint32_t *stack_pointer);
static uint32_t create_handler (uint32_t *stack_pointer);
static uint32_t remove_handler (uint32_t *stack_pointer);
static uint32_t open_handler (uint32_t *stack_pointer);
static uint32_t filesize_handler (uint32_t *stack_pointer);
static uint32_t read_handler (uint32_t *stack_pointer);
static uint32_t write_handler (uint32_t *stack_pointer);
static uint32_t seek_handler (uint32_t *stack_pointer);
static uint32_t tell_handler (uint32_t *stack_pointer);
static uint32_t close_handler (uint32_t *stack_pointer);
static uint32_t mmap_handler (uint32_t *stack_pointer);
static uint32_t munmap_handler (uint32_t *stack_pointer);

static void halt(void);
static pid_t exec(const char *cmd_line);
static int wait(pid_t pid);
static bool create (const char *file, unsigned initial_size);
static bool remove (const char *file);
static int open (const char *file);
static int filesize (int fd);
static int read (int fd, void *buffer, unsigned size);
static int write(int fd, const void *buffer, unsigned size);
static void seek (int fd, unsigned position);
static unsigned tell (int fd);
static void close (int fd);

static bool is_valid_user_string(const char *uaddr, int max);
static bool is_valid_user_buffer(void *uaddr, int num_elements, int element_size);
static void fd_entry_cleanup(struct hash_elem *e, void *aux UNUSED);

static syscall_func syscall_table[] = {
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
  close_handler,
  mmap_handler,
  munmap_handler
};

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void syscall_handler(struct intr_frame *f UNUSED) {
  uint32_t *stack_pointer = f->esp;

  if (!is_valid_user_buffer(stack_pointer, ONE_ARG, ARG_SIZE)) 
    exit(CODE_ERROR);

  int syscall_num = *(int *)(stack_pointer);

  // Check if syscall number is valid
  if (syscall_num < 0 || syscall_num >= (int)MAX_SYSCALL_NUM)
    exit(CODE_ERROR);

  // Call the corresponding syscall handler and set f->eax
  f->eax = syscall_table[syscall_num](stack_pointer);
}

static uint32_t
halt_handler(uint32_t *stack_pointer UNUSED)
{
  halt();
  return 0;
}

/* The halt() function that calls shutdown_power_off(). */
static void
halt(void) 
{
  shutdown_power_off();
}

static uint32_t
exit_handler(uint32_t *stack_pointer)
{
  int status = STACK_ARG(int, 1);

  exit(status);
  return 0; // Won't be reached but required for function definition
}

/* Terminates the current user program, sending its exit status to the kernel.
If the process’s parent waits for it (see below), this is the status that will
be returned. Conventionally, a status of 0 indicates success and nonzero values
indicate errors. */
void
exit(int status) 
{
  printf ("%s: exit(%d)\n", thread_name (), status);
  struct thread *cur = thread_current ();

  struct pcr *pcr = cur->parent_pcr;
  if (pcr != NULL)
  {
    lock_acquire (&pcr->lock);
    pcr->child_exit_status = status;
    lock_release (&pcr->lock);
  }

  hash_destroy (&cur->fd_hashmap, fd_entry_cleanup);
  thread_exit ();
}

static uint32_t
exec_handler(uint32_t *stack_pointer UNUSED)
{
  const char *cmd_line = STACK_ARG(const char *, OFFSET_1);

  return exec(cmd_line);
}

static pid_t
exec(const char *cmd_line)
{
  if (!is_valid_user_string ((char *) cmd_line, PGSIZE * MAX_USER_PAGES))
    exit(CODE_ERROR);

  return (pid_t) process_execute (cmd_line);
}

static uint32_t
wait_handler(uint32_t *stack_pointer UNUSED)
{
  pid_t child_pid = STACK_ARG(pid_t, OFFSET_1);

  return wait(child_pid);
}

static int
wait(pid_t pid) 
{
  return process_wait(pid);
}

static uint32_t
create_handler(uint32_t *stack_pointer)
{
  if (!is_valid_user_buffer(stack_pointer, TWO_ARGS, ARG_SIZE))
    exit(CODE_ERROR);
  
  const char *file = STACK_ARG(const char *, OFFSET_1);
  unsigned initial_size = STACK_ARG(unsigned, OFFSET_2);

  return create(file, initial_size);
}

static bool 
create (const char *file, unsigned initial_size)
{
  if (!is_valid_user_string ((char *) file, PGSIZE * MAX_USER_PAGES)) {
    exit(CODE_ERROR);
  }

  return filesys_create(file, initial_size);
}

static uint32_t
remove_handler(uint32_t *stack_pointer UNUSED)
{
  const char *file = STACK_ARG(const char *, OFFSET_1);

  return remove(file);
}

static bool
remove (const char *file ) 
{
  if (!is_valid_user_string((char *) file, PGSIZE * MAX_USER_PAGES)) {
    exit(CODE_ERROR);
  }

  return filesys_remove(file);
}

static uint32_t
open_handler(uint32_t *stack_pointer UNUSED)
{
  const char *file = STACK_ARG(const char *, OFFSET_1);

  return open(file);
}

static int
open (const char *file) 
{
  if (!is_valid_user_string((char *) file, PGSIZE * MAX_USER_PAGES)) {
    exit(CODE_ERROR);
  }

  struct file *f = filesys_open(file);
  
  if (f == NULL) {
    return CODE_ERROR;
  }

  struct fde *fde = malloc(sizeof(struct fde));
  if (fde == NULL) {
    file_close(f);
    return CODE_ERROR;
  }

  struct thread *cur = thread_current();
  fde->fd = cur->fd_next++;
  fde->file = f;

  if (hash_insert(&cur->fd_hashmap, &fde->elem) != NULL) {
    NOT_REACHED();
  }

  return fde->fd;
}

static uint32_t
filesize_handler(uint32_t *stack_pointer UNUSED)
{
  int fd = STACK_ARG(int, OFFSET_1);

  return filesize(fd);
}

static int 
filesize (int fd) 
{
  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return CODE_ERROR;
  }

  return file_length(f);
}

static uint32_t
read_handler(uint32_t *stack_pointer)
{
  if (!is_valid_user_buffer(stack_pointer, THREE_ARGS, ARG_SIZE)) 
    exit(CODE_ERROR);

  int fd = STACK_ARG(int, OFFSET_1);
  void *buffer = STACK_ARG(void *, OFFSET_2);
  unsigned size = STACK_ARG(unsigned, OFFSET_3);

  return read (fd, buffer, size);
}

static int
read (int fd, void *buffer, unsigned size) 
{
  if (!is_valid_user_buffer(buffer, size, sizeof (uint8_t)))
    exit(CODE_ERROR);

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
    return CODE_ERROR;
  }

  return file_read(f, buffer, size);
}

static uint32_t
write_handler(uint32_t *stack_pointer)
{
  if (!is_valid_user_buffer(stack_pointer, THREE_ARGS, ARG_SIZE)) 
    exit(CODE_ERROR);

  int fd = STACK_ARG(int, OFFSET_1);
  const void *buffer = STACK_ARG(const void *, OFFSET_2);
  unsigned size = STACK_ARG(unsigned, OFFSET_3);

  return write(fd, buffer, size);
}

static int 
write(int fd, const void *buffer, unsigned size) 
{
  if (!is_valid_user_buffer((void *) buffer, size, sizeof (uint8_t))) {
    exit(CODE_ERROR);
  }
  
  if (fd == STDOUT_FILENO) {
    // Writing to console (STDOUT)
    putbuf(buffer, size);
    return size;
  }

  struct file *file = process_get_file(fd);
  if (file == NULL) {
    return CODE_ERROR;
  }
  
  return file_write(file, buffer, size);
}

static uint32_t
seek_handler(uint32_t *stack_pointer)
{
  if (!is_valid_user_buffer(stack_pointer, TWO_ARGS, ARG_SIZE)) {
    exit(CODE_ERROR);
  }

  int fd = STACK_ARG(int, OFFSET_1);
  unsigned position = STACK_ARG(unsigned, OFFSET_2);

  seek(fd, position);
  return 0;
}

static void
seek (int fd, unsigned position)
{
  if (fd <= 1) {
    exit(CODE_ERROR);
  }

  struct file *f = process_get_file(fd);
  if (f == NULL) {
    exit(CODE_ERROR);
  }

  file_seek(f, position);
}

static uint32_t
tell_handler(uint32_t *stack_pointer UNUSED)
{
  int fd = STACK_ARG(int, OFFSET_1);

  return tell(fd);
}

static unsigned
tell (int fd)
{
  if (fd <= 1) {
    exit(CODE_ERROR);
  }

  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return CODE_ERROR;
  }

  return file_tell(f);
}

static uint32_t
close_handler(uint32_t *stack_pointer UNUSED)
{
  int fd = STACK_ARG(int, OFFSET_1);

  close(fd);
  return 0;
}

static void
close (int fd)
{
  if (fd <= 1) 
    exit(CODE_ERROR);

  struct thread *cur = thread_current();
  
  struct fde fde_temp;
  fde_temp.fd = fd;
  struct hash_elem *e = hash_find(&cur->fd_hashmap, &fde_temp.elem);

  if (e == NULL) {
    exit(CODE_ERROR);  // Invalid file descriptor.
  }

  /* Remove the fde from the hash table and free its memory. */
  struct fde *fde = hash_entry(e, struct fde, elem);
  hash_delete(&cur->fd_hashmap, &fde->elem);

  file_close(fde->file); 
  free(fde);
}

static uint32_t
mmap_handler (uint32_t *stack_pointer) {
  if (!is_valid_user_buffer(stack_pointer, TWO_ARGS, ARG_SIZE)) {
    exit(CODE_ERROR);
  }

  int fd = STACK_ARG(int, OFFSET_1);
  void *addr = STACK_ARG(void *, OFFSET_2);

  return mmap(fd, addr);
}

static uint32_t
munmap_handler (uint32_t *stack_pointer) {
  if (!is_valid_user_buffer(stack_pointer, TWO_ARGS, ARG_SIZE)) {
    exit(CODE_ERROR);
  }

  int mapid = STACK_ARG(int, OFFSET_1);

  munmap(mapid);
  return 0;
}

/* Verifies that a user address is non-NULL, within user space, and mapped
   in the current thread's page directory.
   Returns true if the address is valid and mapped, false otherwise. */
static bool
is_user_address_mapped (const void *uaddr) 
{
  if (uaddr == NULL) {
    return false;
  }

  if (!is_user_vaddr (uaddr)) {
    return false;
  }

  struct thread *t = thread_current ();

  /* Check if the address is mapped in the page directory. */
  return spt_elem_lookup(t, pg_round_down (uaddr)) != NULL;
}

/* Checks if a char * pointer, intended to be a string, is valid within user space.
   Ensures validity for each byte up to `max` characters or until a null terminator is found.
   Returns false if any address is invalid or if the null terminator does not appear
   within `max` characters. */
static bool
is_valid_user_string(const char *uaddr, int max) 
{
  for (int i = 0; i < max; i++) {
    /* Check if the address is valid at each page boundary. */
    if (i % PGSIZE == 0 && !is_user_address_mapped(uaddr + i)) {
      return false;
    }

    /* Check for the null terminator. */
    if (*(uaddr + i) == '\0') {
      return true;
    }
  }

  return false;
}

/* Verifies that a buffer of given size, starting at `uaddr`, lies within
   user space and is mapped in the page directory of the current thread. 
   Returns true if the entire buffer is valid, false otherwise. */
static bool 
is_valid_user_buffer(void *uaddr, int num_elements, int element_size) 
{
  int buffer_size = num_elements * element_size;
  uint8_t *start_addr = (uint8_t *) uaddr;
  uint8_t *end_addr = start_addr + buffer_size;

  /* Verify each page boundary within the buffer, starting from uaddr. */
  for (uint8_t *addr = start_addr; addr < end_addr; addr += PGSIZE) {
    if (!is_user_address_mapped(addr)) {
      return false;
    }
  }

  /* Check the end of the buffer. */
  return is_user_address_mapped(end_addr);
}

/* Cleanup function for each file descriptor entry */
static void fd_entry_cleanup(struct hash_elem *e, void *aux UNUSED) {
  struct fde *fde = hash_entry(e, struct fde, elem);
  file_close(fde->file);
  free(fde);
}
