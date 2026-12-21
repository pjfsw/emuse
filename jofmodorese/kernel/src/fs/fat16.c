#include "fat16.h"
#include "errors.h"
#include "../allocator.h"
#include "../mutex.h"
#include <time.h>               // timegm and gmtime_r, from the libc
#include "../clock.h"

// FAT16, reading, and writing existing files: they grow and shrink as needed.
// Files can be removed.
// Everything on disk is little endian, and 16- and 32-bit
// fields may be at odd addresses, which the 68000 cannot read in one go:
// fields are put together from bytes.

#define SECTOR_SHIFT            9           // log2 of SECTOR_SIZE
#define DIRECTORY_ENTRY_SIZE    32
#define FIRST_CLUSTER           2           // Clusters 0 and 1 do not exist: the data area starts with 2
#define END_OF_CHAIN            0xFFF8      // FAT entries from here up mark the last cluster of a chain
#define END_OF_CHAIN_MARK       0xFFFF      // What is written for the last cluster
#define FREE_CLUSTER            0x0000      // The FAT entry of an unused cluster
#define FAT_ENTRIES_PER_SECTOR  256U        // Two bytes each. Unsigned: / and % become a shift and a mask
#define MIN_CLUSTERS            4085        // Fewer is FAT12
#define MAX_CLUSTERS            65524       // More is FAT32
#define NO_SECTOR               0xFFFFFFFF  // sector_number when the buffer holds nothing valid

// Boot sector fields (the BIOS parameter block)
#define BOOT_SECTORS_PER_CLUSTER 0x0d       // 8 bits
#define BOOT_RESERVED_SECTORS   0x0e        // 16 bits: the sectors before the first FAT
#define BOOT_FAT_COUNT          0x10        // 8 bits: usually 2 copies
#define BOOT_ROOT_ENTRIES       0x11        // 16 bits
#define BOOT_TOTAL_SECTORS_16   0x13        // 16 bits, 0 if it does not fit: then the 32-bit field
#define BOOT_SECTORS_PER_FAT    0x16        // 16 bits
#define BOOT_TOTAL_SECTORS_32   0x20        // 32 bits

// Directory entry fields
#define ENTRY_NAME_LENGTH       8           // "FILE    TXT": 8 name characters, then 3 for the extension
#define ENTRY_FULL_NAME_LENGTH  11
#define ENTRY_ATTRIBUTES        11
#define ENTRY_TIME              22          // 16 bits: last change, hour << 11 | minute << 5 | second / 2
#define ENTRY_DATE              24          // 16 bits: last change, (year - 1980) << 9 | month << 5 | day
#define ENTRY_CLUSTER           26          // 16 bits: first cluster
#define ENTRY_SIZE              28          // 32 bits: size in bytes
#define ENTRY_END               0x00        // First name byte: no more entries after this one
#define ENTRY_DELETED           0xE5        // First name byte: a deleted entry
#define ENTRY_STORED_E5         0x05        // First name byte: a name that really starts with 0xE5
#define ATTRIBUTE_HIDDEN        0x02        // Windows sets it on "System Volume Information"
#define ATTRIBUTE_VOLUME_LABEL  0x08        // Also set in all long name parts
#define ATTRIBUTE_DIRECTORY     0x10
#define ATTRIBUTE_LONG_NAME     0x0F        // A long name part: read-only, hidden, system and volume label

// Long names (VFAT): stored in parts of 13 UTF-16 characters, in entries just
// before the 8.3 entry they belong to, last part first
#define LONG_NAME_SEQUENCE      0x1F        // In the first byte: the number of the part, from 1
#define LONG_NAME_LAST          0x40        // In the first byte: the last part, which comes first
#define LONG_NAME_CHECKSUM      13          // Checksum of the 8.3 name the parts belong to
#define LONG_NAME_PART_LENGTH   13          // Characters per part
#define LONG_NAME_END           0x0000      // After the last character, if the part is not full
#define LONG_NAME_PADDING       0xFFFF      // After the end

// Where the 13 characters of a long name part are, 16 bits each
static const uint8_t long_name_offsets[LONG_NAME_PART_LENGTH] = {
    1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30
};

// A mounted FAT16 volume
typedef struct {
    FileSystem file_system;     // MUST be first: the FileSystem * is cast back to Fat16Volume *
    Mutex    lock;              // One task at a time uses the buffers and the open files' positions
    uint32_t fat_start;         // First sector of the first FAT
    uint16_t sectors_per_fat;
    uint8_t  fat_count;         // Copies of the FAT, usually 2: all are written
    uint32_t root_start;        // First sector of the fixed root directory area
    uint32_t root_size;         // Size of the root directory area in bytes
    uint32_t data_start;        // First sector of cluster 2
    uint32_t cluster_count;
    uint16_t next_free;         // Where the search for a free cluster starts: after the last one handed out
    uint8_t  sectors_per_cluster;
    uint8_t  cluster_shift;     // log2 of the cluster size in bytes
    uint32_t fat_sector_number; // The sector of the first FAT in fat_sector, 0 if none (sector 0 is never in the FAT)
    uint8_t  fat_sector[SECTOR_SIZE];   // The last FAT sector used: following a chain mostly stays in it
    uint32_t sector_number;     // The sector in sector, or NO_SECTOR
    uint8_t  sector[SECTOR_SIZE];       // For the boot sector, and for reads and writes of part of a
                                        // sector: kept for the next part (directory entries, small reads).
                                        // Writes go through it, or make it NO_SECTOR, so it stays up to date
} Fat16Volume;

