#ifndef SYSCALL_H
#define SYSCALL_H

#include <arch.h>

REG("d0") int syscall1(REG("d0") int nr, REG("d1") int arg)
INLINE_ASM("\ttrap\t#0");

// Exit task
#define sysexit(exit_code) syscall1(0,(exit_code))

#endif
