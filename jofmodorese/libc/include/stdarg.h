#ifndef _STDARG_H
#define _STDARG_H

// The arguments after the last named one, for functions such as printf.
// vbcc passes all arguments on the stack, the first one at the lowest
// address, each in a multiple of 4 bytes.

typedef unsigned char *va_list;

#define __va_size(type) ((sizeof(type) + 3) & ~3)

#define va_start(list, last)    ((list) = (va_list)(&(last) + 1))
#define va_arg(list, type)      (*(type *)(((list) += __va_size(type)) - __va_size(type)))
#define va_copy(to, from)       ((to) = (from))
#define va_end(list)            ((list) = 0)

#endif
