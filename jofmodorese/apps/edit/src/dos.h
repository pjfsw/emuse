#ifndef DOS_H
#define DOS_H

#include "arch.h"
#include "stdint.h"

// Error values the dos functions return. The same as -ENOENT and so on in the
// kernel's errors.h, so the kernel build passes them on unchanged. The
// legacy build can not see errors.h, so they are named here
#define DOS_ERROR_NOT_SUPPORTED (-1)    // The legacy build (BIOS) can not write files
#define DOS_ERROR_NOT_FOUND     (-2)    // No such file: -ENOENT
#define DOS_ERROR_BUSY          (-16)   // Open in another program: -EBUSY
#define DOS_ERROR_IS_DIRECTORY  (-21)   // Not a file: -EISDIR
#define DOS_ERROR_NO_SPACE      (-28)   // The disk is full: -ENOSPC

typedef struct {
    void *fsPtr;
    uint32_t partitionId;
    void *sectorBufferPtr;
    uint32_t firstSector;
    uint32_t currentBlock;
    uint32_t nextSector;
    uint16_t offset;
    uint32_t bytesRemaining;
    uint8_t attr;
    uint8_t reserved;    
} DosCtx;

/**
 * Create context for existing file or directory
 * 
 * ctx - Pointer to target context
 * path - The path (directory or file)
 * 
 * Return 0 on success or < 0 on error, DOS_ERROR_NOT_FOUND if it does not exist
 */
extern int32_t REG("d0") dosCreateCtx(REG("a0") DosCtx *ctx, REG("a1") const char *path);

/**
 * Read bytes from file
 * 
 * ctx - File context
 * buffer - Preallocated buffer 
 * length - The number of bytes to read
 * 
 * Returns number of bytes read, or 0 if end of file, or negative value if error
 */
extern int32_t REG("d0") dosReadFile(REG("a0") DosCtx *ctx, REG("a1") void *buffer, REG("d0") uint32_t length);

/**
 * Open an existing file for writing, emptied first
 *
 * ctx - Pointer to target context
 * path - The file
 *
 * Return 0 on success or < 0 on error. The legacy build (BIOS) can not
 * write files: it always returns DOS_ERROR_NOT_SUPPORTED
 */
extern int32_t REG("d0") dosOpenWrite(REG("a0") DosCtx *ctx, REG("a1") const char *path);

/**
 * Write bytes to a file opened with dosOpenWrite
 *
 * Returns the number of bytes written, fewer if the file could not
 * grow, or a negative value if error
 */
extern int32_t REG("d0") dosWriteFile(REG("a0") DosCtx *ctx, REG("a1") const void *buffer, REG("d0") uint32_t length);

/**
 * Finish writing a file opened with dosOpenWrite
 *
 * Return 0 on success or < 0 on error
 */
extern int32_t REG("d0") dosCloseFile(REG("a0") DosCtx *ctx);

#endif