// An open FAT16 file or directory
typedef struct {
    File file;                  // MUST be first: the File * is cast back to Fat16File *
    Fat16Volume *volume;
    uint16_t start_cluster;     // 0 for a directory: the fixed root directory area, which has no clusters
    uint16_t current_cluster;   // The cluster that holds the position...
    uint32_t current_index;     // ...and its place in the chain, 0 for start_cluster
    uint32_t entry_sector;      // Where its directory entry is, to update it after writing...
    uint16_t entry_offset;      // ...0 for the root directory, which has none
    bool     is_modified;       // Written to: close frees what it no longer uses and updates the entry
} Fat16File;

// Where a directory entry was found
typedef struct {
    uint32_t sector;            // The sector its 8.3 entry is in...
    uint16_t offset;            // ...and where in the sector
    uint32_t position;          // The position of the 8.3 entry in the directory
    uint32_t first_position;    // The position of its first long name part, or position if it has none
} EntryPlace;

static const FileOps fat16_file_ops;

static uint16_t get_little_endian16(const uint8_t *bytes) {
    return bytes[0] | (bytes[1] << 8);
}

static uint32_t get_little_endian32(const uint8_t *bytes) {
    return get_little_endian16(bytes) | ((uint32_t)get_little_endian16(bytes + 2) << 16);
}

static char to_upper(char c) {
    return ((c >= 'a') && (c <= 'z')) ? (c - 'a' + 'A') : c;
}

/* True if the two names are the same, ignoring case: FAT keeps 8.3 names in upper case, and ignores case in long ones */
static bool names_equal(const char *a, const char *b) {
    while ((*a != '\0') && (to_upper(*a) == to_upper(*b))) {
        a++;
        b++;
    }
    return (*a == *b);
}

