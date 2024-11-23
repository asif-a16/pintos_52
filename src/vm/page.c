#include "vm/page.h"
#include "vm/frame.h"
#include "threads/malloc.h"
#include "threads/thread.h"
#include "userprog/pagedir.h"
#include "devices/swap.h"

struct spt_elem *
spt_elem_init (void *upage)
{
  struct spt_elem *spt_elem = malloc (sizeof (struct spt_elem));
  lock_init (&spt_elem->lock);
  if (spt_elem == NULL)
    return NULL;

  spt_elem->upage = upage;
  return spt_elem;
}

unsigned
spt_hash (const struct hash_elem *e, void *aux UNUSED)
{
  return hash_ptr (hash_entry (e, struct spt_elem, elem)->upage);
}

bool
spt_cmp (const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED)
{
  return (hash_entry (a, struct spt_elem, elem)->upage < hash_entry (b, struct spt_elem, elem)->upage);
}

struct spt_elem *
spt_elem_lookup (struct thread *t, void *upage)
{
  struct spt_elem *spt_elem;
  spt_elem.upage = upage;
  struct hash_elem *e = hash_find (&t->spt, &spt_elem.elem);

  if (e == NULL)
  {
    return NULL;
  }

  
  return hash_entry (e, struct spt_elem, elem);
}

void
free_spt (struct hash_elem *e, void *aux UNUSED)
{
  struct spt_elem *spt_elem = hash_entry (e, struct spt_elem, elem);
  void *kpage = pagedir_get_page (thread_current ()->pagedir, spt_elem->upage);

  if (kpage != NULL)
  {
    frame_free (kpage);
  }

  if (spt_elem->type == SWAP)
  {
    swap_drop (spt_elem->slot);
  }

  free (spt_elem);
}