#include "output.h"

#include "syscall.h"
#include "string.h"
#include "stdio.h"
#include "errors.h"

/* Print s, without the newline that puts adds */
void print(const char *s) {
    syswrite(STDOUT, s, strlen(s));
}

/* Print s, padded with spaces to at least width characters */
void put_padded(const char *s, int width) {
    print(s);
    for (int n = strlen(s); n < width; n++) {
        putchar(' ');
    }
}

/* Print n in decimal, right aligned in width characters */
void put_uint(unsigned int n, int width) {
    char digits[11];            /* 4294967295 and terminator */
    int i = sizeof(digits) - 1;
    digits[i] = '\0';
    do {
        digits[--i] = '0' + n % 10;
        n /= 10;
    } while (n != 0);
    for (int len = sizeof(digits) - 1 - i; len < width; len++) {
        putchar(' ');
    }
    print(&digits[i]);
}

// The messages for the error codes the shell is likely to see
static const struct {
    int error;
    const char *message;
} error_messages[] = {
    { EPERM, "not allowed" },
    { ENOENT, "not found" },
    { ESRCH, "no such task" },
    { EIO, "device error" },
    { ENOEXEC, "not a program" },
    { E2BIG, "argument list too long" },
    { ENOMEM, "out of memory" },
    { EACCES, "read-only file" },
    { EBUSY, "in use" },
    { EEXIST, "already exists" },
    { EXDEV, "on another volume" },
    { ENOTDIR, "not a directory" },
    { EISDIR, "is a directory" },
    { EINVAL, "invalid argument" },
    { EMFILE, "too many open files" },
    { ENOSPC, "no space" },
    { EROFS, "read-only" },
    { ENAMETOOLONG, "name too long" },
    { ENOTEMPTY, "directory not empty" },
};

/* Print "what: message" for a negative error code from a system call */
void print_error(const char *what, int error) {
    print(what);
    print(": ");
    for (unsigned int i = 0; i < (sizeof(error_messages) / sizeof(error_messages[0])); i++) {
        if (error_messages[i].error == -error) {
            print(error_messages[i].message);
            print("\n");
            return;
        }
    }
    print("error ");
    put_uint(-error, 0);
    print("\n");
}
