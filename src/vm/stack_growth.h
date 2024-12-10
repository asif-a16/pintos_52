#ifndef VM_STACK_GROWTH_H
#define VM_STACK_GROWTH_H

#include <stdbool.h>

bool is_stack_access (void *fault_addr, void *esp);
bool stack_grow (void *);

#endif