static void put_little_endian16(uint8_t *bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void put_little_endian32(uint8_t *bytes, uint32_t value) {
    put_little_endian16(bytes, (uint16_t)value);
    put_little_endian16(bytes + 2, (uint16_t)(value >> 16));
}

static int read_sector(Fat16Volume *volume, uint32_t sector, void *buffer) {
    BlockDevice *device = volume->file_system.device;
    return device->ops->read(device, sector, buffer, 1);
}

static int write_sector(Fat16Volume *volume, uint32_t sector, const void *buffer) {
    BlockDevice *device = volume->file_system.device;
    return device->ops->write(device, sector, buffer, 1);
}

/*
 * Make sector the one in volume->sector, reading it unless it is there
 * already. Returns 0, or a negative error code. Lock held.
 */
static int load_sector(Fat16Volume *volume, uint32_t sector) {
    if (sector == volume->sector_number) {
        return 0;
    }
    int result = read_sector(volume, sector, volume->sector);
    volume->sector_number = (result < 0) ? NO_SECTOR : sector;     // Half read: not valid
    return result;
}

/* True if cluster is in the data area */
static bool is_valid_cluster(Fat16Volume *volume, uint16_t cluster) {
    return (cluster >= FIRST_CLUSTER) && (cluster < (volume->cluster_count + FIRST_CLUSTER));
}

/*
 * Make the sector of the first FAT that holds the entry of cluster the
 * one in fat_sector, reading it unless it is there already. The other
 * copies are never read: they are written as copies of the first.
 * Returns 0, or a negative error code. Lock held.
 */
static int load_fat_sector(Fat16Volume *volume, uint16_t cluster) {
    uint32_t sector = volume->fat_start + (cluster / FAT_ENTRIES_PER_SECTOR);
    if (sector == volume->fat_sector_number) {
        return 0;
    }
    int result = read_sector(volume, sector, volume->fat_sector);
    volume->fat_sector_number = (result < 0) ? 0 : sector;     // Half read: not valid
    return result;
}

/*
 * Write fat_sector to the card, to the first FAT and the same place in
 * every other copy. Returns 0, or a negative error code. Lock held.
 */
static int write_fat_sector(Fat16Volume *volume) {
    for (uint8_t copy = 0; copy < volume->fat_count; copy++) {
        uint32_t sector = volume->fat_sector_number + ((uint32_t)copy * volume->sectors_per_fat);
        int result = write_sector(volume, sector, volume->fat_sector);
        if (result < 0) {
            return result;
        }
    }
    return 0;
}

/*
 * The FAT entry of cluster: the next cluster of its chain, END_OF_CHAIN
 * or more for the last one. Or a negative error code. Lock held.
 */
static int next_cluster(Fat16Volume *volume, uint16_t cluster) {
    int result = load_fat_sector(volume, cluster);
    if (result < 0) {
        return result;
    }
    return get_little_endian16(&volume->fat_sector[(cluster % FAT_ENTRIES_PER_SECTOR) * 2]);
}

/*
 * Set the FAT entry of cluster to value, in every copy of the FAT, and
 * write it to the card at once. Returns 0, or a negative error code.
 * Lock held.
 */
static int set_fat_entry(Fat16Volume *volume, uint16_t cluster, uint16_t value) {
    int result = load_fat_sector(volume, cluster);
    if (result < 0) {
        return result;
    }
    put_little_endian16(&volume->fat_sector[(cluster % FAT_ENTRIES_PER_SECTOR) * 2], value);
    return write_fat_sector(volume);
}

/*
 * A free cluster, already marked as the end of a chain in every FAT
 * copy, or -ENOSPC if the volume is full (or another negative error
 * code). The search starts where the last one ended, and goes around
 * the FAT once at most. Lock held.
 */
static int allocate_cluster(Fat16Volume *volume) {
    uint32_t end = volume->cluster_count + FIRST_CLUSTER;
    uint32_t cluster = volume->next_free;
    if ((cluster < FIRST_CLUSTER) || (cluster >= end)) {
        cluster = FIRST_CLUSTER;
    }
    for (uint32_t checked = 0; checked < volume->cluster_count; checked++) {
        int entry = next_cluster(volume, (uint16_t)cluster);    // Its FAT entry
        if (entry < 0) {
            return entry;
        }
        if (entry == FREE_CLUSTER) {
            // Marked before it is used: a cluster is never handed out twice
            int result = set_fat_entry(volume, (uint16_t)cluster, END_OF_CHAIN_MARK);
            if (result < 0) {
                return result;
            }
            volume->next_free = (uint16_t)(cluster + 1);
            return (int)cluster;
        }
        cluster++;
        if (cluster == end) {
            cluster = FIRST_CLUSTER;    // Around to the start
        }
    }
    return -ENOSPC;
}

/*
 * Find the sector that holds the position of fat_file, following the
 * cluster chain. Returns 1 and the sector in *sector, 0 at the end of
 * the root area or the chain, or a negative error code. Lock held.
 */
static int locate(Fat16File *fat_file, uint32_t *sector) {
    Fat16Volume *volume = fat_file->volume;
    uint32_t position = fat_file->file.position;
    if (fat_file->start_cluster == 0) {
        if ((!fat_file->file.is_directory) || (position >= volume->root_size)) {
            return 0;           // An empty file, or past the root area
        }
        *sector = volume->root_start + (position >> SECTOR_SHIFT);
        return 1;
    }

    uint32_t index = position >> volume->cluster_shift;
    if (index < fat_file->current_index) {
        fat_file->current_cluster = fat_file->start_cluster;   // Backwards: follow the chain from the start
        fat_file->current_index = 0;
    }
    while (true) {
        if (!is_valid_cluster(volume, fat_file->current_cluster)) {
            return -EIO;        // A broken chain
        }
        if (fat_file->current_index == index) {
            break;
        }
        int next = next_cluster(volume, fat_file->current_cluster);
        if (next < 0) {
            return next;
        }
        if (next >= END_OF_CHAIN) {
            return 0;
        }
        fat_file->current_cluster = next;
        fat_file->current_index++;
    }
    uint32_t cluster_sector = (uint32_t)(fat_file->current_cluster - FIRST_CLUSTER) << (volume->cluster_shift - SECTOR_SHIFT);
    uint32_t sector_in_cluster = (position >> SECTOR_SHIFT) & (volume->sectors_per_cluster - 1);
    *sector = volume->data_start + cluster_sector + sector_in_cluster;
    return 1;
}

/*
 * Read up to length bytes from the position of fat_file into buffer,
 * and move the position on. Works for files and directories alike.
 * Returns the number read, fewer at the end of the root area or the
 * chain, or a negative error code. Lock held.
 */
static int read_data(Fat16File *fat_file, uint8_t *buffer, uint32_t length) {
    Fat16Volume *volume = fat_file->volume;
    uint32_t done = 0;
    while (done < length) {
        uint32_t sector;
        int result = locate(fat_file, &sector);
        if (result <= 0) {
            return (result < 0) ? result : (int)done;
        }
        uint32_t offset = fat_file->file.position & (SECTOR_SIZE - 1);
        uint32_t part = SECTOR_SIZE - offset;
        if (part > (length - done)) {
            part = length - done;
        }
        if (part == SECTOR_SIZE) {
            result = read_sector(volume, sector, buffer + done);   // A whole sector: straight into the buffer
        } else {
            // Part of one: through the volume's buffer, unless the sector is already there
            if (sector != volume->sector_number) {
                result = read_sector(volume, sector, volume->sector);
                if (result < 0) {
                    volume->sector_number = NO_SECTOR;     // Half read: not valid
                    return result;
                }
                volume->sector_number = sector;
            }
            for (uint32_t i = 0; i < part; i++) {
                buffer[done + i] = volume->sector[offset + i];
            }
        }
        if (result < 0) {
            return result;
        }
        done += part;
        fat_file->file.position += part;
    }
    return (int)done;
}

/* The checksum of the 8.3 name of entry, as kept in its long name parts */
static uint8_t short_name_checksum(const uint8_t *entry) {
    uint8_t sum = 0;
    for (int i = 0; i < ENTRY_FULL_NAME_LENGTH; i++) {
        sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + entry[i]);
    }
    return sum;
}

