#ifndef _ERRNO_H
#define _ERRNO_H

#include <errors.h>             // The error codes: ENOENT, EIO, ... (the kernel's)

// Why the last libc call that failed did so: a positive code (ENOENT),
// as in POSIX. Calls that fail return -1 and set it; others leave it
// alone. One per program: each program links its own libc
extern int errno;

#endif
