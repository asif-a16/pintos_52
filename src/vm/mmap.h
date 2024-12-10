#ifndef VM_MMAP_H
#define VM_MMAP_H

#include "threads/palloc.h"
#include "threads/synch.h"
#include "threads/thread.h"
#include "lib/kernel/hash.h"
#include "userprog/syscall.h"
#include "vm/frame.h"

typedef int mapid_t;

/* Represents a memory-mapped file in the process's address space. */
struct mmap {
  mapid_t mapid;         /* Unique identifier for the mapping */
  struct file *file;     /* Pointer to the file being mapped */
  void *uaddr;           /* Start address of the mapping in user space */
  struct hash_elem elem; /* Hash table element */
  long file_length;      /* Length of the mapped file */
};

struct mmap *mmap_init (struct file *f, void *uaddr, long);
mapid_t mmap (int fd, void *addr);
void munmap (mapid_t);
unsigned mmap_hash (const struct hash_elem *e, void * UNUSED);
bool mmap_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
void free_mmap (struct hash_elem *e, void * UNUSED);

#endif