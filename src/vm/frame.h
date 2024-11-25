#ifndef VM_FRAME_H
#define VM_FRAME_H

#include <list.h>
#include <hash.h>
#include "threads/thread.h"
#include "threads/synch.h"

struct ft_elem
{
  void *kpage;
  void *upage;
  struct thread *owner;
  bool evictable;

  struct hash_elem table_elem;
  struct list_elem evict_elem;
};

struct lock ft_lock;

bool frame_init (void);
void *frame_allocate (void *upage, bool evictable);
unsigned frame_hash (const struct hash_elem *e, void * UNUSED);
bool frame_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
void frame_delete (struct ft_elem *f);
void frame_free (void *kpage);
bool frame_install (void *upage, void *kpage, bool writable);
void frame_evict (void);

#endif