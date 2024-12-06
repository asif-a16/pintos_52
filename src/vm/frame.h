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
  bool is_pinned;

  struct hash_elem table_elem;
  struct list_elem evict_elem;
};

struct lock ft_lock;

bool frame_init (void);
void *frame_allocate (void *upage, bool evictable);
void frame_free (void *kpage);
bool frame_install (void *upage, void *kpage, bool writable);
struct ft_elem *get_frame(void *kpage);

#endif