/* The number of characters in a long name part, up to the end or padding */
static int long_name_part_length(const uint8_t *part) {
    int length = 0;
    while (length < LONG_NAME_PART_LENGTH) {
        uint16_t character = get_little_endian16(&part[long_name_offsets[length]]);
        if ((character == LONG_NAME_END) || (character == LONG_NAME_PADDING)) {
            break;
        }
        length++;
    }
    return length;
}

/*
 * Read the next directory entry that is in use into entry, skipping
 * deleted ones, the volume label and long name parts. The long name
 * that belongs to it goes into long_name, or "" if it has none that
 * fits in FILE_NAME_SIZE, is all ASCII and matches its checksum.
 * Where its first long name part is goes into *first_position, even if
 * the name does not fit or is not ASCII, or where the entry itself is
 * if it has no parts: everything from there to the entry belongs to it.
 * Returns 1, 0 at the end of the directory, or a negative error code.
 * Lock held.
 */
static int next_entry(Fat16File *directory, uint8_t *entry, char *long_name, uint32_t *first_position) {
    int next_part = -1;         // The part expected next, counting down to 0 when all have come. -1: none
    int length = 0;
    uint8_t checksum = 0;
    uint32_t first = 0;         // Where the first part is
    bool is_usable = false;     // The long name fits in FILE_NAME_SIZE and is ASCII, so far
    while (true) {
        int result = read_data(directory, entry, DIRECTORY_ENTRY_SIZE);
        if (result < DIRECTORY_ENTRY_SIZE) {
            return (result < 0) ? result : 0;
        }
        if (entry[0] == ENTRY_END) {
            directory->file.position -= DIRECTORY_ENTRY_SIZE;   // Stay on it: the next call ends too
            return 0;
        }
        if (entry[0] == ENTRY_DELETED) {
            next_part = -1;
            continue;
        }

        if (entry[ENTRY_ATTRIBUTES] == ATTRIBUTE_LONG_NAME) {
            int sequence = entry[0] & LONG_NAME_SEQUENCE;
            if ((entry[0] & LONG_NAME_LAST) != 0) {
                // The last part comes first, and gives the length of the whole name
                next_part = sequence;
                checksum = entry[LONG_NAME_CHECKSUM];
                first = directory->file.position - DIRECTORY_ENTRY_SIZE;
                length = ((sequence - 1) * LONG_NAME_PART_LENGTH) + long_name_part_length(entry);
                is_usable = (length < FILE_NAME_SIZE);  // Too long: the 8.3 name is shown
            }
            if ((next_part <= 0) || (sequence != next_part) || (entry[LONG_NAME_CHECKSUM] != checksum)) {
                next_part = -1;         // A part missing or out of order
                continue;
            }
            for (int i = 0; is_usable && (i < LONG_NAME_PART_LENGTH); i++) {
                int index = ((sequence - 1) * LONG_NAME_PART_LENGTH) + i;
                if (index >= length) {
                    break;
                }
                uint16_t character = get_little_endian16(&entry[long_name_offsets[i]]);
                if ((character < ' ') || (character > '~')) {
                    is_usable = false;  // Not ASCII: the 8.3 name is shown
                    break;
                }
                long_name[index] = (char)character;
            }
            next_part = sequence - 1;
            continue;
        }

        if ((entry[ENTRY_ATTRIBUTES] & ATTRIBUTE_VOLUME_LABEL) != 0) {
            next_part = -1;
            continue;
        }
        // An 8.3 entry: the long name parts are its own if all came, for this name
        bool has_long_name = (next_part == 0) && (checksum == short_name_checksum(entry));
        *first_position = has_long_name ? first : (directory->file.position - DIRECTORY_ENTRY_SIZE);
        if (has_long_name && is_usable) {
            long_name[length] = '\0';
        } else {
            long_name[0] = '\0';
        }
        return 1;
    }
}

/* Turn the name of entry, "FILE    TXT", into "FILE.TXT" */
static void get_entry_name(const uint8_t *entry, char *name) {
    int length = 0;
    for (int i = 0; (i < ENTRY_NAME_LENGTH) && (entry[i] != ' '); i++) {
        name[length++] = entry[i];
    }
    if ((length > 0) && (name[0] == ENTRY_STORED_E5)) {
        name[0] = (char)ENTRY_DELETED;
    }
    if (entry[ENTRY_NAME_LENGTH] != ' ') {
        name[length++] = '.';
        for (int i = ENTRY_NAME_LENGTH; (i < ENTRY_FULL_NAME_LENGTH) && (entry[i] != ' '); i++) {
            name[length++] = entry[i];
        }
    }
    name[length] = '\0';
}

