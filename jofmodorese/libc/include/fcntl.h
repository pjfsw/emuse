#ifndef _FCNTL_H
#define _FCNTL_H

// Flags for open (and sysopen in the kernel), with the same values as in
// POSIX/Linux: one of the access modes, optionally OR'd with O_CREAT and O_TRUNC

#define O_RDONLY    0           // Read only
#define O_WRONLY    1           // Write only
#define O_RDWR      2           // Read and write
#define O_ACCMODE   3           // The bits of the access mode
#define O_CREAT     0100        // Create the file if it does not exist
#define O_TRUNC     01000       // With write access: the file starts empty (its clusters are reused)

/*
 * Open the file at path (see path.h) with flags. With O_CREAT it is
 * created if it does not exist; a mode after flags is allowed, as in
 * POSIX, but not used: there are no permissions. Returns a file
 * descriptor, or -1 with the reason in errno (ENOENT, ENOTDIR, EISDIR,
 * EROFS, EACCES for a read-only file to be written, EMFILE, EBUSY if it
 * is open for writing, or to be written and open at all, EINVAL for a
 * name the file system can not hold, ENOSPC...).
 */
int open(const char *path, int flags, ...);

#endif
