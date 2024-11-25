#include "vm/stack_growth.h"
#include "threads/palloc.h"
#include "threads/vaddr.h"
#include "vm/frame.h"
#include "vm/page.h"

#define STACK_LIMIT (1 << 23) /* Default stack limit (8 MB) */

bool
is_stack_access (void *fault_addr, void *esp)
{
  return PHYS_BASE - fault_addr < STACK_LIMIT && (esp - 4 == fault_addr || esp - 32 == fault_addr || esp <= fault_addr);
}

bool
stack_grow (void *fault_addr)
{
  void *upage = pg_round_down (fault_addr);
  struct spt_elem *spt_elem = spt_elem_init (upage);
  if (spt_elem == NULL) {
    free_spt (&spt_elem->elem, NULL);
    return false;
  }

  spt_elem->type = ZERO;
  hash_insert (&thread_current ()->spt, &spt_elem->elem);
  
  lock_acquire (&ft_lock);
  void *kpage = frame_allocate (upage, true);

  if (kpage == NULL) {
    lock_release (&ft_lock);
    return false;
  }

  bool success = frame_install (upage, kpage, true);

  if (!success) {
    frame_free (kpage);
  }

  lock_release (&ft_lock);
  return success;
}