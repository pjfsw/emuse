// rx: receive files over the serial port, sent with YMODEM, into the
// current directory. Start rx, then on the PC: sb --ymodem -k <file> (lrzsz).
//
// The sender splits a file into blocks. Each block is:
//
//   SOH or STX       128 or 1024 bytes of data
//   number           from 1, after 255 comes 0
//   255 - number     to check the number
//   data             the last block is filled up
//   checksum         CRC-16 of the data, high byte first
//
// rx answers each block with ACK (send the next) or NAK (send it again).
// Before a file comes block 0, the header: its name, '\0', and as text its
// size and its date, in seconds since 1970 (in octal). The sender ends a file with EOT, and the files with an empty name.
//
// A file is received as TEMPORARY_NAME, and replaces an old one with its name
// only when it is complete: a transfer that fails leaves the old file as it was.
//
// The file gets the sender's date. YMODEM says it is in UTC; rx takes it as
// it is, and the clock here is local time, so tools/tx.sh sends local time.
//
// With -u only files that are newer than the one here are received. YMODEM
// has no way to skip a file: rx cancels, and any files after it do not come.
// tools/tx.sh -u sends them one at a time.
//
// The console is the serial port, so nothing can be printed until the
// sender is done: the result comes at the end.

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syscall.h>
#include <fcntl.h>
#include <unistd.h>
#include <path.h>
#include <directory_entry.h>

#define SOH     0x01            // A block of 128 bytes
#define STX     0x02            // A block of 1024 bytes
#define EOT     0x04            // End of the file
#define ACK     0x06
#define NAK     0x15
#define CAN     0x18            // Two of them: the transfer is cancelled
#define START   'C'             // Begin sending, with CRC-16
#define CTRL_C  0x03

#define DATA_SIZE           1024
#define START_TIMEOUT       1000    // Milliseconds between asking the sender to start
#define BLOCK_TIMEOUT       3000    // Milliseconds to wait for a block
#define BYTE_TIMEOUT        1000    // Milliseconds to wait for the rest of it
#define QUIET_TIME          300     // Milliseconds without input: the sender has stopped
#define BLOCK_ATTEMPTS      10
#define HEADER_ATTEMPTS     90      // Two minutes to start the sender

#define TEMPORARY_NAME      "rx-receiving.tmp"

typedef enum {
    BLOCK_DATA,                 // In block and data_size
    BLOCK_END,                  // The end of the file
    BLOCK_CANCELLED,            // By the sender
    BLOCK_STOPPED,              // Ctrl-C
    BLOCK_BAD                   // Damaged, or nothing came
} BlockResult;

// The block after its first byte: number, 255 - number, data, checksum
static uint8_t block[2 + DATA_SIZE + 2];
static uint8_t *const data = &block[2];
static int data_size;

static uint16_t crc_table[256];

static char name[PATH_SIZE];    // The file being received
static int size;                // Its size, or -1 if the sender did not say
static uint32_t modified;       // Its date, or 0 if the sender did not say
static const char *failure;     // Why it was given up, NULL if it was not

/* What each value of the high byte does to the checksum: much faster than eight steps for every byte received */
static void make_crc_table(void) {
    for (int i = 0; i < 256; i++) {
        uint16_t crc = i << 8;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
        }
        crc_table[i] = crc;
    }
}

/* The checksum of length bytes. With their own checksum included it is 0 */
static uint16_t calculate_crc(const uint8_t *bytes, int length) {
    uint16_t crc = 0;
    const uint8_t *end = bytes + length;
    while (bytes < end) {
        crc = (crc << 8) ^ crc_table[(uint8_t)(crc >> 8) ^ *bytes++];
    }
    return crc;
}

static void send(uint8_t c) {
    write(STDOUT_FILENO, &c, 1);
}

/* Read exactly length bytes. Returns false if none came for timeout milliseconds */
static bool read_bytes(uint8_t *buffer, int length, unsigned int timeout) {
    unsigned int last = sysuptimemilliseconds();
    while (length > 0) {
        if (sysinputwaiting(STDIN_FILENO) > 0) {
            int count = sysreadraw(STDIN_FILENO, buffer, length);
            buffer += count;
            length -= count;
            last = sysuptimemilliseconds();
        } else if ((sysuptimemilliseconds() - last) > timeout) {
            return false;
        } else {
            syssleep(1);
        }
    }
    return true;
}

