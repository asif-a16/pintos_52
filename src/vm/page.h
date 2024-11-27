#ifndef VM_PAGE_H
#define VM_PAGE_H

#include <hash.h>
#include "filesys/off_t.h"
#include "threads/synch.h"
#include "threads/thread.h"

enum spt_elem_type
{
  FILE,
  ZERO,
  SWAP,
  MMAP
};

struct spt_elem
{
  void *upage;
  bool writable;
  enum spt_elem_type type;
  struct lock lock;

  uint32_t read_bytes;
  struct file *file;
  off_t offset;

  size_t slot;
  struct hash_elem elem;
};

struct spt_elem *spt_elem_init (void *upage);
unsigned spt_hash (const struct hash_elem *e, void * UNUSED);
bool spt_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
struct spt_elem *spt_elem_lookup (struct thread *t, void *upage);
void free_spt (struct hash_elem *e, void * UNUSED);

#endif