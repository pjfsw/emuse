#include "bitmap.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// The file header, and the information header right after it
#define HEADER_SIZE             54
#define HEADER_DATA             10      // 32 bits: where the rows start
#define HEADER_INFORMATION_SIZE 14      // 32 bits: the palette comes after it
#define HEADER_WIDTH            18      // 32 bits
#define HEADER_HEIGHT           22      // 32 bits, negative if the top row is first
#define HEADER_BITS             28      // 16 bits
#define HEADER_COMPRESSION      30      // 32 bits
#define HEADER_COLORS           46      // 32 bits: in the palette, 0 for all there can be

#define FILE_HEADER_SIZE        14
#define INFORMATION_SIZE        40      // Of the information header, at least. Older files have 12
#define PALETTE_ENTRY_SIZE      4       // Blue, green, red and a byte that is not used
#define LARGEST_SIDE            16384   // Pixels

/* The number at bytes, lowest byte first */
static int get_number(const uint8_t *bytes, int size) {
    uint32_t number = 0;
    for (int i = size - 1; i >= 0; i--) {
        number = (number << 8) | bytes[i];
    }
    return (int)number;
}

static bool read_palette(Bitmap *bitmap, const uint8_t *header) {
    uint8_t entries[256 * PALETTE_ENTRY_SIZE];
    int count = get_number(&header[HEADER_COLORS], 4);
    int most = 1 << bitmap->bits;
    if ((count <= 0) || (count > most)) {
        count = most;
    }
    memset(bitmap->palette, 0, sizeof(bitmap->palette));
    int size = count * PALETTE_ENTRY_SIZE;
    lseek(bitmap->fd, FILE_HEADER_SIZE + get_number(&header[HEADER_INFORMATION_SIZE], 4), SEEK_SET);
    if (read(bitmap->fd, entries, size) != size) {
        return false;
    }
    for (int i = 0; i < count; i++) {
        bitmap->palette[i][0] = entries[(i * PALETTE_ENTRY_SIZE) + 2];
        bitmap->palette[i][1] = entries[(i * PALETTE_ENTRY_SIZE) + 1];
        bitmap->palette[i][2] = entries[i * PALETTE_ENTRY_SIZE];
    }
    return true;
}

static const char *read_header(Bitmap *bitmap) {
    uint8_t header[HEADER_SIZE];
    if ((read(bitmap->fd, header, HEADER_SIZE) != HEADER_SIZE) || (header[0] != 'B') || (header[1] != 'M')) {
        return "not a BMP picture";
    }
    if (get_number(&header[HEADER_INFORMATION_SIZE], 4) < INFORMATION_SIZE) {
        return "this old kind of BMP is not supported";
    }
    if (get_number(&header[HEADER_COMPRESSION], 4) != 0) {
        return "compressed BMP is not supported";
    }
    bitmap->data = get_number(&header[HEADER_DATA], 4);
    bitmap->width = get_number(&header[HEADER_WIDTH], 4);
    bitmap->height = get_number(&header[HEADER_HEIGHT], 4);
    bitmap->bits = get_number(&header[HEADER_BITS], 2);
    bitmap->is_top_down = (bitmap->height < 0);
    if (bitmap->is_top_down) {
        bitmap->height = -bitmap->height;
    }
    if ((bitmap->width <= 0) || (bitmap->width > LARGEST_SIDE) ||
        (bitmap->height <= 0) || (bitmap->height > LARGEST_SIDE)) {
        return "the size is not supported";
    }
    int bits = bitmap->bits;
    if ((bits == 1) || (bits == 4) || (bits == 8)) {
        if (!read_palette(bitmap, header)) {
            return "can not be read";
        }
    } else if ((bits != 24) && (bits != 32)) {
        return "the number of colors is not supported";
    }
    bitmap->row_size = (((bitmap->width * bits) + 31) / 32) * 4;    // Rows are filled up to 4 bytes
    return NULL;
}

const char *bitmap_open(Bitmap *bitmap, const char *path) {
    bitmap->fd = open(path, O_RDONLY);
    if (bitmap->fd < 0) {
        return strerror(errno);
    }
    bitmap->row = NULL;
    const char *reason = read_header(bitmap);
    if (reason == NULL) {
        bitmap->row = malloc(bitmap->row_size);
        if (bitmap->row == NULL) {
            reason = "not enough memory";
        }
    }
    if (reason != NULL) {
        bitmap_close(bitmap);
    }
    return reason;
}

void bitmap_close(Bitmap *bitmap) {
    free(bitmap->row);
    close(bitmap->fd);
}

int bitmap_read_row(Bitmap *bitmap, int index, int step, uint8_t *pixels) {
    lseek(bitmap->fd, bitmap->data + (index * bitmap->row_size), SEEK_SET);
    if (read(bitmap->fd, bitmap->row, bitmap->row_size) != bitmap->row_size) {
        return -1;
    }
    const uint8_t *from = bitmap->row;
    if (bitmap->bits == 8) {
        for (int x = 0; x < bitmap->width; x += step) {
            const uint8_t *color = bitmap->palette[*from];
            *pixels++ = *color++;
            *pixels++ = *color++;
            *pixels++ = *color;
            from += step;
        }
    } else if (bitmap->bits < 8) {
        int mask = (1 << bitmap->bits) - 1;
        for (int x = 0; x < bitmap->width; x += step) {
            int bit = x * bitmap->bits;
            // Shift and mask, not / 8 and % 8: those are real divisions for a signed number
            const uint8_t *color = bitmap->palette[(from[bit >> 3] >> (8 - bitmap->bits - (bit & 7))) & mask];
            *pixels++ = *color++;
            *pixels++ = *color++;
            *pixels++ = *color;
        }
    } else {
        int size = (bitmap->bits / 8) * step;
        for (int x = 0; x < bitmap->width; x += step) {
            *pixels++ = from[2];
            *pixels++ = from[1];
            *pixels++ = from[0];
            from += size;
        }
    }
    return bitmap->is_top_down ? index : ((bitmap->height - 1) - index);
}