/* Throw away input until the sender is quiet */
static void skip_input(void) {
    uint8_t c;
    while (read_bytes(&c, 1, QUIET_TIME)) {
    }
}

/* Wait up to timeout milliseconds for a block, and read and check it */
static BlockResult read_block(unsigned int timeout) {
    uint8_t type;
    if (!read_bytes(&type, 1, timeout)) {
        return BLOCK_BAD;
    }
    switch (type) {
        case SOH: data_size = 128; break;
        case STX: data_size = DATA_SIZE; break;
        case EOT: return BLOCK_END;
        case CTRL_C: return BLOCK_STOPPED;
        case CAN:
            if (read_bytes(&type, 1, BYTE_TIMEOUT) && (type == CAN)) {
                return BLOCK_CANCELLED;
            }
            return BLOCK_BAD;
        default: return BLOCK_BAD;
    }
    if (!read_bytes(block, 2 + data_size + 2, BYTE_TIMEOUT)) {
        return BLOCK_BAD;
    }
    if ((block[0] ^ block[1]) != 0xFF) {
        return BLOCK_BAD;
    }
    return (calculate_crc(data, data_size + 2) == 0) ? BLOCK_DATA : BLOCK_BAD;
}

/*
 * Send answer, then wait for block number. For a damaged block, or none,
 * send retry and wait again. Returns BLOCK_BAD when all attempts failed.
 */
static BlockResult wait_for_block(uint8_t number, uint8_t answer, uint8_t retry, int attempts) {
    unsigned int timeout = (retry == START) ? START_TIMEOUT : BLOCK_TIMEOUT;
    for (int i = 0; i < attempts; i++) {
        send(answer);
        BlockResult result = read_block(timeout);
        if ((result == BLOCK_END) || (result == BLOCK_CANCELLED)) {
            return result;
        }
        if ((result == BLOCK_STOPPED) && (retry == START)) {
            return result;          // Later it is only a damaged byte: the user can not type while the PC sends
        }
        if ((result == BLOCK_DATA) && (block[0] == number)) {
            return result;
        }
        answer = retry;
        if ((result == BLOCK_DATA) && (block[0] == (uint8_t)(number - 1))) {
            answer = ACK;           // The one before again: our ACK was lost
        } else {
            skip_input();
        }
    }
    return BLOCK_BAD;
}

/* Set failure from a result that is not a block */
static void set_failure(BlockResult result) {
    switch (result) {
        case BLOCK_CANCELLED: failure = "Cancelled by the sender"; break;
        case BLOCK_STOPPED: failure = "Stopped"; break;
        default: failure = "No answer, or too many errors"; break;
    }
}

/* Get name, size and modified from the header in data. The name is without the sender's directories */
static bool parse_header(void) {
    const char *end = memchr(data, '\0', data_size);
    if (end == NULL) {
        failure = "The header is wrong";
        return false;
    }
    const char *start = (const char *)data;
    for (const char *c = start; c < end; c++) {
        if ((*c == '/') || (*c == ':')) {
            start = c + 1;
        }
    }
    if ((end - start) >= PATH_SIZE) {
        failure = strerror(ENAMETOOLONG);
        return false;
    }
    memcpy(name, start, (end - start) + 1);
    data[data_size] = '\0';         // Over the checksum, which has been checked: atoi stops here
    end++;
    size = ((*end >= '0') && (*end <= '9')) ? atoi(end) : -1;
    while ((*end != ' ') && (*end != '\0')) {
        end++;
    }
    modified = 0;
    if (*end == ' ') {
        for (end++; (*end >= '0') && (*end <= '7'); end++) {
            modified = (modified << 3) + (*end - '0');
        }
    }
    return true;
}

/* Is the file the header described newer than the one here? Also if one of them has no date, or there is none here */
static bool is_newer(void) {
    DirectoryEntry entry;
    if ((modified == 0) || (sysstat(name, &entry) < 0)) {
        return true;
    }
    return ((modified & ~1UL) > entry.modified);    // FAT only keeps even seconds
}

/* Can name be written: is it free, or a file to replace? Checked before the sender starts, to not find out at the end */
static bool check_name(void) {
    int fd = sysopen(name, O_WRONLY);       // Changes nothing, but fails for a directory or a read-only file
    if (fd >= 0) {
        sysclose(fd);
    } else if (fd != -ENOENT) {
        failure = strerror(-fd);
        return false;
    }
    return true;
}