/* The last change of entry as seconds since 1970, or 0 if it has none or it is out of range */
static uint32_t get_entry_modified(const uint8_t *entry) {
    uint16_t date = get_little_endian16(&entry[ENTRY_DATE]);
    uint16_t time = get_little_endian16(&entry[ENTRY_TIME]);
    struct tm modified;
    modified.tm_year = (date >> 9) + 80;        // Years since 1900, FAT counts from 1980
    modified.tm_mon = ((date >> 5) & 0x0F) - 1;
    modified.tm_mday = date & 0x1F;
    modified.tm_hour = time >> 11;
    modified.tm_min = (time >> 5) & 0x3F;
    modified.tm_sec = (time & 0x1F) * 2;
    if ((date == 0) || (modified.tm_mon < 0) || (modified.tm_mon > 11) || (modified.tm_mday == 0) ||
        (modified.tm_year > 205) || (modified.tm_hour > 23) || (modified.tm_min > 59)) {
        return 0;               // No date, or not one time_t can hold (after 2105)
    }
    return timegm(&modified);
}

static bool is_directory_entry(const uint8_t *entry) {
    return ((entry[ENTRY_ATTRIBUTES] & ATTRIBUTE_DIRECTORY) != 0);
}

/* A new open file at position 0, or NULL if there is no memory */
static Fat16File *new_file(Fat16Volume *volume, uint16_t start_cluster, uint32_t size, bool is_directory) {
    Fat16File *fat_file = allocate_kernel(sizeof(Fat16File));
    if (fat_file == NULL) {
        return NULL;
    }
    fat_file->file.ops = &fat16_file_ops;
    fat_file->file.position = 0;
    fat_file->file.size = size;
    fat_file->file.is_directory = is_directory;
    fat_file->volume = volume;
    fat_file->file.writable = false;
    fat_file->start_cluster = start_cluster;
    fat_file->current_cluster = start_cluster;
    fat_file->current_index = 0;
    fat_file->entry_sector = 0;
    fat_file->entry_offset = 0;
    fat_file->is_modified = false;
    return fat_file;
}

static int fat16_read(File *file, void *buffer, uint32_t length) {
    Fat16File *fat_file = (Fat16File *)file;
    if (file->is_directory) {
        return -EISDIR;
    }
    if (file->position >= file->size) {
        return 0;
    }
    if (length > (file->size - file->position)) {
        length = file->size - file->position;   // Not past the end: the last cluster is only partly used
    }
    mutex_lock(&fat_file->volume->lock);
    int result = read_data(fat_file, buffer, length);
    mutex_unlock(&fat_file->volume->lock);
    return result;
}

static int fat16_read_directory(File *file, DirectoryEntry *entry) {
    Fat16File *fat_file = (Fat16File *)file;
    if (!file->is_directory) {
        return -ENOTDIR;
    }
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    int result;
    mutex_lock(&fat_file->volume->lock);
    do {
        uint32_t first_position;
        result = next_entry(fat_file, raw, entry->name, &first_position);
    } while ((result == 1) && (raw[0] == '.'));     // Skip "." and "..": the path layer handles them
    mutex_unlock(&fat_file->volume->lock);
    if (result == 1) {
        if (entry->name[0] == '\0') {
            get_entry_name(raw, entry->name);       // No long name: the 8.3 one
        }
        entry->is_directory = is_directory_entry(raw);
        entry->is_hidden = ((raw[ENTRY_ATTRIBUTES] & ATTRIBUTE_HIDDEN) != 0);
        entry->modified = get_entry_modified(raw);
        entry->size = entry->is_directory ? 0 : get_little_endian32(&raw[ENTRY_SIZE]);
    }
    return result;
}

/*
 * Find name in directory: its 8.3 entry into raw, and where it is into
 * place. The position of directory is left as it was. Returns 1, 0 if
 * it is not there, or a negative error code. Lock held.
 */
static int find_entry(Fat16File *directory, const char *name, uint8_t *raw, EntryPlace *place) {
    char long_name[FILE_NAME_SIZE];
    char short_name[FILE_NAME_SIZE];
    int found;

    uint32_t position = directory->file.position;
    directory->file.position = 0;
    while ((found = next_entry(directory, raw, long_name, &place->first_position)) == 1) {
        get_entry_name(raw, short_name);
        if (names_equal(long_name, name) || names_equal(short_name, name)) {
            break;              // Either name will do, as in Windows
        }
    }
    // Where the entry is: next_entry has just read it
    if (found == 1) {
        directory->file.position -= DIRECTORY_ENTRY_SIZE;
        place->position = directory->file.position;
        place->offset = directory->file.position & (SECTOR_SIZE - 1);
        found = locate(directory, &place->sector);  // 1: found, the sector is set
    }
    directory->file.position = position;
    return found;
}

/*
 * Free cluster and the rest of the chain after it. The entries in one
 * FAT sector are all freed before it is written, once: a chain mostly
 * runs through a sector, 256 entries, before it goes on to the next.
 * Returns 0, or a negative error code. Lock held.
 */
