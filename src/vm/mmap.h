#ifndef VM_MMAP_H
#define VM_MMAP_H

#include "threads/palloc.h"
#include "threads/synch.h"
#include "threads/thread.h"
#include "lib/kernel/hash.h"
#include "userprog/syscall.h"
#include "vm/frame.h"

typedef int mapid_t;

struct mmap {
  mapid_t mapid;
  struct file *file;
  void *uaddr;
  struct hash_elem elem;
  long file_length;
};

struct mmap *mmap_init (struct file *f, void *uaddr, long);
mapid_t mmap (int fd, void *addr);
void munmap (mapid_t);
unsigned mmap_hash (const struct hash_elem *e, void * UNUSED);
bool mmap_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
void free_mmap (struct hash_elem *e, void * UNUSED);

#endif