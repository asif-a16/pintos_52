#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

void syscall_init (void);

#define EXIT_ERROR -1

void exit(int status);

#endif /* userprog/syscall.h */
