#ifndef VM_PAGE_H
#define VM_PAGE_H

#include <hash.h>
#include "filesys/off_t.h"
#include "threads/synch.h"
#include "threads/thread.h"

struct list shared_pages_table;
struct lock shared_pages_lock;

/* Types of supplemental page table entries. */
enum spt_elem_type
{
  FILE,
  ZERO,   /* Zero-initialized page. */
  SWAP,   /* Swapped-out page. */
  MMAP    /* Memory-mapped file page. */
};

/* Supplemental page table entry structure. */
struct spt_elem
{
  void *upage;              /* User virtual address. */

  /* Associated frame table entry. Set in page fault handler, otherwise NULL. */
  struct ft_elem *frame;

  bool is_writable;
  bool is_shared;
  enum spt_elem_type type;  /* Type of the page */
  struct lock lock;         /* Lock for synchronizing access to this entry. */

  uint32_t read_bytes;
  struct file *file;        /* File associated with the page. */
  off_t offset;             /* Offset in the file for this page. */

  size_t slot;              /* Swap slot if the page is swapped out. */
  struct hash_elem elem;    /* Hash table element for the SPT. */
  struct list_elem shared_elem;    /* Shared list element for the SPT. */
};

bool shared_pages_init(void);
struct spt_elem *spt_elem_init (void *upage);
unsigned spt_hash (const struct hash_elem *e, void * UNUSED);
bool spt_cmp (const struct hash_elem *, const struct hash_elem *, void * UNUSED);
struct spt_elem *spt_elem_lookup (struct thread *t, void *upage);
struct spt_elem *find_shared_page(struct file *file, off_t offset);
void free_spt (struct hash_elem *e, void * UNUSED);

#endif