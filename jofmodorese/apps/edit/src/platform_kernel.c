// The console, file and memory functions of console.h, dos.h and memory.h
// for the new kernel, through its system calls. The legacy build has the
// same functions in asm/console.asm, asm/dos.asm and asm/memory.asm,
// through the BIOS. They send the same escape sequences as the BIOS.

#include <syscall.h>
#include <string.h>
#include "console.h"
#include "dos.h"
#include "memory.h"

static void write_text(const char *text) {
    syswrite(STDOUT, text, strlen(text));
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
    syswrite(STDOUT, sequence, length);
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
    syswrite(STDOUT, text, length);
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
    syswrite(STDOUT, &c, 1);
}

void conputhex32(REG("d0") unsigned int value) {
    static const char hex_digits[] = "0123456789ABCDEF";
    char text[8];
    for (int i = 7; i >= 0; i--) {
        text[i] = hex_digits[value & 15];
        value >>= 4;
    }
    syswrite(STDOUT, text, 8);
}

/*
 * The next key. The kernel waits for one, where the BIOS returns CONEOF
 * at once: edit only calls it until it gets a key, so both work. The
 * kernel's console reads Enter as '\n', edit expects 13 as from the BIOS.
 */
int REG("d0") congetc() {
    unsigned char c;
    if (sysread(STDIN, &c, 1) != 1) {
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
    int fd = sysopen(path);
    if (fd < 0) {
        return fd;
    }
    ctx->partitionId = fd;
    return 0;
}

int32_t REG("d0") dosReadFile(REG("a0") DosCtx *ctx, REG("a1") void *buffer, REG("d0") uint32_t length) {
    return sysread(ctx->partitionId, buffer, length);
}

void memclr(REG("a0") void *address, REG("d0") int count) {
    unsigned char *byte = address;
    for (int i = 0; i < count; i++) {
        byte[i] = 0;
    }
}
