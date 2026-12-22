// The console, file and memory functions of console.h, dos.h and memory.h
// for the new kernel, through the C library (open, read, write, close).
// The legacy build has the same functions in asm/console.asm, asm/dos.asm
// and asm/memory.asm, through the BIOS. They send the same escape
// sequences as the BIOS.

#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include "console.h"
#include "dos.h"
#include "memory.h"

static void write_text(const char *text) {
    write(STDOUT_FILENO, text, strlen(text));
}

/* ESC [ number letter: the cursor movements */
static void write_sequence(int number, char letter) {
    char sequence[16];
    char digits[11];
    int count = 0;
    int length = 0;
    unsigned int value = (number < 0) ? 0 : (unsigned int)number;
    do {
        digits[count++] = '0' + (value % 10);
        value /= 10;
    } while (value != 0);
    sequence[length++] = 27;
    sequence[length++] = '[';
    while (count > 0) {
        sequence[length++] = digits[--count];
    }
    sequence[length++] = letter;
    write(STDOUT_FILENO, sequence, length);
}

void conclrline(void) {
    write_text("\x1b[2K");
}

void conclreol(void) {
    write_text("\x1b[K");
}

void consetcrs(REG("d0") int y, REG("d1") int x) {
    write_sequence(y, ';');     // ESC [ y ; x H
    char digits[11];
    int count = 0;
    unsigned int value = (x < 0) ? 0 : (unsigned int)x;
    do {
        digits[count++] = '0' + (value % 10);
        value /= 10;
    } while (value != 0);
    char text[12];
    int length = 0;
    while (count > 0) {
        text[length++] = digits[--count];
    }
    text[length++] = 'H';
    write(STDOUT_FILENO, text, length);
}

void concrsright(REG("d0") int steps) {
    write_sequence(steps, 'C');
}

void concrsleft(REG("d0") int steps) {
    write_sequence(steps, 'D');
}

void concrsdown(REG("d0") int steps) {
    write_sequence(steps, 'B');
}

void concrsup(REG("d0") int steps) {
    write_sequence(steps, 'A');
}

void conunder(void) {
    write_text("\x1b[4m");
}

void conreverse(void) {
    write_text("\x1b[7m");
}

void connormal(void) {
    write_text("\x1b[0m");
}

void conbold(void) {
    write_text("\x1b[1m");
}

void conclr(void) {
    write_text("\x1b[2J\x1b[H");
}

void conputs(REG("a1") const char *str) {
    write_text(str);
}

void conputc(REG("d0") unsigned char c) {
    write(STDOUT_FILENO, &c, 1);
}

void conputhex32(REG("d0") unsigned int value) {
    static const char hex_digits[] = "0123456789ABCDEF";
    char text[8];
    for (int i = 7; i >= 0; i--) {
        text[i] = hex_digits[value & 15];
        value >>= 4;
    }
    write(STDOUT_FILENO, text, 8);
}

/*
 * The next key. The kernel waits for one, where the BIOS returns CONEOF
 * at once: edit only calls it until it gets a key, so both work. The
 * kernel's console reads Enter as '\n', edit expects 13 as from the BIOS.
 */
int REG("d0") congetc() {
    unsigned char c;
    if (read(STDIN_FILENO, &c, 1) != 1) {
        return CONEOF;
    }
    return (c == '\n') ? 13 : c;
}

/*
 * The kernel has file descriptors instead of the BIOS's contexts: the fd
 * is kept in partitionId. The file stays open until edit exits, as the
 * BIOS version has no close either: the kernel closes it then.
 */
int32_t REG("d0") dosCreateCtx(REG("a0") DosCtx *ctx, REG("a1") const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return -errno;          // The DOS_ERROR_ values are the negative error codes
    }
    ctx->partitionId = fd;
    return 0;
}

int32_t REG("d0") dosReadFile(REG("a0") DosCtx *ctx, REG("a1") void *buffer, REG("d0") uint32_t length) {
    ssize_t result = read(ctx->partitionId, buffer, length);
    return (result < 0) ? -errno : result;
}

int32_t REG("d0") dosOpenWrite(REG("a0") DosCtx *ctx, REG("a1") const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) {
        return -errno;
    }
    ctx->partitionId = fd;
    return 0;
}

int32_t REG("d0") dosWriteFile(REG("a0") DosCtx *ctx, REG("a1") const void *buffer, REG("d0") uint32_t length) {
    ssize_t result = write(ctx->partitionId, buffer, length);
    return (result < 0) ? -errno : result;
}

int32_t REG("d0") dosCloseFile(REG("a0") DosCtx *ctx) {
    // The kernel frees unused clusters and updates the entry
    return (close(ctx->partitionId) < 0) ? -errno : 0;
}

void memclr(REG("a0") void *address, REG("d0") int count) {
    unsigned char *byte = address;
    for (int i = 0; i < count; i++) {
        byte[i] = 0;
    }
}