static int free_chain(Fat16Volume *volume, uint16_t cluster) {
    bool is_changed = false;    // fat_sector has freed entries that are not written yet
    while (is_valid_cluster(volume, cluster)) {
        uint32_t sector = volume->fat_start + (cluster / FAT_ENTRIES_PER_SECTOR);
        if (is_changed && (sector != volume->fat_sector_number)) {
            // On to another sector: write this one before it is replaced
            int result = write_fat_sector(volume);
            if (result < 0) {
                return result;
            }
            is_changed = false;
        }
        int next = next_cluster(volume, cluster);
        if (next < 0) {
            return next;
        }
        put_little_endian16(&volume->fat_sector[(cluster % FAT_ENTRIES_PER_SECTOR) * 2], FREE_CLUSTER);
        is_changed = true;
        cluster = (next >= END_OF_CHAIN) ? 0 : (uint16_t)next;
    }
    return is_changed ? write_fat_sector(volume) : 0;
}

static int fat16_lookup(File *directory, const char *name, File **result) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;

    mutex_lock(&volume->lock);
    int found = find_entry(fat_directory, name, raw, &place);
    mutex_unlock(&volume->lock);
    if (found <= 0) {
        return (found < 0) ? found : -ENOENT;
    }

    // ".." of a directory in the root has cluster 0, so it opens the root area
    bool is_directory = is_directory_entry(raw);
    uint32_t size = is_directory ? 0 : get_little_endian32(&raw[ENTRY_SIZE]);
    Fat16File *fat_file = new_file(volume, get_little_endian16(&raw[ENTRY_CLUSTER]), size, is_directory);
    if (fat_file == NULL) {
        return -ENOMEM;
    }
    fat_file->entry_sector = place.sector;
    fat_file->entry_offset = place.offset;
    *result = &fat_file->file;
    return 0;
}

static int fat16_seek(File *file, uint32_t position) {
    if (file->is_directory && (position != 0)) {
        return -EINVAL;         // Directories only back to the start: entries are read whole
    }
    file->position = position;  // locate follows the chain from where it is, or from the start
    return (int)position;
}

/*
 * Give fat_file one more cluster, after locate has found the end of its
 * chain: current_cluster is then its last cluster (or it has none at
 * all). The new cluster is marked first and linked after, so a crash in
 * between only leaves a cluster fsck can free. Returns 0, or -ENOSPC or
 * another negative error code. Lock held.
 */
static int extend_chain(Fat16File *fat_file) {
    Fat16Volume *volume = fat_file->volume;
    int cluster = allocate_cluster(volume);
    if (cluster < 0) {
        return cluster;
    }
    if (fat_file->start_cluster == 0) {
        fat_file->start_cluster = (uint16_t)cluster;    // Its first: close writes it into the entry
        fat_file->current_index = 0;
    } else {
        int result = set_fat_entry(volume, fat_file->current_cluster, (uint16_t)cluster);
        if (result < 0) {
            return result;
        }
        fat_file->current_index++;
    }
    fat_file->current_cluster = (uint16_t)cluster;
    return 0;
}

/*
 * Write up to length bytes at the position. Past the end of the file's
 * clusters it gets new ones. Returns the number written, fewer (or
 * -ENOSPC if none) when the volume is full. Creating files is a later
 * step.
 */
static int fat16_write(File *file, const void *buffer, uint32_t length) {
    Fat16File *fat_file = (Fat16File *)file;
    Fat16Volume *volume = fat_file->volume;
    const uint8_t *bytes = buffer;
    uint32_t done = 0;
    int result = 0;
    mutex_lock(&volume->lock);
    while (done < length) {
        uint32_t sector;
        result = locate(fat_file, &sector);
        if (result == 0) {
            result = extend_chain(fat_file);    // Past the end of its clusters: one more
            if (result == 0) {
                continue;       // locate finds the sector in the new cluster
            }
        }
        if (result < 0) {
            break;
        }
        uint32_t offset = file->position & (SECTOR_SIZE - 1);
        uint32_t part = SECTOR_SIZE - offset;
        if (part > (length - done)) {
            part = length - done;
        }
        if (part == SECTOR_SIZE) {
            // A whole sector, straight from the buffer. A copy in the cache is old now
            result = write_sector(volume, sector, bytes + done);
            if (sector == volume->sector_number) {
                volume->sector_number = NO_SECTOR;
            }
        } else {
            // Part of one: read it, change the part, write it back, through the cache
            result = load_sector(volume, sector);
            if (result == 0) {
                for (uint32_t i = 0; i < part; i++) {
                    volume->sector[offset + i] = bytes[done + i];
                }
                result = write_sector(volume, sector, volume->sector);
            }
        }
        if (result < 0) {
            break;
        }
        done += part;
        file->position += part;
        if (file->position > file->size) {
            file->size = file->position;
        }
        fat_file->is_modified = true;
    }
    mutex_unlock(&volume->lock);
    return (done > 0) ? (int)done : result;     // What was written; an error shows on the next call
}

static int fat16_truncate(File *file) {
    Fat16File *fat_file = (Fat16File *)file;
    // Only the size: the clusters are written again from the start, and close
    // frees the ones the new contents do not need
    file->size = 0;
    file->position = 0;
    fat_file->current_cluster = fat_file->start_cluster;
    fat_file->current_index = 0;
    fat_file->is_modified = true;
    return 0;
}

/*
 * After writing: free the clusters past the end of the file, and write
 * its size, first cluster and date into its directory entry. Returns 0,
 * or a negative error code. Lock held.
 */
