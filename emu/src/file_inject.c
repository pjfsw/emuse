#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <stdint.h>
#include <stddef.h>

/*
 * Replace a file in the root directory of the first FAT16 partition of
 * the in-memory SD image with a freshly built one. The file is written
 * along its FAT cluster chain: free clusters are added when it has
 * grown, and clusters it no longer needs are freed, in every FAT copy.
 */

#define FAT_END_OF_CHAIN    0xFFFF  /* Written for the last cluster of a chain */
#define FAT_LAST_VALID      0xFFF7  /* Entries above this end a chain */
#define FIRST_CLUSTER       2

typedef struct {
    uint8_t *image;
    uint64_t partition;         /* Offset of the partition in the image */
    uint32_t bytes_per_sector;
    uint32_t cluster_size;      /* In bytes */
    uint64_t fat;               /* Offset of the first FAT */
    uint32_t fat_size;          /* In bytes, per copy */
    uint8_t  fat_count;
    uint64_t root;              /* Offset of the root directory */
    uint32_t root_entries;
    uint64_t data;              /* Offset of cluster 2 */
    uint32_t cluster_count;
} Fat16Layout;

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void write_le16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

/* Where everything is in the first partition, from the MBR and its boot sector */
static void read_layout(uint8_t *image, Fat16Layout *layout) {
    const uint8_t *partition = image + 446;     /* First MBR partition entry */
    layout->image = image;
    layout->partition = (uint64_t)read_le32(partition + 8) * 512;

    const uint8_t *bpb = image + layout->partition;
    layout->bytes_per_sector = read_le16(bpb + 11);
    layout->cluster_size = bpb[13] * layout->bytes_per_sector;
    uint32_t reserved_sectors = read_le16(bpb + 14);
    layout->fat_count = bpb[16];
    layout->root_entries = read_le16(bpb + 17);
    uint32_t total_sectors = read_le16(bpb + 19);
    if (total_sectors == 0) {
        total_sectors = read_le32(bpb + 32);
    }
    uint32_t sectors_per_fat = read_le16(bpb + 22);
    uint32_t root_sectors = (layout->root_entries * 32 + layout->bytes_per_sector - 1) / layout->bytes_per_sector;

    layout->fat = layout->partition + (uint64_t)reserved_sectors * layout->bytes_per_sector;
    layout->fat_size = sectors_per_fat * layout->bytes_per_sector;
    layout->root = layout->fat + (uint64_t)layout->fat_count * layout->fat_size;
    layout->data = layout->root + (uint64_t)root_sectors * layout->bytes_per_sector;
    uint32_t data_sectors = total_sectors - (reserved_sectors + layout->fat_count * sectors_per_fat + root_sectors);
    layout->cluster_count = data_sectors / bpb[13];
}

static uint16_t fat_get(const Fat16Layout *layout, uint16_t cluster) {
    return read_le16(layout->image + layout->fat + (uint64_t)cluster * 2);
}

/* Set the FAT entry of cluster in every copy of the FAT */
static void fat_set(const Fat16Layout *layout, uint16_t cluster, uint16_t value) {
    for (uint8_t copy = 0; copy < layout->fat_count; copy++) {
        write_le16(layout->image + layout->fat + (uint64_t)copy * layout->fat_size + (uint64_t)cluster * 2, value);
    }
}

static int is_valid_cluster(const Fat16Layout *layout, uint32_t cluster) {
    return (cluster >= FIRST_CLUSTER) && (cluster < layout->cluster_count + FIRST_CLUSTER);
}

/* A free cluster, marked as the end of a chain, or 0 if the partition is full */
static uint16_t allocate_cluster(const Fat16Layout *layout) {
    for (uint32_t cluster = FIRST_CLUSTER; cluster < layout->cluster_count + FIRST_CLUSTER; cluster++) {
        if (fat_get(layout, (uint16_t)cluster) == 0) {
            fat_set(layout, (uint16_t)cluster, FAT_END_OF_CHAIN);
            return (uint16_t)cluster;
        }
    }
    return 0;
}

static uint8_t *cluster_data(const Fat16Layout *layout, uint16_t cluster) {
    return layout->image + layout->data + (uint64_t)(cluster - FIRST_CLUSTER) * layout->cluster_size;
}

