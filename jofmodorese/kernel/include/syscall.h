#ifndef SYSCALL_H
#define SYSCALL_H

#include <arch.h>

/*
 * System call numbers, the index in syscall_table (src/syscall.c).
 * Function number in d0, argument in d1, result in d0.
 */
#define SYS_EXIT    0

REG("d0") int syscall1(REG("d0") int nr, REG("d1") int arg)
INLINE_ASM("\ttrap\t#0");

// Exit task
#define sysexit(exit_code) syscall1(SYS_EXIT,(exit_code))

#endif
