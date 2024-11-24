#include "vm/frame.h"
#include "threads/malloc.h"
#include "threads/palloc.h"
#include "userprog/pagedir.h"
#include <stdio.h>

static struct hash frame_table;

bool frame_init (void)
{
  lock_init (&ft_lock);
  return hash_init (&frame_table, frame_hash, frame_cmp, NULL);
}

void *
frame_allocate (void *upage)
{
  void *kpage = palloc_get_page (PAL_USER | PAL_ZERO);
  if (kpage == NULL) {
    return NULL;
  }

  struct ft_elem *f = malloc (sizeof (struct ft_elem));
  f->kpage = kpage;
  f->upage = upage;
  f->owner = thread_current ();

  hash_insert (&frame_table, &f->table_elem);
  return kpage;
}

unsigned
frame_hash (const struct hash_elem *e, void *aux UNUSED)
{
  return hash_ptr (hash_entry (e, struct ft_elem, table_elem)->kpage);
}

bool
frame_cmp (const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED)
{
  return hash_entry (a, struct ft_elem, table_elem)->kpage < hash_entry (b, struct ft_elem, table_elem)->kpage;
}

void
frame_free (void *kpage)
{
  struct ft_elem t;
  t.kpage = kpage;
  struct ft_elem *f = hash_entry (hash_find (&frame_table, &t.table_elem), struct ft_elem, table_elem);
  pagedir_clear_page (f->owner->pagedir, f->upage);
  hash_delete (&frame_table, &f->table_elem);
  palloc_free_page (f->kpage);
  free (f);
}