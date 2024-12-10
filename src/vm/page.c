#include "vm/page.h"
#include "vm/frame.h"
#include "threads/malloc.h"
#include "threads/thread.h"
#include "userprog/pagedir.h"
#include "devices/swap.h"

unsigned shared_spt_hash(const struct hash_elem *e, void *aux UNUSED);
bool shared_spt_cmp(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED);

bool
shared_pages_init(void) {
  list_init(&shared_pages_table);
  lock_init(&shared_pages_lock);
  return true;
}

struct spt_elem *
spt_elem_init (void *upage)
{
  struct spt_elem *spt_elem = malloc (sizeof (struct spt_elem));
  lock_init (&spt_elem->lock);
  if (spt_elem == NULL) {
    return NULL;
  }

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
  return hash_entry (a, struct spt_elem, elem)->upage < hash_entry (b, struct spt_elem, elem)->upage;
}
struct spt_elem *
spt_elem_lookup (struct thread *t, void *upage)
{
  struct spt_elem spt_elem;
  spt_elem.upage = upage;
  struct hash_elem *e = hash_find (&t->spt, &spt_elem.elem);

  if (e == NULL) {
    return NULL;
  }

  return hash_entry (e, struct spt_elem, elem);
}

struct spt_elem *
find_shared_page(struct file *file, off_t offset) 
{
  lock_acquire(&shared_pages_lock); // Synchronize global access.
  struct list_elem *e;
  for (e = list_begin (&shared_pages_table); e != list_end (&shared_pages_table); e = list_next (e)) {
    struct spt_elem *f = list_entry (e, struct spt_elem, shared_elem);

    if (f == NULL) {
      continue;
    }

    if (f->frame == NULL) {
      continue;
    }
    
    if (f->file == NULL) {
      continue;
    }

    if (file_hash(f->file) == file_hash(file) && f->offset == offset && !f->is_writable) {
      lock_release(&shared_pages_lock);
      return f;
    }
  }

  lock_release(&shared_pages_lock);
  return NULL;
}

void
free_spt (struct hash_elem *e, void *aux UNUSED)
{
  struct spt_elem *spt_elem = hash_entry (e, struct spt_elem, elem);
  void *kpage = pagedir_get_page (thread_current ()->pagedir, spt_elem->upage);

  if (kpage != NULL) {
    lock_acquire (&ft_lock);
    frame_free (kpage);
    lock_release (&ft_lock);
  }

  if (spt_elem->type == SWAP) {
    swap_drop (spt_elem->slot);
  }

  free (spt_elem);
}