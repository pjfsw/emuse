#include "commands.h"
#include "output.h"
#include "syscall.h"
#include "string.h"
#include "fcntl.h"
#include "directory_entry.h"
#include "errno.h"

#define CP_BUFFER_SIZE 512
#define DEST_NAME_SIZE 128

static char buffer[CP_BUFFER_SIZE];

static void copy_the_file(int src_fd, char *dest) {
    int dst_fd = -1;
    int length;
    while ((length = sysread(src_fd, buffer, CP_BUFFER_SIZE)) > 0) {
        if (dst_fd < 0) {
            dst_fd = sysopen(dest, O_WRONLY|O_CREAT|O_TRUNC);
            if (dst_fd < 0) {
                print_error(dest, dst_fd);
                break;
            }
        }
        int written = syswrite(dst_fd, buffer, length);
        if (written < 0) {
            sysclose(dst_fd);
            sysunlink(dest);
            print_error(dest,dst_fd);
            dst_fd = -1;
            break;
        }
    }
    if (dst_fd >= 0) {
        sysclose(dst_fd);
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
        } else {
            print("Destination file already exists\n");
            return TARGET_NOT_OK;
        }
    } else if (fd == -ENOENT) {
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
    if (argc > 3) {
        print(argv[0]);
        print(": too many arguments\n");
        return;
    }
    char *src = argv[1];
    int src_fd = sysopen(src, O_RDONLY);
    if (src_fd < 0) {
        print_error(src, src_fd);
        return;
    }
    char dest[DEST_NAME_SIZE]; // TODO fix buffer size
    strncpy(dest, argv[2], DEST_NAME_SIZE);
    int dest_status = check_target_file(dest);
    if (dest_status == TARGET_IS_DIR) {
        strcat(dest, "/");
        strcat(dest, basename(src));
        dest_status = check_target_file(dest);
    }
    if (dest_status == TARGET_IS_DIR) {
        print("Target is a directory\n");
    } else if (dest_status == TARGET_OK) {
        copy_the_file(src_fd, dest);
    }
    sysclose(src_fd);

}
