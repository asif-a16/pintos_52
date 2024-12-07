#include "vm/mmap.h"
#include "vm/page.h"
#include "stdint.h"
#include "filesys/file.h"
#include "filesys/filesys.h"
#include "threads/malloc.h"
#include "threads/vaddr.h"
#include "userprog/pagedir.h"
#include "userprog/process.h"

#define ERROR     -1
#define ZERO_BYTES 0
#define ADDR_ZERO  0

struct mmap *
mmap_init (struct file *f, void *uaddr, long file_length)
{
  struct thread *t = thread_current();
  struct mmap *mmap = malloc (sizeof (struct mmap));
  mmap->file = f;
  mmap->uaddr = uaddr;
  mmap->mapid = t->mapid_counter;
  mmap->file_length = file_length;
  hash_insert (&t->mmap_table, &mmap->elem);
  return mmap;
}

/* Maps the file identified by fd into the process's virtual address space,
   starting at the specified addr, with the file's contents mapped to consecutive
   virtual pages. */
mapid_t
mmap (int fd, void *addr) {
  struct thread *t = thread_current();

  // Validate parameters
  if (addr == ADDR_ZERO || pg_ofs(addr) != ZERO_BYTES || fd <= 1) {
    return ERROR;
  }

  struct file *f = process_get_file(fd);
  if (f == NULL) {
    return ERROR;
  }

  int file_len = file_length(f);
  if (file_len == 0) {
    return ERROR;
  }

  int page_num = ((size_t) pg_round_up((const void *) file_len) / PGSIZE);

  // Verify addresses are not occupied or mapped
  lock_acquire(&t->spt_lock); // Lock SPT for modification
  void *upage;
  int i = 0;
  for (upage = addr; i < page_num; i++, upage += PGSIZE) {
    if (spt_elem_lookup(t, upage) != NULL || pagedir_get_page(t->pagedir, upage) != NULL) {
      lock_release(&t->spt_lock);
      return ERROR;
    }
  }

  // Prepare file copy and initialize mappings
  upage = addr;
  struct file *file_copy = file_reopen(f);
  if (file_copy == NULL) {
    lock_release(&t->spt_lock);
    return ERROR;
  }

  struct mmap *mmap = mmap_init(file_copy, addr, file_len);
  if (mmap == NULL) {
    file_close(f);
    lock_release(&t->spt_lock);
    return ERROR;
  }

  uint32_t read_bytes = file_len;
  off_t offset = 0;
  while (read_bytes > 0) {
    size_t page_read_bytes = read_bytes < PGSIZE ? read_bytes : PGSIZE;
    struct spt_elem *spt_elem = spt_elem_init(upage);
    if (spt_elem == NULL) {
      lock_release(&t->spt_lock);
      return ERROR;
    }

    // Initialize SPT entry
    spt_elem->file = file_copy;
    spt_elem->read_bytes = page_read_bytes;
    spt_elem->is_writable = true;
    spt_elem->type = MMAP;
    spt_elem->offset = offset;

    struct hash_elem *e = hash_replace(&t->spt, &spt_elem->elem);
    if (e != NULL) {
      struct spt_elem *entry = hash_entry(e, struct spt_elem, elem);
      free(entry);
    }

    read_bytes -= page_read_bytes;
    offset += PGSIZE;
    upage += PGSIZE;
  }

  t->mapid_counter++;
  lock_release(&t->spt_lock); // Unlock SPT after modification
  return mmap->mapid;
}

static void
free_mmap_components (struct mmap *m)
{
  struct thread *t = thread_current ();
  int page_num = ((size_t) pg_round_up ((const void *) m->file_length) / PGSIZE);
  void *upage;
  int i = 0;
  for (upage = m->uaddr; i < page_num; i++, upage += PGSIZE) {
    struct spt_elem *spt_elem = spt_elem_lookup (t, upage);
    if (spt_elem != NULL) {
      /* If the page is dirty, write it back to the file. */
      if (pagedir_is_dirty (t->pagedir, upage)) {
        lock_acquire (&spt_elem->lock);
        file_seek (m->file, spt_elem->offset);
        file_write (m->file, upage, spt_elem->read_bytes);
        lock_release (&spt_elem->lock);
      }
      if (pagedir_get_page (t->pagedir, upage) != NULL) {
        lock_acquire (&ft_lock);
        frame_free (pagedir_get_page (t->pagedir, upage));
        lock_release (&ft_lock);
      }
      hash_delete (&t->spt, &spt_elem->elem);
      free (spt_elem);
    }
  }
  file_close (m->file);
}

/* Unmaps the mapping identified by mapid, which must be a valid,
   active mapping ID returned by mmap for the same process. */
void 
munmap(mapid_t mapid) {
  struct thread *t = thread_current();

  lock_acquire(&t->spt_lock); // Lock SPT for modification
  struct mmap m;
  struct hash_elem *e;

  m.mapid = mapid;
  e = hash_find(&t->mmap_table, &m.elem);
  if (e == NULL) {
    lock_release(&t->spt_lock);
    return;
  }

  struct mmap *target_mmap = hash_entry(e, struct mmap, elem);
  if (target_mmap == NULL) {
    lock_release(&t->spt_lock);
    return;
  }

  free_mmap_components(target_mmap);
  hash_delete(&t->mmap_table, &target_mmap->elem);
  free(target_mmap);
  lock_release(&t->spt_lock);
}

unsigned
mmap_hash (const struct hash_elem *e, void *aux UNUSED)
{
  return hash_int (hash_entry (e, struct mmap, elem)->mapid);
}

bool
mmap_cmp (const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED)
{
  return hash_entry (a, struct mmap, elem)->mapid 
       < hash_entry (b, struct mmap, elem)->mapid;
};

void
free_mmap (struct hash_elem *e, void *aux UNUSED)
{
  struct mmap *mmap = hash_entry (e, struct mmap, elem);
  free_mmap_components (mmap);
  free (mmap);
}