#include "vm/frame.h"
#include "vm/page.h"
#include "devices/swap.h"
#include "threads/malloc.h"
#include "threads/palloc.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "userprog/pagedir.h"
#include "filesys/file.h"
#include <stdio.h>
#include "userprog/syscall.h"

#define NO_REFERENCES 0

static struct hash frame_table;
static struct list eviction_queue;
static struct list_elem *cur;

void remove_shared_page(void);
static bool try_evict_frame(struct ft_elem *f);
static void handle_eviction(struct ft_elem *f, struct thread *owner);
static void write_back_or_swap(struct spt_elem *entry, struct ft_elem *f, bool is_writable_and_dirty);

static unsigned
frame_hash (const struct hash_elem *e, void *aux UNUSED)
{
  return hash_ptr (hash_entry (e, struct ft_elem, table_elem)->kpage);
}

static bool
frame_cmp (const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED)
{
  return hash_entry (a, struct ft_elem, table_elem)->kpage < hash_entry (b, struct ft_elem, table_elem)->kpage;
}

static void
frame_delete(struct ft_elem *f) {
  remove_shared_page();
  list_remove(&f->evict_elem);
  hash_delete(&frame_table, &f->table_elem);
  palloc_free_page(f->kpage);
  if (cur == &f->evict_elem) {
    *cur = f->evict_elem;
  }
  free(f);
}

static void
inc_eviction_queue (void)
{
  if (cur == NULL || list_next (cur) == list_end (&eviction_queue)) {
    cur = list_begin (&eviction_queue);
    return;
  }
  cur = list_next (cur);
}

static void
frame_evict(void)
{
  while (true) {
    inc_eviction_queue();
    struct ft_elem *f = list_entry(cur, struct ft_elem, evict_elem);

    // Skip pinned frames
    if (f->is_pinned) {
      continue;
    }

    if (try_evict_frame(f)) {
      return;
    }
  }
}

static bool
try_evict_frame(struct ft_elem *f)
{
  struct thread *owner = f->owner;
  lock_acquire(&owner->spt_lock); // Synchronize access to the owner's SPT

  if (pagedir_is_accessed(owner->pagedir, f->upage) ||
      pagedir_is_accessed(owner->pagedir, f->kpage)) {
    // Second-chance: Clear accessed bits and give the frame another chance
    pagedir_set_accessed(owner->pagedir, f->upage, false);
    pagedir_set_accessed(owner->pagedir, f->kpage, false);
    lock_release(&owner->spt_lock);
    return false;
  }

  handle_eviction(f, owner);
  lock_release(&owner->spt_lock);
  return true;
}

static void
handle_eviction(struct ft_elem *f, struct thread *owner)
{
  bool is_writable_and_dirty =
      pagedir_is_writable(owner->pagedir, f->upage) &&
      (pagedir_is_dirty(owner->pagedir, f->upage) ||
       pagedir_is_dirty(owner->pagedir, f->kpage));
  pagedir_clear_page(owner->pagedir, f->upage);

  struct spt_elem *entry = spt_elem_lookup(owner, f->upage);
  if (entry != NULL) {
    lock_acquire(&entry->lock); // Synchronize modifications to the entry
    write_back_or_swap(entry, f, is_writable_and_dirty);
    lock_release(&entry->lock);
  }

  frame_delete(f);
}

static void
write_back_or_swap(struct spt_elem *entry, struct ft_elem *f, bool is_writable_and_dirty)
{
  if (is_writable_and_dirty) {
    if (entry->type == MMAP) {
      file_seek(entry->file, entry->offset);
      file_write(entry->file, f->kpage, entry->read_bytes);
    }
    else {
      size_t slot = swap_out(f->kpage);
      entry->type = SWAP;
      entry->slot = slot;
      entry->is_writable = true;
    }
  }
}

bool frame_init (void)
{
  list_init (&eviction_queue);
  lock_init (&ft_lock);
  cur = NULL;
  return hash_init (&frame_table, frame_hash, frame_cmp, NULL);
}

/* Allocates a new frame for a user page, adds it to the frame table, 
   and the eviction queue. Returns the frame's kernel address or NULL 
   if no free frame is available. */
void *
frame_allocate(void *upage, struct spt_elem *spte) {
  if (spte->type == FILE && !spte->is_writable) {
    // Check if a shared page already exists
    struct spt_elem *shared_spte = find_shared_page(spte->file, spte->offset);
    if (shared_spte != NULL) {
      // Found a shared frame, increment reference count
      struct ft_elem *shared_frame = shared_spte->frame;
      ASSERT(shared_frame != NULL);

      shared_frame->ref_count++;
      return shared_frame->kpage;
    }
  }

  // Allocate a physical page
  void *kpage = palloc_get_page(PAL_USER | PAL_ZERO);
  if (kpage == NULL) {
    frame_evict();
    kpage = palloc_get_page(PAL_USER | PAL_ZERO);
    if (kpage == NULL) {
      return NULL;
    }
  }

  // Create a new frame table entry
  struct ft_elem *f = malloc(sizeof(struct ft_elem));
  f->kpage = kpage;
  f->upage = upage;
  f->owner = thread_current();
  f->ref_count = 1; // Initial reference count
  f->is_pinned = false;
  spte->frame = f;

  // Add to eviction queue and frame table
  list_push_back(&eviction_queue, &f->evict_elem);
  hash_insert(&frame_table, &f->table_elem);

  // If not writable, add to shared pages table
  if (spte->type == FILE && !spte->is_writable) {
    spte->is_shared = true;
    lock_acquire(&shared_pages_lock);
    list_push_back(&shared_pages_table, &spte->shared_elem);
    lock_release(&shared_pages_lock);
  }

  return kpage;
}

/* Retrieves the frame table entry for a given kernel page. 
   Returns a pointer to the frame entry, or NULL if not found. */
struct ft_elem *get_frame(void *kpage) {
  struct ft_elem temp;
  temp.kpage = kpage; // Temporary element for lookup

  struct hash_elem *e = hash_find(&frame_table, &temp.table_elem);
  if (e == NULL) {
    return NULL; // Frame not found
  }

  return hash_entry(e, struct ft_elem, table_elem);
}

void
frame_free (void *kpage)
{
  struct ft_elem *f = get_frame(kpage);

  if (--f->ref_count > NO_REFERENCES) {
    // Frame is shared and in use
    return;
  }
  
  pagedir_clear_page (f->owner->pagedir, f->upage);
  f->to_be_freed = true;
  frame_delete (f);
}

void
remove_shared_page(void) 
{
  lock_acquire(&shared_pages_lock); // Synchronize global access.
  struct list_elem *e;
  for (e = list_begin (&shared_pages_table); e != list_end (&shared_pages_table); e = list_next (e)) {
    struct spt_elem *f = list_entry (e, struct spt_elem, shared_elem);

    if (f == NULL) {
      continue;
    }
    if (f->frame == NULL)
    {
      continue;
    }
    

    if (f->frame->to_be_freed) {
      list_remove(e);
      lock_release(&shared_pages_lock);
      return;
    }
  }

  lock_release(&shared_pages_lock);
}

bool
frame_install (void *upage, void *kpage, bool writable)
{
  return pagedir_set_page (thread_current ()->pagedir, upage, kpage, writable);
}