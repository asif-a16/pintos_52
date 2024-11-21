#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

void syscall_init (void);
void exit(int status);

struct lock fs_global_lock; /* Lock for accessing filesys code */

#endif /* userprog/syscall.h */
