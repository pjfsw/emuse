#include "commands.h"
#include "output.h"
#include "syscall.h"
#include "string.h"
#include "fcntl.h"
#include "directory_entry.h"
#include "errno.h"
#include "path.h"

#define CP_BUFFER_SIZE 512

static char buffer[CP_BUFFER_SIZE];

static void copy_the_file(int src_fd, char *src, char *dest) {
    int length;
    length = sysread(src_fd, buffer, CP_BUFFER_SIZE);
    if (length >= 0) {
        int dst_fd = sysopen(dest, O_WRONLY | O_CREAT | O_TRUNC);
        if (dst_fd < 0) {
            print_error(dest, dst_fd);
            return;
        }
        int error = 0;
        while ((error == 0) && (length > 0)) {
            int written = syswrite(dst_fd, buffer, length);
            if (written < 0) {
                error = written;
            } else if (written < length) {
                error = -ENOSPC;
            } else {
                length = sysread(src_fd, buffer, CP_BUFFER_SIZE);
            }
        }
        int closed = sysclose(dst_fd);
        if (error == 0) {
            error = (length < 0) ? length : closed;
        }
        if (error < 0) {
            sysunlink(dest);
            print_error(dest, error);
        }
    } else {
        print_error(src, length);
    }
}

#define TARGET_OK 0
#define TARGET_IS_DIR 1
#define TARGET_NOT_OK -1

static int check_target_file(char *file) {
    int fd = sysopen(file, O_RDONLY);
    char tmp[1];
    if (fd >= 0) {
        int length = sysread(fd, tmp, 1);
        sysclose(fd);
        if (length == -EISDIR) {
            return TARGET_IS_DIR;
        } else if (length >= 0) {
            return TARGET_OK;
        } else {
            print_error(file, length);
            return TARGET_NOT_OK;
        }
    }
    if (fd == -ENOENT) {
        return TARGET_OK;
    }
    print_error(file, fd);
    return TARGET_NOT_OK;
}

static char *basename(char *filename) {
    char *start = filename;
    char *cur = start;
    while (*cur != '\0') {
        if ((*cur == ':') || (*cur == '/')) {
            start = cur + 1;
        }
        cur++;
    }
    return start;
}

void command_cp(int argc, char *argv[]) {
    if (argc != 3) {
        print("Usage: cp <src file> <dest>\n");
        return;
    }

    char *src = argv[1];
    int src_fd = sysopen(src, O_RDONLY);
    if (src_fd < 0) {
        print_error(src, src_fd);
        return;
    }
    
    char dest[PATH_SIZE]; 
    strncpy(dest, argv[2], PATH_SIZE);
    int dest_status = check_target_file(dest);
    if (dest_status == TARGET_IS_DIR) {
        strcat(dest, "/");
        strcat(dest, basename(src));
        dest_status = check_target_file(dest);
    }
    if (dest_status == TARGET_IS_DIR) {
        print(dest);
        print(": is a directory\n");
    } else if (dest_status == TARGET_OK) {
        copy_the_file(src_fd, src, dest);
    }
    sysclose(src_fd);

}
