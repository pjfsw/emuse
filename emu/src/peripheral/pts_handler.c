#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>
#include <poll.h>
#include <libgen.h>
#include <time.h>
#include <termios.h>
#include <pthread.h>
#include "pts_handler.h"


#define PTS_NAME_MAX_LENGTH 64

typedef struct {
    int fdm;
    pthread_t read_thread;
    uint8_t buffer[256];
    uint8_t read_ptr;
    uint8_t write_ptr;    
    uint16_t headroom;    
    volatile bool rts;
} Reader;

struct PtsHandler {
    Reader reader;
    uint8_t output_buffer[1];
    char pts_name[PTS_NAME_MAX_LENGTH+1];
};

static void *read_thread(void *user_data) {
    struct timespec delay = {.tv_sec = 0, .tv_nsec = 1000000};

    Reader *reader = (Reader*)user_data;

    while (true) {
        uint8_t leeway = reader->read_ptr - reader->write_ptr;
        uint16_t headroom = leeway;
        if (headroom == 0) {
            headroom = 256;
        }
        reader->headroom = headroom;

        if (reader->rts && headroom > 3) {
            // Sleep until there is input, but look at rts now and then
            struct pollfd pfd = {.fd = reader->fdm, .events = POLLIN};
            if (poll(&pfd, 1, 10) > 0) {
                int n = read(reader->fdm, &reader->buffer[reader->write_ptr], 1);
                if (n > 0) {
                    reader->write_ptr++;
                } else {
                    nanosleep(&delay, NULL);
                }
            }
        } else {
            nanosleep(&delay, NULL);    // Stopped by rts, or the buffer is full
        }
    }
    return NULL;
}


PtsHandler *ptsHandlerCreate() {
    int fdm = posix_openpt(O_RDWR | O_NONBLOCK);
    if (fdm == -1) {
        fprintf(stderr, "Failed to open pseudo terminal: %s\n", strerror(errno));
        return false;
    }
    grantpt(fdm);
    unlockpt(fdm);

    // Keep the slave side open: macOS has no terminal settings before it is
    // opened, and drops them (and fails writes) when the last one closes it
    int fds = open(ptsname(fdm), O_RDWR | O_NOCTTY);
    if (fds == -1) {
        perror("Failed to open pseudo terminal slave");
    }

    struct termios config;
    if(tcgetattr(fdm, &config) < 0) {
        perror("Failed to get termios config");
    } else {
        // Raw mode from the start, so output written before a terminal
        // has opened the slave side is not translated (e.g. CR -> LF).
        // Same as cfmakeraw() (not available with _XOPEN_SOURCE)
        config.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
        config.c_oflag &= ~OPOST;
        config.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        config.c_cflag &= ~(CSIZE | PARENB);
        config.c_cflag |= CS8;
        tcsetattr(fdm, 0, &config);
    }
    PtsHandler *pts = calloc(1, sizeof(PtsHandler));
    Reader *reader = &pts->reader;
    reader->fdm = fdm;

    strncpy(pts->pts_name, ptsname(reader->fdm), PTS_NAME_MAX_LENGTH);
    printf("Serial interface available at pseudo terminal %s\n", pts->pts_name);
    const char *symlinkName = PTS_SYMLINK_NAME;
    if (unlink(symlinkName) < 0) {
        perror("Failed to remove symlink");
    }    
    if (symlink(pts->pts_name, symlinkName) < 0) {
        perror("Failed to create symlink");
    } else {
        printf("Symlink %s -> %s created\n",symlinkName, pts->pts_name);
    }

    int rc = pthread_create(&reader->read_thread, NULL, read_thread, reader);
    if (rc == -1) {
        printf("Unable to create thread, %d", rc);
        free(pts);
        return NULL;
    }

    return pts;
}

void ptsWriteByte(PtsHandler *pts, uint8_t data) {
    pts->output_buffer[0] = data;

    write(pts->reader.fdm, pts->output_buffer, 1);
}

bool ptsIsByteAvailable(PtsHandler *pts) {
    /* RTS deasserted: the sender has stopped, bytes already buffered here wait */
    if (!pts->reader.rts) {
        return false;
    }
    uint8_t diff = pts->reader.write_ptr - pts->reader.read_ptr;
    if (diff > 0) {
        return true;
    }
    return false;
}

bool ptsReadByte(PtsHandler *pts, uint8_t *byte) {    
    if (ptsIsByteAvailable(pts)) {
        Reader *reader = &pts->reader;
        *byte = pts->reader.buffer[pts->reader.read_ptr];
        reader->read_ptr++;
        return true;
    }
    return false;
}

void ptsSetRts(PtsHandler *pts, bool rts) {
    pts->reader.rts = rts;    
}