/* Give the complete temporary file its name, in place of an old file */
static void replace_file(void) {
    int error = sysunlink(name);
    bool is_removed = (error == 0);
    if (is_removed || (error == -ENOENT)) {
        error = sysrename(TEMPORARY_NAME, name);
    }
    if (error == 0) {
        return;
    }
    if (is_removed) {
        failure = "Could not be renamed, it is in " TEMPORARY_NAME;     // The only copy: keep it
    } else {
        failure = strerror(-error);
        sysunlink(TEMPORARY_NAME);
    }
}

/* Receive the blocks of a file and write them. Returns the number of bytes. failure is set if it went wrong */
static int receive_data(FILE *file) {
    int received = 0;
    uint8_t number = 1;
    BlockResult result = wait_for_block(number, START, START, BLOCK_ATTEMPTS);
    while (result == BLOCK_DATA) {
        int length = data_size;
        if ((size >= 0) && (length > (size - received))) {
            length = size - received;       // The rest of the last block is only filling
        }
        if (fwrite(data, 1, length, file) != length) {
            failure = strerror(errno);
            return received;
        }
        received += length;
        number++;
        result = wait_for_block(number, ACK, NAK, BLOCK_ATTEMPTS);
    }
    if (result != BLOCK_END) {
        set_failure(result);
    } else if ((size >= 0) && (received < size)) {
        failure = "The file ended too early";
    }
    return received;
}

/* Receive the file that the header described. If it fails, an old file is still there. Returns its size */
static int receive_file(void) {
    if (!check_name()) {
        return 0;
    }
    FILE *file = fopen(TEMPORARY_NAME, "w");
    if (file == NULL) {
        failure = strerror(errno);
        return 0;
    }
    send(ACK);                      // For the header
    int received = receive_data(file);
    if ((fclose(file) != 0) && (failure == NULL)) {
        failure = strerror(errno);
    }
    if (failure != NULL) {
        sysunlink(TEMPORARY_NAME);
        return 0;
    }
    syssetmodified(TEMPORARY_NAME, modified);   // Fails if there is no date: then it is the time now
    replace_file();
    if (failure != NULL) {
        return 0;
    }
    send(ACK);                      // For EOT, now that the file is complete on the card
    return received;
}

/* Make the sender stop, and take what it had already sent: the shell would run it as commands */
static void cancel_sender(void) {
    for (int i = 0; i < 5; i++) {
        send(CAN);
    }
    skip_input();
}

int main(int argc, char *argv[]) {
    bool only_newer = false;
    bool is_skipped = false;
    int option;
    while ((option = getopt(argc, argv, "u")) != -1) {
        switch (option) {
            case 'u': only_newer = true; break;
            default: return 1;
        }
    }
    if (optind != argc) {
        puts("Usage: rx [-u] (then send files with YMODEM: sb --ymodem -k <file...>)");
        puts("  -u  only a file that is newer than the one here");
        return 1;
    }
    make_crc_table();
    puts("Send the files now, with YMODEM. Ctrl-C stops.");

    int files = 0;
    int bytes = 0;
    unsigned int start = 0;
    while (failure == NULL) {
        BlockResult result = wait_for_block(0, START, START, (files == 0) ? HEADER_ATTEMPTS : BLOCK_ATTEMPTS);
        if (result == BLOCK_END) {
            send(ACK);              // EOT again: our ACK was lost
        } else if (result != BLOCK_DATA) {
            set_failure(result);
        } else if (data[0] == '\0') {
            send(ACK);              // No more files
            break;
        } else if (parse_header()) {
            if (files == 0) {
                start = sysuptimemilliseconds();
            }
            if (only_newer && !is_newer()) {
                is_skipped = true;
                failure = "Not newer, skipped";
            } else {
                bytes += receive_file();
            }
            if (failure == NULL) {
                name[0] = '\0';     // Done: a later failure is not about this one
                files++;
            }
        }
    }
    unsigned int time = sysuptimemilliseconds() - start;
    if (failure != NULL) {
        cancel_sender();
    }
    syssleep(500);                  // The terminal program on the PC needs time to come back

    if (files > 0) {
        printf("\nReceived %d file%s, %d bytes in %u.%u s\n", files, (files == 1) ? "" : "s", bytes, time / 1000, (time % 1000) / 100);
    }
    if (failure != NULL) {
        printf("\n%s%s%s\n", name, (name[0] != '\0') ? ": " : "", failure);
        return is_skipped ? 0 : 1;
    }
    return 0;
}