static int make_fat_name(const char *filename, char out[11])
{
    const char *base = strrchr(filename, '/');
    base = base ? base + 1 : filename;

    memset(out, ' ', 11);

    size_t i = 0;
    while (*base && *base != '.') {
        if (i >= 8) return -1;
        out[i++] = toupper((unsigned char)*base++);
    }

    if (*base == '.') {
        base++;
        i = 8;

        while (*base) {
            if (i >= 11) return -1;
            out[i++] = toupper((unsigned char)*base++);
        }
    }

    return 0;
}

/* The directory entry of filename in the root directory, or NULL */
static uint8_t *find_file_entry(const Fat16Layout *layout, const char *filename)
{
    char fat_name[11];

    if (make_fat_name(filename, fat_name) != 0)
        return NULL;

    for (uint32_t i = 0; i < layout->root_entries; i++) {
        uint8_t *entry = layout->image + layout->root + (uint64_t)i * 32;

        if (entry[0] == 0x00)
            break;              /* No more entries */

        if (memcmp(entry, fat_name, 11) != 0)
            continue;

        /* Reject deleted entries, LFN entries and directories */
        if (entry[0] == 0xE5 ||
            (entry[11] & 0x0F) == 0x0F ||
            (entry[11] & 0x18))
            continue;

        return entry;
    }

    return NULL;
}

/* Read all of filename into a new buffer. Returns it, or NULL */
static uint8_t *read_host_file(const char *filename, long *length) {
    FILE *file = fopen(filename, "rb");
    if (file == NULL) {
        perror(filename);
        return NULL;
    }
    uint8_t *contents = NULL;
    if ((fseek(file, 0, SEEK_END) == 0) && ((*length = ftell(file)) >= 0)) {
        rewind(file);
        contents = malloc(*length > 0 ? (size_t)*length : 1);
        if ((contents != NULL) && (fread(contents, 1, (size_t)*length, file) != (size_t)*length)) {
            free(contents);
            contents = NULL;
        }
    }
    fclose(file);
    if (contents == NULL) {
        fprintf(stderr, "Failed to read %s\n", filename);
    }
    return contents;
}

int inject_file(uint8_t *sd_image, const char *filename) {
    Fat16Layout layout;
    read_layout(sd_image, &layout);

    uint8_t *entry = find_file_entry(&layout, filename);
    if (entry == NULL) {
        return -1;
    }

    long length;
    uint8_t *contents = read_host_file(filename, &length);
    if (contents == NULL) {
        return -1;
    }

    /*
     * Walk the old chain and reuse its clusters, taking free ones when it
     * is too short. previous is the cluster before, 0 for the first.
     */
    uint32_t needed = (uint32_t)((length + layout.cluster_size - 1) / layout.cluster_size);
    uint16_t cluster = read_le16(entry + 26);
    uint16_t previous = 0;
    for (uint32_t i = 0; i < needed; i++) {
        if (!is_valid_cluster(&layout, cluster)) {
            cluster = allocate_cluster(&layout);
            if (cluster == 0) {
                fprintf(stderr, "Not injected %s: the partition is full\n", filename);
                free(contents);
                return -1;      /* The chain written so far is still valid, ending at previous */
            }
            if (previous == 0) {
                write_le16(entry + 26, cluster);
            } else {
                fat_set(&layout, previous, cluster);
            }
        }
        uint64_t offset = (uint64_t)i * layout.cluster_size;
        uint64_t part = (uint64_t)length - offset;
        if (part > layout.cluster_size) {
            part = layout.cluster_size;
        }
        uint8_t *data = cluster_data(&layout, cluster);
        memcpy(data, contents + offset, part);
        /* Clearing the rest is not required, the size says how much is used, but it makes dumps less confusing */
        memset(data + part, 0, layout.cluster_size - part);

        previous = cluster;
        uint16_t next = fat_get(&layout, cluster);
        cluster = (next <= FAT_LAST_VALID) ? next : 0;
    }

    /* End the chain after the last cluster used, and free the rest of the old one */
    if (previous == 0) {
        write_le16(entry + 26, 0);  /* Empty file: no clusters */
    } else {
        fat_set(&layout, previous, FAT_END_OF_CHAIN);
    }
    while (is_valid_cluster(&layout, cluster)) {
        uint16_t next = fat_get(&layout, cluster);
        fat_set(&layout, cluster, 0);
        cluster = (next <= FAT_LAST_VALID) ? next : 0;
    }

    /* FAT directory entry file-size field: bytes 28..31, little-endian. */
    write_le32(entry + 28, (uint32_t)length);

    printf("Injected %s: %ld bytes in %u clusters of %u bytes\n", filename, length, needed, layout.cluster_size);
    free(contents);
    return 0;
}
