#include "vm/stack_growth.h"
#include "threads/palloc.h"
#include "threads/vaddr.h"
#include "vm/frame.h"
#include "vm/page.h"

#define STACK_LIMIT (1 << 23) /* Default stack limit (8 MB) */


/* Checks if a fault address is a valid stack access. 
Valid if within stack limit and matches stack growth patterns.  */
bool
is_stack_access (void *fault_addr, void *esp)
{
  // Ensure fault address is within the stack and matches valid patterns
  return PHYS_BASE - fault_addr < STACK_LIMIT &&
         (esp - 4 == fault_addr ||  // Single value push
          esp - 32 == fault_addr || // Multi-value push
          esp <= fault_addr);       // Growth above stack pointer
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
  spt_elem->frame = NULL;
  hash_insert (&thread_current ()->spt, &spt_elem->elem);
  
  lock_acquire (&ft_lock);
  void *kpage = frame_allocate (upage, spt_elem);

  if (kpage == NULL) {
    lock_release (&ft_lock);
    return false;
  }

  struct ft_elem *ft_elem = get_frame(kpage);
  if (ft_elem == NULL) {
    lock_release(&ft_lock);
    return false;
  }

  ft_elem->is_pinned = true; // Pin the frame during the stack growth operation.
  bool success = frame_install (upage, kpage, true);
  ft_elem->is_pinned = false; 

  if (!success) {
    frame_free (kpage);
  }

  lock_release (&ft_lock);
  return success;
}