static int finish_writing(Fat16File *fat_file) {
    Fat16Volume *volume = fat_file->volume;
    uint32_t cluster_size = 1UL << volume->cluster_shift;
    uint32_t needed = (fat_file->file.size + cluster_size - 1) >> volume->cluster_shift;

    // Walk the clusters the contents need. previous: the last of them, cluster: the first one not needed
    uint16_t previous = 0;
    uint16_t cluster = fat_file->start_cluster;
    for (uint32_t i = 0; (i < needed) && is_valid_cluster(volume, cluster); i++) {
        previous = cluster;
        int next = next_cluster(volume, cluster);
        if (next < 0) {
            return next;
        }
        cluster = (next >= END_OF_CHAIN) ? 0 : (uint16_t)next;
    }
    int result = 0;
    if (previous == 0) {
        fat_file->start_cluster = 0;    // Empty now: the entry gets no first cluster
    } else if (is_valid_cluster(volume, cluster)) {
        result = set_fat_entry(volume, previous, END_OF_CHAIN_MARK);
    }
    if (result == 0) {
        result = free_chain(volume, cluster);   // The rest of the old chain
    }
    if (result < 0) {
        return result;
    }

    // The directory entry: size, first cluster, and the time if the clock is set
    result = load_sector(volume, fat_file->entry_sector);
    if (result < 0) {
        return result;
    }
    uint8_t *entry = &volume->sector[fat_file->entry_offset];
    put_little_endian16(&entry[ENTRY_CLUSTER], fat_file->start_cluster);
    put_little_endian32(&entry[ENTRY_SIZE], fat_file->file.size);
    time_t now = k_time();
    if (now != 0) {
        struct tm date;
        gmtime_r(&now, &date);
        if (date.tm_year >= 80) {   // FAT dates start in 1980
            put_little_endian16(&entry[ENTRY_TIME],
                                (date.tm_hour << 11) | (date.tm_min << 5) | (date.tm_sec / 2U));
            put_little_endian16(&entry[ENTRY_DATE],
                                ((date.tm_year - 80) << 9) | ((date.tm_mon + 1) << 5) | date.tm_mday);
        }
    }
    return write_sector(volume, fat_file->entry_sector, volume->sector);
}

static int fat16_close(File *file) {
    Fat16File *fat_file = (Fat16File *)file;
    int result = 0;
    if (fat_file->is_modified) {
        mutex_lock(&fat_file->volume->lock);
        result = finish_writing(fat_file);
        mutex_unlock(&fat_file->volume->lock);
    }
    free_kernel(file);
    return result;
}

/*
 * Mark the entries of directory from place->first_position up to and
 * including the 8.3 entry as deleted: its long name parts first, so a
 * crash in between leaves a file without its long name, not parts
 * without a file. Each sector is written once, when all its entries
 * are marked. Returns 0, or a negative error code. Lock held.
 */
static int delete_entries(Fat16File *directory, const EntryPlace *place) {
    Fat16Volume *volume = directory->volume;
    uint32_t saved_position = directory->file.position;
    bool is_changed = false;    // volume->sector has marked entries that are not written yet
    int result = 0;
    for (uint32_t position = place->first_position; position <= place->position;
         position += DIRECTORY_ENTRY_SIZE) {
        uint32_t sector;
        directory->file.position = position;
        result = locate(directory, &sector);
        if (result == 0) {
            result = -EIO;      // Not there: next_entry has just read it
        }
        if (result < 0) {
            break;
        }
        if (is_changed && (sector != volume->sector_number)) {
            // On to the next sector: write this one before it is replaced
            result = write_sector(volume, volume->sector_number, volume->sector);
            if (result < 0) {
                break;
            }
            is_changed = false;
        }
        result = load_sector(volume, sector);
        if (result < 0) {
            break;
        }
        volume->sector[position & (SECTOR_SIZE - 1)] = ENTRY_DELETED;
        is_changed = true;
    }
    if ((result >= 0) && is_changed) {
        result = write_sector(volume, volume->sector_number, volume->sector);
    }
    directory->file.position = saved_position;
    return (result < 0) ? result : 0;
}

/*
 * Remove name from directory: mark its entries as deleted, then free
 * its clusters. In that order, so a crash in between only leaves
 * clusters fsck can free, never an entry pointing at free ones.
 * Directories are not removed here (rmdir is a later step).
 */
static int fat16_unlink(File *directory, const char *name) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;

    mutex_lock(&volume->lock);
    int result = find_entry(fat_directory, name, raw, &place);
    if (result == 0) {
        result = -ENOENT;
    } else if ((result == 1) && is_directory_entry(raw)) {
        result = -EISDIR;
    } else if (result == 1) {
        result = delete_entries(fat_directory, &place);
        if (result == 0) {
            result = free_chain(volume, get_little_endian16(&raw[ENTRY_CLUSTER]));
        }
    }
    mutex_unlock(&volume->lock);
    return result;
}

