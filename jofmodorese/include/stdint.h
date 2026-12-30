#ifndef _STDINT_H
#define _STDINT_H

/*
 * Fixed width integer types for Jofmodore SixtyEight (vbcc, m68k),
 * shared by the kernel and applications.
 */

typedef unsigned char  uint8_t;
typedef unsigned short uint16_t;
typedef unsigned long  uint32_t;
typedef unsigned long long uint64_t;
typedef signed char    int8_t;
typedef short          int16_t;
typedef long           int32_t;
typedef long long      int64_t;

#endif
