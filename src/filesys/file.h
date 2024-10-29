#ifndef FILESYS_FILE_H
#define FILESYS_FILE_H

#include "filesys/off_t.h"
#include <stdbool.h>
#include <hash.h>

/* An open file. */
struct file 
{
  struct inode *inode;           /* File's inode. */
  off_t pos;                     /* Current position. */
  bool deny_write;               /* Has file_deny_write() been called? */
  int fd;                        /* File descriptor associated with the file. */
  struct hash_elem fd_hash_elem; /* Hash element for storing the file in the file descriptor hash table. */
};

struct inode;

/* Opening and closing files. */
struct file *file_open (struct inode *);
struct file *file_reopen (struct file *);
void file_close (struct file *);
struct inode *file_get_inode (struct file *);

/* Reading and writing. */
off_t file_read (struct file *, void *, off_t);
off_t file_read_at (struct file *, void *, off_t size, off_t start);
off_t file_write (struct file *, const void *, off_t);
off_t file_write_at (struct file *, const void *, off_t size, off_t start);

/* Preventing writes. */
void file_deny_write (struct file *);
void file_allow_write (struct file *);

/* File position. */
void file_seek (struct file *, off_t);
off_t file_tell (struct file *);
off_t file_length (struct file *);

/* File comparison and hashing */
bool file_compare (struct file *, struct file *);
unsigned file_hash (struct file *);

#endif /* filesys/file.h */
