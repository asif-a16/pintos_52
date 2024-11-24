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
  struct hash_elem table_elem;
};

struct lock ft_lock;

bool frame_init (void);
void *frame_allocate (void *);
unsigned frame_hash (const struct hash_elem *, void * UNUSED);
bool frame_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
void frame_free (void *);

#endif