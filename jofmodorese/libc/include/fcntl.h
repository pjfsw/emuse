#ifndef _FCNTL_H
#define _FCNTL_H

// Flags for open (and sysopen in the kernel), with the same values as in
// POSIX/Linux: one of the access modes, optionally OR'd with O_TRUNC

#define O_RDONLY    0           // Read only
#define O_WRONLY    1           // Write only
#define O_RDWR      2           // Read and write
#define O_ACCMODE   3           // The bits of the access mode
#define O_TRUNC     01000       // With write access: the file starts empty (its clusters are reused)

/*
 * Open the file at path (see path.h) with flags. The file must exist.
 * Returns a file descriptor, or -1 with the reason in errno (ENOENT,
 * ENOTDIR, EISDIR, EROFS, EMFILE...).
 */
int open(const char *path, int flags);

#endif
