#ifndef _STDDEF_H
#define _STDDEF_H

/*
 * Standard definitions for Jofmodore SixtyEight (vbcc, m68k),
 * shared by the kernel and applications.
 */

#define NULL ((void *)0)

typedef unsigned long size_t;

// The offset in bytes of member in the struct type
#define offsetof(type, member) ((size_t)&(((type *)0)->member))

#endif
