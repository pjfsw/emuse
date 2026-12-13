#ifndef ARCH_H
#define ARCH_H

#ifdef __VBCC__
#define REG(r) __reg(r)
#else
#define REG(r)
#endif

#define NULL ((void *)0)     // As in stddef.h: a macro may only be defined twice identically

#endif