static const FileOps fat16_file_ops = {
    .read = fat16_read,
    .write = fat16_write,
    .truncate = fat16_truncate,
    .seek = fat16_seek,
    .read_directory = fat16_read_directory,
    .lookup = fat16_lookup,
    .unlink = fat16_unlink,
    .close = fat16_close
};

static int fat16_root(FileSystem *file_system, File **directory) {
    Fat16File *root = new_file((Fat16Volume *)file_system, 0, 0, true);
    if (root == NULL) {
        return -ENOMEM;
    }
    *directory = &root->file;
    return 0;
}

static const FileSystemOps fat16_file_system_ops = {
    .root = fat16_root
};

static bool is_valid_fat16(uint8_t *boot_sector) {
    // Check for magic number and 512 bytes per sector
    if ((boot_sector[0x1fe] != 0x55) || (boot_sector[0x1ff] != 0xaa) || (boot_sector[0x0b] != 0x00) ||
        (boot_sector[0x0c] != 0x02)) {
        return false;
    }
    // Sectors per cluster must be a nonzero power of two
    uint8_t sectors_per_cluster = boot_sector[BOOT_SECTORS_PER_CLUSTER];
    if ((sectors_per_cluster == 0) || ((sectors_per_cluster & (sectors_per_cluster - 1)) != 0)) {
        return false;
    }
    // Reserved sectors and FAT count must be nonzero, and FAT16 must have
    // a root entry count (FAT32 has 0) and sectors per FAT in the 16-bit field
    if ((get_little_endian16(&boot_sector[BOOT_RESERVED_SECTORS]) == 0) || (boot_sector[BOOT_FAT_COUNT] == 0) ||
        (get_little_endian16(&boot_sector[BOOT_ROOT_ENTRIES]) == 0) ||
        (get_little_endian16(&boot_sector[BOOT_SECTORS_PER_FAT]) == 0)) {
        return false;
    }
    return true;
}

/*
 * Work out where the FAT, the root directory area and the data area are,
 * from the boot sector in volume->sector, already checked by
 * is_valid_fat16. Returns 0, or -EINVAL if it does not add up to FAT16.
 */
static int read_layout(Fat16Volume *volume) {
    const uint8_t *boot = volume->sector;
    uint16_t reserved_sectors = get_little_endian16(&boot[BOOT_RESERVED_SECTORS]);
    uint16_t sectors_per_fat = get_little_endian16(&boot[BOOT_SECTORS_PER_FAT]);
    uint32_t total_sectors = get_little_endian16(&boot[BOOT_TOTAL_SECTORS_16]);
    if (total_sectors == 0) {
        total_sectors = get_little_endian32(&boot[BOOT_TOTAL_SECTORS_32]);
    }

    volume->fat_start = reserved_sectors;
    volume->sectors_per_fat = sectors_per_fat;
    volume->fat_count = boot[BOOT_FAT_COUNT];
    volume->root_start = reserved_sectors + ((uint32_t)boot[BOOT_FAT_COUNT] * sectors_per_fat);
    volume->root_size = (uint32_t)get_little_endian16(&boot[BOOT_ROOT_ENTRIES]) * DIRECTORY_ENTRY_SIZE;
    volume->data_start = volume->root_start + ((volume->root_size + SECTOR_SIZE - 1) >> SECTOR_SHIFT);
    if ((total_sectors <= volume->data_start) || (total_sectors > volume->file_system.device->sector_count)) {
        return -EINVAL;
    }

    volume->sectors_per_cluster = boot[BOOT_SECTORS_PER_CLUSTER];
    volume->cluster_shift = SECTOR_SHIFT;
    for (uint8_t count = volume->sectors_per_cluster; count > 1; count >>= 1) {
        volume->cluster_shift++;
    }
    volume->cluster_count = (total_sectors - volume->data_start) >> (volume->cluster_shift - SECTOR_SHIFT);

    // The cluster count alone decides FAT12, FAT16 or FAT32 (the "FAT16   " text
    // in the boot sector is only a label). The FAT must have room for all of them
    if ((volume->cluster_count < MIN_CLUSTERS) || (volume->cluster_count > MAX_CLUSTERS) ||
        (((uint32_t)sectors_per_fat * FAT_ENTRIES_PER_SECTOR) < (volume->cluster_count + FIRST_CLUSTER))) {
        return -EINVAL;
    }
    return 0;
}

int fat16_mount(BlockDevice *device, FileSystem **file_system) {
    static const Mutex unlocked_mutex;      // All zero
    Fat16Volume *volume = allocate_kernel(sizeof(Fat16Volume));
    if (volume == NULL) {
        return -ENOMEM;
    }
    volume->file_system.ops = &fat16_file_system_ops;
    volume->file_system.device = device;
    volume->lock = unlocked_mutex;
    volume->fat_sector_number = 0;
    volume->sector_number = NO_SECTOR;
    volume->next_free = FIRST_CLUSTER;

    int result = read_sector(volume, 0, volume->sector);
    if ((result == 0) && !is_valid_fat16(volume->sector)) {
        result = -EINVAL;
    }
    if (result == 0) {
        result = read_layout(volume);
    }
    if (result < 0) {
        free_kernel(volume);
        return result;
    }
    *file_system = &volume->file_system;
    return 0;
}
