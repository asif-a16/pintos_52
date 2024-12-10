#ifndef VM_FRAME_H
#define VM_FRAME_H

#include <list.h>
#include <hash.h>
#include "threads/thread.h"
#include "threads/synch.h"
#include "vm/page.h"

struct ft_elem {
  void *kpage;             /* Kernel virtual address of the frame. */
  void *upage;             /* User virtual address associated with the frame. */
  struct thread *owner;    /* Owning thread of the frame. */
  struct hash_elem table_elem; /* Hash table element for the frame table. */
  struct list_elem evict_elem; /* List element for eviction queue. */
  int ref_count;           /* Reference count for shared frames. */
  bool is_pinned;          /* Whether the frame is pinned and cannot be evicted. */
  bool to_be_freed;
};

struct lock ft_lock;

bool frame_init (void);
void *frame_allocate(void *upage, struct spt_elem *spte);
void frame_free (void *kpage);
bool frame_install (void *upage, void *kpage, bool writable);
struct ft_elem *get_frame(void *kpage);

#endif