#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

void syscall_init (void);

#define STDIN_FILENO  0   // Standard input (stdin)
#define STDOUT_FILENO 1   // Standard output (stdout)
#define STDERR_FILENO 2   // Standard error (stderr)
#define NO_SYSCALLS 13    // Total number of syscalls

#define EXIT_ERROR -1

void exit(int status);

#endif /* userprog/syscall.h */
