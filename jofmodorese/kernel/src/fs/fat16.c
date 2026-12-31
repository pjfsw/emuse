#include "fat16.h"
#include "errors.h"
#include "../allocator.h"
#include "../mutex.h"
#include <time.h>               // timegm and gmtime_r, from the libc
#include "../clock.h"
#include "../kstring.h"

// FAT16: reading and writing files, which grow and shrink as needed,
// creating, renaming and removing them and directories, with long names.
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
#define MAX_ALIAS_NUMBER        999999      // The highest N in an alias "NAME~N": 6 digits leave 1 name character
#define MAX_DIRECTORY_DEPTH     128         // More than a path has room for
#define ALIAS_NUMBERS_NOTED     256         // Aliases taken that are noted one by one, to reuse the lowest free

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
#define ENTRY_CASE              12          // 8 bits: the name or extension is shown in lower case (Windows NT)
#define ENTRY_CREATED_TIME      14          // 16 bits, as ENTRY_TIME
#define ENTRY_CREATED_DATE      16          // 16 bits, as ENTRY_DATE
#define ENTRY_ACCESSED_DATE     18          // 16 bits, as ENTRY_DATE
#define EARLIEST_DATE           ((1 << 5) | 1)  // 1980-01-01, as ENTRY_DATE: for new files when the clock is not set
#define ENTRY_TIME              22          // 16 bits: last change, hour << 11 | minute << 5 | second / 2
#define ENTRY_DATE              24          // 16 bits: last change, (year - 1980) << 9 | month << 5 | day
#define ENTRY_CLUSTER           26          // 16 bits: first cluster
#define ENTRY_SIZE              28          // 32 bits: size in bytes
#define ENTRY_END               0x00        // First name byte: no more entries after this one
#define ENTRY_DELETED           0xE5        // First name byte: a deleted entry
#define ENTRY_STORED_E5         0x05        // First name byte: a name that really starts with 0xE5
#define ATTRIBUTE_READ_ONLY     0x01        // A file that must not be changed, removed or renamed
#define ATTRIBUTE_HIDDEN        0x02        // Windows sets it on "System Volume Information"
#define ATTRIBUTE_VOLUME_LABEL  0x08        // Also set in all long name parts
#define ATTRIBUTE_DIRECTORY     0x10
#define ATTRIBUTE_ARCHIVE       0x20        // Changed since the last backup: set on new files
#define ATTRIBUTE_LONG_NAME     0x0F        // A long name part: read-only, hidden, system and volume label
#define CASE_LOWER_NAME         0x08        // In ENTRY_CASE: "readme.txt" is kept as "README  TXT" with both
#define CASE_LOWER_EXTENSION    0x10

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

struct Fat16File;

// A sector of the first FAT, in memory
typedef struct {
    uint32_t number;            // Its sector number, 0 if none (sector 0 is never in the FAT)
    uint8_t  data[SECTOR_SIZE];
} FatSector;

// A mounted FAT16 volume
typedef struct {
    FileSystem file_system;     // MUST be first: the FileSystem * is cast back to Fat16Volume *
    Mutex    lock;              // One task at a time uses the buffers and the open files' positions
    struct Fat16File *open_files;   // All open files and directories, linked by next_open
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
    FatSector fat_sectors[2];   // The last ones used: when copying, one for each file
    FatSector *fat_sector;      // The one load_fat_sector found last
    FatSector *changed_fat_sector;  // The one with changes that are not on the card yet, or NULL: see write_fat_changes
    uint32_t sector_number;     // The sector in sector, or NO_SECTOR
    uint8_t  sector[SECTOR_SIZE];       // For the boot sector, and for reads and writes of part of a
                                        // sector: kept for the next part (directory entries, small reads).
                                        // Writes go through it, or make it NO_SECTOR, so it stays up to date
} Fat16Volume;

// An open FAT16 file or directory
typedef struct Fat16File {
    File file;                  // MUST be first: the File * is cast back to Fat16File *
    Fat16Volume *volume;
    struct Fat16File *next_open;    // In the volume's open_files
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

static char to_lower(char c) {
    return ((c >= 'A') && (c <= 'Z')) ? (c - 'A' + 'a') : c;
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
 * Write the changes in the FAT to the card, if there are any: to the
 * first FAT and the same place in every other copy. They are kept in
 * memory as long as possible, since a growing file changes the same
 * sector for every new cluster. But they must be on the card before a
 * directory entry there needs them, and when a file is closed. Returns
 * 0, or a negative error code: then they are lost, and the FAT is read
 * from the card again. finish_writing finds the files they were for.
 * Lock held.
 */
static int write_fat_changes(Fat16Volume *volume) {
    FatSector *changed = volume->changed_fat_sector;
    if (changed == NULL) {
        return 0;
    }
    volume->changed_fat_sector = NULL;
    for (uint8_t copy = 0; copy < volume->fat_count; copy++) {
        uint32_t sector = changed->number + ((uint32_t)copy * volume->sectors_per_fat);
        int result = write_sector(volume, sector, changed->data);
        if (result < 0) {
            changed->number = 0;
            return result;
        }
    }
    return 0;
}

/*
 * Make the sector of the first FAT that holds the entry of cluster the
 * one in volume->fat_sector, reading it unless it is in memory already.
 * It replaces the one used longest ago, but never the one with changes:
 * reading does not write. The other copies of the FAT are never read:
 * they are written as copies of the first. Returns 0, or a negative
 * error code. Lock held.
 */
static int load_fat_sector(Fat16Volume *volume, uint16_t cluster) {
    uint32_t sector = volume->fat_start + (cluster / FAT_ENTRIES_PER_SECTOR);
    if (volume->fat_sector->number == sector) {
        return 0;
    }
    FatSector *other = &volume->fat_sectors[(volume->fat_sector == &volume->fat_sectors[0]) ? 1 : 0];
    if (other->number != sector) {
        if (other == volume->changed_fat_sector) {
            other = volume->fat_sector;
        }
        int result = read_sector(volume, sector, other->data);
        other->number = (result < 0) ? 0 : sector;      // Half read: not valid
        if (result < 0) {
            return result;
        }
    }
    volume->fat_sector = other;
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
    return get_little_endian16(&volume->fat_sector->data[(cluster % FAT_ENTRIES_PER_SECTOR) * 2]);
}

/*
 * Set the FAT entry of cluster to value, in memory: write_fat_changes
 * puts it on the card. Changes in another sector are written first, so
 * they reach the card in the order they were made. Returns 0, or a
 * negative error code. Lock held.
 */
static int set_fat_entry(Fat16Volume *volume, uint16_t cluster, uint16_t value) {
    int result = load_fat_sector(volume, cluster);
    if ((result == 0) && (volume->changed_fat_sector != volume->fat_sector)) {
        result = write_fat_changes(volume);
    }
    if (result < 0) {
        return result;
    }
    put_little_endian16(&volume->fat_sector->data[(cluster % FAT_ENTRIES_PER_SECTOR) * 2], value);
    volume->changed_fat_sector = volume->fat_sector;
    return 0;
}

/*
 * A free cluster, already marked as the end of a chain (in memory, as
 * set_fat_entry does), or -ENOSPC if the volume is full (or another negative error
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

/*
 * Turn the name of entry, "FILE    TXT", into "FILE.TXT", or into
 * "file.txt" as its case flags say
 */
static void get_entry_name(const uint8_t *entry, char *name) {
    bool is_lower_name = ((entry[ENTRY_CASE] & CASE_LOWER_NAME) != 0);
    bool is_lower_extension = ((entry[ENTRY_CASE] & CASE_LOWER_EXTENSION) != 0);
    int length = 0;
    for (int i = 0; (i < ENTRY_NAME_LENGTH) && (entry[i] != ' '); i++) {
        name[length++] = is_lower_name ? to_lower(entry[i]) : entry[i];
    }
    if ((length > 0) && (name[0] == ENTRY_STORED_E5)) {
        name[0] = (char)ENTRY_DELETED;
    }
    if (entry[ENTRY_NAME_LENGTH] != ' ') {
        name[length++] = '.';
        for (int i = ENTRY_NAME_LENGTH; (i < ENTRY_FULL_NAME_LENGTH) && (entry[i] != ' '); i++) {
            name[length++] = is_lower_extension ? to_lower(entry[i]) : entry[i];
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

/* time in FAT's format, to the even second, or false if it is before 1980, where FAT dates start */
static bool get_fat_time(time_t time, uint16_t *fat_date, uint16_t *fat_time) {
    struct tm date;
    gmtime_r(&time, &date);
    if (date.tm_year < 80) {
        return false;
    }
    *fat_time = (date.tm_hour << 11) | (date.tm_min << 5) | (date.tm_sec / 2U);
    *fat_date = ((date.tm_year - 80) << 9) | ((date.tm_mon + 1) << 5) | date.tm_mday;
    return true;
}

static bool is_directory_entry(const uint8_t *entry) {
    return ((entry[ENTRY_ATTRIBUTES] & ATTRIBUTE_DIRECTORY) != 0);
}

/* On directories the attribute means nothing: Windows uses it to mark folders with their own icon */
static bool is_read_only_file(const uint8_t *entry) {
    return ((entry[ENTRY_ATTRIBUTES] & ATTRIBUTE_READ_ONLY) != 0) && !is_directory_entry(entry);
}

/* Fill in fat_file as an open file at position 0 */
static void init_file(Fat16File *fat_file, Fat16Volume *volume, uint16_t start_cluster, uint32_t size,
                      bool is_directory) {
    fat_file->file.ops = &fat16_file_ops;
    fat_file->file.position = 0;
    fat_file->file.size = size;
    fat_file->file.is_directory = is_directory;
    fat_file->volume = volume;
    fat_file->next_open = NULL;
    fat_file->file.writable = false;
    fat_file->start_cluster = start_cluster;
    fat_file->current_cluster = start_cluster;
    fat_file->current_index = 0;
    fat_file->entry_sector = 0;
    fat_file->entry_offset = 0;
    fat_file->is_modified = false;
}

/*
 * A new open file at position 0, in the volume's list of open files, or
 * NULL if there is no memory. Its directory entry is at entry_offset in
 * entry_sector, both 0 for the root directory. Lock held, since before
 * the entry was found: so it can not be removed in between.
 */
static Fat16File *new_file(Fat16Volume *volume, uint16_t start_cluster, uint32_t size, bool is_directory,
                           uint32_t entry_sector, uint16_t entry_offset) {
    Fat16File *fat_file = allocate_kernel(sizeof(Fat16File));
    if (fat_file != NULL) {
        init_file(fat_file, volume, start_cluster, size, is_directory);
        fat_file->entry_sector = entry_sector;
        fat_file->entry_offset = entry_offset;
        fat_file->next_open = volume->open_files;
        volume->open_files = fat_file;
    }
    return fat_file;
}

/*
 * An open file or directory with its entry at entry_offset in
 * entry_sector, other than except (NULL: any), or NULL if there is
 * none. The place of the entry is what tells files apart: it stays the
 * same as long as the file exists. Lock held.
 */
static Fat16File *find_open_file(Fat16Volume *volume, uint32_t entry_sector, uint16_t entry_offset,
                                 const Fat16File *except) {
    Fat16File *fat_file = volume->open_files;
    while ((fat_file != NULL) && ((fat_file == except) || (fat_file->entry_sector != entry_sector) ||
                                  (fat_file->entry_offset != entry_offset))) {
        fat_file = fat_file->next_open;
    }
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

/* Fill in entry from the 8.3 entry raw, all but the name */
static void get_entry_information(const uint8_t *raw, DirectoryEntry *entry) {
    entry->is_directory = is_directory_entry(raw);
    entry->is_hidden = ((raw[ENTRY_ATTRIBUTES] & ATTRIBUTE_HIDDEN) != 0);
    entry->is_read_only = is_read_only_file(raw);
    entry->modified = get_entry_modified(raw);
    entry->size = entry->is_directory ? 0 : get_little_endian32(&raw[ENTRY_SIZE]);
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
        get_entry_information(raw, entry);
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
 * Free cluster and the rest of the chain after it (0: nothing to free),
 * and write all changes in the FAT to the card. Returns 0, or a
 * negative error code. Lock held.
 */
static int free_chain(Fat16Volume *volume, uint16_t cluster) {
    while (is_valid_cluster(volume, cluster)) {
        int next = next_cluster(volume, cluster);
        if (next < 0) {
            return next;
        }
        int result = set_fat_entry(volume, cluster, FREE_CLUSTER);
        if (result < 0) {
            return result;
        }
        cluster = (next >= END_OF_CHAIN) ? 0 : (uint16_t)next;
    }
    return write_fat_changes(volume);
}

static int fat16_lookup(File *directory, const char *name, File **result) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;

    mutex_lock(&volume->lock);
    int status = find_entry(fat_directory, name, raw, &place);
    if (status == 0) {
        status = -ENOENT;
    } else if (status == 1) {
        // Many may read a file, but not while one writes it. A writer is always the only one that has it open
        Fat16File *open_file = find_open_file(volume, place.sector, place.offset, NULL);
        if ((open_file != NULL) && open_file->file.writable) {
            status = -EBUSY;
        } else {
            // ".." of a directory in the root has cluster 0, so it opens the root area
            bool is_directory = is_directory_entry(raw);
            uint32_t size = is_directory ? 0 : get_little_endian32(&raw[ENTRY_SIZE]);
            Fat16File *fat_file = new_file(volume, get_little_endian16(&raw[ENTRY_CLUSTER]), size,
                                           is_directory, place.sector, place.offset);
            status = (fat_file == NULL) ? -ENOMEM : 0;
            if (fat_file != NULL) {
                *result = &fat_file->file;
            }
        }
    }
    mutex_unlock(&volume->lock);
    return status;
}

/* Let an open file be written, if it is not read-only and nobody else has it open */
static int fat16_open_for_writing(File *file) {
    Fat16File *fat_file = (Fat16File *)file;
    Fat16Volume *volume = fat_file->volume;
    mutex_lock(&volume->lock);
    int result = load_sector(volume, fat_file->entry_sector);   // Usually there already: lookup has just read it
    if ((result == 0) && is_read_only_file(&volume->sector[fat_file->entry_offset])) {
        result = -EACCES;
    } else if ((result == 0) &&
               (find_open_file(volume, fat_file->entry_sector, fat_file->entry_offset, fat_file) != NULL)) {
        result = -EBUSY;
    }
    if (result == 0) {
        file->writable = true;
    }
    mutex_unlock(&volume->lock);
    return result;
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
 * all). The new cluster is marked first and linked after: if they are in
 * different FAT sectors, a crash in between only leaves a cluster fsck
 * can free. They reach the card when the file is closed, at the latest.
 * Returns 0, or -ENOSPC or another negative error code. Lock held.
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
    uint32_t count = 0;
    for (; (count < needed) && is_valid_cluster(volume, cluster); count++) {
        previous = cluster;
        int next = next_cluster(volume, cluster);
        if (next < 0) {
            return next;
        }
        cluster = (next >= END_OF_CHAIN) ? 0 : (uint16_t)next;
    }
    if (count < needed) {
        return -EIO;            // Changes in the FAT were lost: the entry on the card stays as it was
    }
    int result = 0;
    if (previous == 0) {
        fat_file->start_cluster = 0;    // Empty now: the entry gets no first cluster
    } else if (is_valid_cluster(volume, cluster)) {
        result = set_fat_entry(volume, previous, END_OF_CHAIN_MARK);
    }
    if (result == 0) {
        result = free_chain(volume, cluster);   // The rest of the old chain. The whole FAT is on the card after it
    }
    if (result < 0) {
        return result;
    }

    // The directory entry: size, first cluster, and the time if the clock is set. If
    // not, the date stays as it was: a real one is better than 1980 (EARLIEST_DATE)
    result = load_sector(volume, fat_file->entry_sector);
    if (result < 0) {
        return result;
    }
    uint8_t *entry = &volume->sector[fat_file->entry_offset];
    put_little_endian16(&entry[ENTRY_CLUSTER], fat_file->start_cluster);
    put_little_endian32(&entry[ENTRY_SIZE], fat_file->file.size);
    uint16_t fat_date;
    uint16_t fat_time;
    if (get_fat_time(k_time(), &fat_date, &fat_time)) {     // The clock is 0, before 1980, if it is not set
        put_little_endian16(&entry[ENTRY_TIME], fat_time);
        put_little_endian16(&entry[ENTRY_DATE], fat_date);
    }
    return write_sector(volume, fat_file->entry_sector, volume->sector);
}

static int fat16_close(File *file) {
    Fat16File *fat_file = (Fat16File *)file;
    Fat16Volume *volume = fat_file->volume;
    int result = 0;
    mutex_lock(&volume->lock);
    if (fat_file->is_modified) {
        result = finish_writing(fat_file);
    }
    // Out of the list only now: until its entry is updated, nobody else may open it
    Fat16File **link = &volume->open_files;
    while (*link != fat_file) {
        link = &(*link)->next_open;
    }
    *link = fat_file->next_open;
    mutex_unlock(&volume->lock);
    free_kernel(file);
    return result;
}

/*
 * Make the sector with the entry at position of directory the one in
 * volume->sector, to change the entry there. If *is_changed, the
 * sector that was there has changes: it is written first, and
 * *is_changed cleared. So each sector is written once, when the next
 * entry is in another one; the caller writes the last one. Leaves the
 * position of directory at position. Returns 0, or a negative error
 * code. Lock held.
 */
static int load_entry(Fat16File *directory, uint32_t position, bool *is_changed) {
    Fat16Volume *volume = directory->volume;
    uint32_t sector;
    directory->file.position = position;
    int result = locate(directory, &sector);
    if (result == 0) {
        return -EIO;            // Past the end: entries are only changed where they were read
    }
    if (result < 0) {
        return result;
    }
    if (*is_changed && (sector != volume->sector_number)) {
        result = write_sector(volume, volume->sector_number, volume->sector);
        if (result < 0) {
            return result;
        }
        *is_changed = false;
    }
    return load_sector(volume, sector);
}

/*
 * Mark the entries of directory from place->first_position up to and
 * including the 8.3 entry as deleted: its long name parts first, so a
 * crash in between leaves a file without its long name, not parts
 * without a file. Returns 0, or a negative error code. Lock held.
 */
static int delete_entries(Fat16File *directory, const EntryPlace *place) {
    Fat16Volume *volume = directory->volume;
    uint32_t saved_position = directory->file.position;
    bool is_changed = false;    // volume->sector has marked entries that are not written yet
    int result = 0;
    for (uint32_t position = place->first_position; position <= place->position;
         position += DIRECTORY_ENTRY_SIZE) {
        result = load_entry(directory, position, &is_changed);
        if (result < 0) {
            break;
        }
        volume->sector[position & (SECTOR_SIZE - 1)] = ENTRY_DELETED;
        is_changed = true;
    }
    if ((result == 0) && is_changed) {
        result = write_sector(volume, volume->sector_number, volume->sector);
    }
    directory->file.position = saved_position;
    return result;
}

/*
 * Look for entries besides "." and ".." in the directory that starts at
 * start_cluster, through all its clusters. Hidden entries count too.
 * Returns 0 if there are none, -ENOTEMPTY, or another negative error
 * code. Lock held.
 */
static int check_empty(Fat16Volume *volume, uint16_t start_cluster) {
    Fat16File directory;        // Only used here: not from the heap, as open files are
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    char long_name[FILE_NAME_SIZE];
    uint32_t first_position;
    int result;
    init_file(&directory, volume, start_cluster, 0, true);
    do {
        result = next_entry(&directory, raw, long_name, &first_position);
    } while ((result == 1) && (raw[0] == '.'));
    return (result == 1) ? -ENOTEMPTY : result;
}

/*
 * Remove name from directory: a directory, which must be empty, if
 * is_directory, otherwise a file. Not while it is open: -EBUSY, and
 * not a read-only file: -EACCES. Its entries are marked as deleted,
 * and then its clusters freed. In that order, so a crash in between
 * only leaves clusters fsck can free, never an entry pointing at free
 * ones.
 */
static int remove_name(File *directory, const char *name, bool is_directory) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;

    mutex_lock(&volume->lock);
    int result = find_entry(fat_directory, name, raw, &place);
    if (result == 0) {
        result = -ENOENT;
    } else if ((result == 1) && (is_directory_entry(raw) != is_directory)) {
        result = is_directory ? -ENOTDIR : -EISDIR;
    } else if ((result == 1) && is_read_only_file(raw)) {
        result = -EACCES;
    } else if ((result == 1) && (find_open_file(volume, place.sector, place.offset, NULL) != NULL)) {
        result = -EBUSY;        // Its clusters are in use
    } else if (result == 1) {
        uint16_t start_cluster = get_little_endian16(&raw[ENTRY_CLUSTER]);
        result = is_directory ? check_empty(volume, start_cluster) : 0;
        if (result == 0) {
            result = delete_entries(fat_directory, &place);
        }
        if (result == 0) {
            result = free_chain(volume, start_cluster);
        }
    }
    mutex_unlock(&volume->lock);
    return result;
}

static int fat16_unlink(File *directory, const char *name) {
    return remove_name(directory, name, false);
}

static int fat16_remove_directory(File *directory, const char *name) {
    return remove_name(directory, name, true);
}

// What make_short_name found
#define SHORT_NAME_EXACT        0           // The name fits 8.3, with the case flags: no long name needed
#define SHORT_NAME_CASE         1           // It fits only in upper case: a long name, and the alias is the name
#define SHORT_NAME_LOSSY        2           // It does not fit: a long name, and an alias "NAME~N"

/* True if c may be in an 8.3 name: letters (kept in upper case), digits and some others */
static bool is_short_name_character(char c) {
    if (((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')) || ((c >= '0') && (c <= '9'))) {
        return true;
    }
    for (const char *other = "!#$%&'()-@^_`{}~"; *other != '\0'; other++) {
        if (c == *other) {
            return true;
        }
    }
    return false;
}

/*
 * True if name can be a long name: printable ASCII only (the long names
 * read back are ASCII only too), none of the characters Windows
 * forbids, and not ending with a space or a dot, which Windows drops
 */
static bool is_valid_long_name(const char *name) {
    if (*name == '\0') {
        return false;
    }
    const char *c = name;
    for (; *c != '\0'; c++) {
        if ((*c < ' ') || (*c > '~')) {
            return false;
        }
        for (const char *forbidden = "\"*/:<>?\\|"; *forbidden != '\0'; forbidden++) {
            if (*c == *forbidden) {
                return false;
            }
        }
    }
    return (c[-1] != ' ') && (c[-1] != '.');
}

/*
 * Copy the characters from start to end into the 8.3 field at field
 * (size characters, already spaces), in upper case. Spaces and dots are
 * dropped, other characters an 8.3 name can not have become '_'. The
 * case of the letters goes into *case_flags, as flag if all are lower
 * case and with SHORT_NAME_CASE in the result if they are mixed.
 * Returns SHORT_NAME_EXACT, SHORT_NAME_CASE or SHORT_NAME_LOSSY.
 */
static int make_short_name_part(const char *start, const char *end, uint8_t *field, int size,
                                uint8_t flag, uint8_t *case_flags) {
    int kind = SHORT_NAME_EXACT;
    bool has_lower = false;
    bool has_upper = false;
    int length = 0;
    for (const char *c = start; c < end; c++) {
        if ((*c == ' ') || (*c == '.')) {
            kind = SHORT_NAME_LOSSY;
            continue;
        }
        if (length == size) {
            kind = SHORT_NAME_LOSSY;    // Too long: cut short
            break;
        }
        if (!is_short_name_character(*c)) {
            kind = SHORT_NAME_LOSSY;
            field[length++] = '_';
            continue;
        }
        has_lower = has_lower || ((*c >= 'a') && (*c <= 'z'));
        has_upper = has_upper || ((*c >= 'A') && (*c <= 'Z'));
        field[length++] = to_upper(*c);
    }
    if (has_lower && has_upper && (kind == SHORT_NAME_EXACT)) {
        kind = SHORT_NAME_CASE;
    } else if (has_lower) {
        *case_flags |= flag;
    }
    return kind;
}

/*
 * Make the 8.3 name for name, a valid long name, in entry: the 11 name
 * bytes, and the case flags if it fits exactly. The extension is what
 * comes after the last dot, unless the name starts with that dot
 * (".profile"). Returns SHORT_NAME_EXACT, SHORT_NAME_CASE or
 * SHORT_NAME_LOSSY: for the last, the name part is only the start of an
 * alias, see make_unique_alias.
 */
static int make_short_name(const char *name, uint8_t *entry) {
    const char *end = name + kstrlen(name);
    const char *dot = NULL;
    for (const char *c = name + 1; c < end; c++) {
        if (*c == '.') {
            dot = c;
        }
    }
    for (int i = 0; i < ENTRY_FULL_NAME_LENGTH; i++) {
        entry[i] = ' ';
    }
    uint8_t case_flags = 0;
    int kind = make_short_name_part(name, (dot != NULL) ? dot : end, entry, ENTRY_NAME_LENGTH,
                                    CASE_LOWER_NAME, &case_flags);
    if (dot != NULL) {
        int extension_kind = make_short_name_part(dot + 1, end, &entry[ENTRY_NAME_LENGTH],
                                                  ENTRY_FULL_NAME_LENGTH - ENTRY_NAME_LENGTH,
                                                  CASE_LOWER_EXTENSION, &case_flags);
        if (extension_kind > kind) {
            kind = extension_kind;      // The worse of the two
        }
    }
    if (entry[0] == ' ') {
        entry[0] = '_';                 // Nothing left of the name part (" .txt")
        kind = SHORT_NAME_LOSSY;
    }
    entry[ENTRY_CASE] = (kind == SHORT_NAME_EXACT) ? case_flags : 0;
    return kind;
}

/*
 * Put the start of an alias, base (8 characters, padded with spaces),
 * with "~number" after it into the name part of entry: "MYLONG~1". The
 * base is cut short to make room.
 */
static void put_alias_number(uint8_t *entry, const uint8_t *base, uint32_t number) {
    char digits[8];
    int count = 0;
    do {
        digits[count++] = '0' + (char)(number % 10U);
        number /= 10U;
    } while (number != 0);
    int length = 0;
    while ((length < ENTRY_NAME_LENGTH) && (base[length] != ' ')) {
        length++;
    }
    if (length > (ENTRY_NAME_LENGTH - 1 - count)) {
        length = ENTRY_NAME_LENGTH - 1 - count;
    }
    for (int i = 0; i < length; i++) {
        entry[i] = base[i];
    }
    entry[length++] = '~';
    while (count > 0) {
        entry[length++] = digits[--count];
    }
    while (length < ENTRY_NAME_LENGTH) {
        entry[length++] = ' ';
    }
}

/*
 * Turn the 8.3 name in entry into the first alias "NAME~1.EXT",
 * "NAME~2.EXT"... that no entry in directory has yet. The directory is
 * read once: the numbers in the aliases already made from the same name
 * are noted, and the lowest one not used is taken. Returns 0, -ENOSPC
 * if all are taken, or another negative error code. Lock held.
 */
static int make_unique_alias(Fat16File *directory, uint8_t *entry) {
    uint8_t base[ENTRY_NAME_LENGTH];
    for (int i = 0; i < ENTRY_NAME_LENGTH; i++) {
        base[i] = entry[i];
    }
    uint8_t used[ALIAS_NUMBERS_NOTED / 8];      // A bit for each number from 1 up: taken
    for (uint32_t i = 0; i < sizeof(used); i++) {
        used[i] = 0;
    }
    uint32_t highest = 0;       // The highest number taken

    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    char long_name[FILE_NAME_SIZE];
    uint32_t first_position;
    uint32_t saved_position = directory->file.position;
    int result;
    directory->file.position = 0;
    while ((result = next_entry(directory, raw, long_name, &first_position)) == 1) {
        // The number after the '~', if the name has one...
        int i = 0;
        while ((i < ENTRY_NAME_LENGTH) && (raw[i] != '~')) {
            i++;
        }
        uint32_t number = 0;
        for (i++; (i < ENTRY_NAME_LENGTH) && (raw[i] >= '0') && (raw[i] <= '9'); i++) {
            number = (number * 10) + (raw[i] - '0');
        }
        if ((number == 0) || (number > MAX_ALIAS_NUMBER)) {
            continue;
        }
        // ...is taken if the alias made with it is this name
        put_alias_number(entry, base, number);
        i = 0;
        while ((i < ENTRY_FULL_NAME_LENGTH) && (raw[i] == entry[i])) {
            i++;
        }
        if (i < ENTRY_FULL_NAME_LENGTH) {
            continue;
        }
        if (number <= ALIAS_NUMBERS_NOTED) {
            used[(number - 1) / 8] |= (uint8_t)(1 << ((number - 1) % 8));
        }
        if (number > highest) {
            highest = number;
        }
    }
    directory->file.position = saved_position;
    if (result < 0) {
        return result;
    }

    // The lowest number not taken, or the one after the highest
    uint32_t number = 1;
    while ((number <= ALIAS_NUMBERS_NOTED) && ((used[(number - 1) / 8] & (1 << ((number - 1) % 8))) != 0)) {
        number++;
    }
    if (number > ALIAS_NUMBERS_NOTED) {
        number = highest + 1;
    }
    if (number > MAX_ALIAS_NUMBER) {
        return -ENOSPC;
    }
    put_alias_number(entry, base, number);
    return 0;
}

/* The first sector of cluster */
static uint32_t cluster_first_sector(Fat16Volume *volume, uint16_t cluster) {
    return volume->data_start + ((uint32_t)(cluster - FIRST_CLUSTER) << (volume->cluster_shift - SECTOR_SHIFT));
}

/*
 * Fill cluster with zeros, for a directory: it ends at the first entry
 * that starts with a zero. Leaves the last sector of it in
 * volume->sector. Returns 0, or a negative error code. Lock held.
 */
static int clear_cluster(Fat16Volume *volume, uint16_t cluster) {
    for (uint32_t i = 0; i < SECTOR_SIZE; i++) {
        volume->sector[i] = 0;
    }
    uint32_t first_sector = cluster_first_sector(volume, cluster);
    int result = 0;
    for (uint32_t i = 0; (result == 0) && (i < volume->sectors_per_cluster); i++) {
        result = write_sector(volume, first_sector + i, volume->sector);
    }
    volume->sector_number = (result == 0) ? (first_sector + volume->sectors_per_cluster - 1) : NO_SECTOR;
    return result;
}

/*
 * Give directory one more cluster, after read_data has found the end of
 * its chain (current_cluster is its last cluster). The cluster is
 * filled with zeros before it is linked: a directory ends at the first
 * entry that starts with a zero, and a crash must not link one with old
 * data in it. Returns 0, -ENOSPC for the root directory, whose area has
 * a fixed size, or when the volume is full, or another negative error
 * code. Lock held.
 */
static int grow_directory(Fat16File *directory) {
    Fat16Volume *volume = directory->volume;
    if (directory->start_cluster == 0) {
        return -ENOSPC;
    }
    int cluster = allocate_cluster(volume);
    if (cluster < 0) {
        return cluster;
    }
    int result = clear_cluster(volume, (uint16_t)cluster);
    if (result == 0) {
        result = set_fat_entry(volume, directory->current_cluster, (uint16_t)cluster);
    }
    if (result == 0) {
        result = write_fat_changes(volume);
    }
    if (result < 0) {
        return result;          // The cluster stays marked as used: fsck frees it
    }
    directory->current_cluster = (uint16_t)cluster;
    directory->current_index++;
    return 0;
}

/*
 * Find count free entries in a row in directory, deleted ones or the
 * ones after the end, and put the position of the first into
 * *first_position. A full subdirectory grows; the root directory can
 * not. The position of directory is left as it was. Returns 0, -ENOSPC,
 * or another negative error code. Lock held.
 */
static int find_free_entries(Fat16File *directory, uint32_t count, uint32_t *first_position) {
    uint8_t entry[DIRECTORY_ENTRY_SIZE];
    uint32_t saved_position = directory->file.position;
    uint32_t free_count = 0;    // Free entries in a row, up to here
    int result;
    directory->file.position = 0;
    while (true) {
        result = read_data(directory, entry, DIRECTORY_ENTRY_SIZE);
        if (result < 0) {
            break;
        }
        if (result < DIRECTORY_ENTRY_SIZE) {
            // The end of the root area or the chain: the free ones so far go on in a new cluster
            result = grow_directory(directory);
            if (result < 0) {
                break;
            }
            continue;
        }
        if ((entry[0] == ENTRY_END) || (entry[0] == ENTRY_DELETED)) {
            free_count++;
            if (free_count == count) {
                *first_position = directory->file.position - (count * DIRECTORY_ENTRY_SIZE);
                result = 0;
                break;
            }
        } else {
            free_count = 0;
        }
    }
    directory->file.position = saved_position;
    return result;
}

/*
 * Fill entry (32 bytes) with part sequence (from 1) of the long name
 * name: 13 characters, then the end mark if there is room, then
 * padding. The last part has the LONG_NAME_LAST flag.
 */
static void make_long_name_part(uint8_t *entry, const char *name, int sequence, bool is_last, uint8_t checksum) {
    for (int i = 0; i < DIRECTORY_ENTRY_SIZE; i++) {
        entry[i] = 0;
    }
    entry[0] = (uint8_t)(sequence | (is_last ? LONG_NAME_LAST : 0));
    entry[ENTRY_ATTRIBUTES] = ATTRIBUTE_LONG_NAME;
    entry[LONG_NAME_CHECKSUM] = checksum;
    int length = (int)kstrlen(name);
    for (int i = 0; i < LONG_NAME_PART_LENGTH; i++) {
        int index = ((sequence - 1) * LONG_NAME_PART_LENGTH) + i;
        uint16_t character;
        if (index < length) {
            character = (uint8_t)name[index];
        } else if (index == length) {
            character = LONG_NAME_END;
        } else {
            character = LONG_NAME_PADDING;
        }
        put_little_endian16(&entry[long_name_offsets[i]], character);
    }
}

/*
 * Write the parts long name parts of name (0: none) and then the 8.3
 * entry short_entry into directory, from first_position on, where
 * find_free_entries found room. The parts go first, the last part
 * first, as they are read; within a sector all at once. Where the 8.3
 * entry went goes into *sector and *offset. Returns 0, or a negative
 * error code. Lock held.
 */
static int write_entries(Fat16File *directory, uint32_t first_position, const char *name, int parts,
                         const uint8_t *short_entry, uint32_t *sector, uint16_t *offset) {
    Fat16Volume *volume = directory->volume;
    uint32_t saved_position = directory->file.position;
    uint8_t checksum = short_name_checksum(short_entry);
    bool is_changed = false;    // volume->sector has entries that are not written yet
    uint32_t position = first_position;
    int result = 0;
    for (int sequence = parts; sequence >= 0; sequence--) {     // 0: the 8.3 entry
        result = load_entry(directory, position, &is_changed);
        if (result < 0) {
            break;
        }
        uint8_t *entry = &volume->sector[position & (SECTOR_SIZE - 1)];
        if (sequence == 0) {
            for (int i = 0; i < DIRECTORY_ENTRY_SIZE; i++) {
                entry[i] = short_entry[i];
            }
            *sector = volume->sector_number;
            *offset = position & (SECTOR_SIZE - 1);
        } else {
            make_long_name_part(entry, name, sequence, (sequence == parts), checksum);
        }
        is_changed = true;
        position += DIRECTORY_ENTRY_SIZE;
    }
    if ((result == 0) && is_changed) {
        result = write_sector(volume, volume->sector_number, volume->sector);
    }
    directory->file.position = saved_position;
    return result;
}

/*
 * Fill entry (32 bytes) as a new, empty entry with attributes, and the
 * time now as its created, changed and accessed time: or 1980-01-01 if
 * the clock is not set, an obviously wrong date rather than none. The
 * name is left to add_entry.
 */
static void make_new_entry(uint8_t *entry, uint8_t attributes) {
    for (int i = 0; i < DIRECTORY_ENTRY_SIZE; i++) {
        entry[i] = 0;           // Also cluster 0 and size 0
    }
    entry[ENTRY_ATTRIBUTES] = attributes;
    uint16_t fat_date;
    uint16_t fat_time;
    if (!get_fat_time(k_time(), &fat_date, &fat_time)) {
        fat_date = EARLIEST_DATE;
        fat_time = 0;
    }
    put_little_endian16(&entry[ENTRY_CREATED_TIME], fat_time);
    put_little_endian16(&entry[ENTRY_CREATED_DATE], fat_date);
    put_little_endian16(&entry[ENTRY_ACCESSED_DATE], fat_date);
    put_little_endian16(&entry[ENTRY_TIME], fat_time);
    put_little_endian16(&entry[ENTRY_DATE], fat_date);
}

/*
 * Add entry, made by make_new_entry, to directory as name, a valid long
 * name: a name that fits 8.3 gets one entry (with the case flags for
 * "readme.txt"), any other a long name and an alias. The caller has
 * checked that no entry has name as either name. Where the 8.3 entry
 * went goes into *sector and *offset. Returns 0, -ENOSPC, or another
 * negative error code. Lock held.
 */
static int add_entry(Fat16File *directory, const char *name, uint8_t *entry,
                     uint32_t *sector, uint16_t *offset) {
    int kind = make_short_name(name, entry);
    int parts = 0;
    if (kind != SHORT_NAME_EXACT) {
        parts = (int)((kstrlen(name) + LONG_NAME_PART_LENGTH - 1) / LONG_NAME_PART_LENGTH);
    }
    int result = 0;
    if (kind == SHORT_NAME_LOSSY) {
        result = make_unique_alias(directory, entry);
    }
    uint32_t first_position = 0;
    if (result == 0) {
        result = find_free_entries(directory, (uint32_t)parts + 1, &first_position);
    }
    if (result == 0) {
        result = write_entries(directory, first_position, name, parts, entry, sector, offset);
    }
    return result;
}

/* Create name in directory as an empty file, and open it */
static int fat16_create(File *directory, const char *name, File **result) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    if (!is_valid_long_name(name)) {
        return -EINVAL;
    }
    uint8_t entry[DIRECTORY_ENTRY_SIZE];
    make_new_entry(entry, ATTRIBUTE_ARCHIVE);
    uint32_t entry_sector = 0;
    uint16_t entry_offset = 0;
    mutex_lock(&volume->lock);
    int status = add_entry(fat_directory, name, entry, &entry_sector, &entry_offset);
    if (status == 0) {
        Fat16File *fat_file = new_file(volume, 0, 0, false, entry_sector, entry_offset);
        if (fat_file == NULL) {
            status = -ENOMEM;   // The entry is there, empty: as if it was created and closed
        } else {
            *result = &fat_file->file;
        }
    }
    mutex_unlock(&volume->lock);
    return status;
}

/*
 * Write the "." and ".." entries into the first sector of cluster, the
 * new directory's, which clear_cluster has filled with zeros. They are
 * copies of entry, the new directory's own entry, with the names and
 * clusters changed: "." is the directory itself, ".." the one it is in,
 * 0 for the root. Returns 0, or a negative error code. Lock held.
 */
static int write_dot_entries(Fat16File *parent, uint16_t cluster, const uint8_t *entry) {
    Fat16Volume *volume = parent->volume;
    uint32_t sector = cluster_first_sector(volume, cluster);
    int result = load_sector(volume, sector);
    if (result < 0) {
        return result;
    }
    uint8_t *dot = &volume->sector[0];
    uint8_t *dot_dot = &volume->sector[DIRECTORY_ENTRY_SIZE];
    for (int i = 0; i < DIRECTORY_ENTRY_SIZE; i++) {
        dot[i] = entry[i];
        dot_dot[i] = entry[i];
    }
    for (int i = 0; i < ENTRY_FULL_NAME_LENGTH; i++) {
        dot[i] = ' ';
        dot_dot[i] = ' ';
    }
    dot[0] = '.';
    dot_dot[0] = '.';
    dot_dot[1] = '.';
    put_little_endian16(&dot[ENTRY_CLUSTER], cluster);
    put_little_endian16(&dot_dot[ENTRY_CLUSTER], parent->start_cluster);
    return write_sector(volume, sector, volume->sector);
}

/*
 * Create name in directory as an empty directory. Its cluster is made
 * first, with "." and "..", and the entry pointing to it added last: a
 * crash in between leaves a cluster fsck can free, never an entry
 * pointing to a cluster that is not a directory yet.
 */
static int fat16_make_directory(File *directory, const char *name) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    if (!is_valid_long_name(name)) {
        return -EINVAL;
    }
    uint8_t entry[DIRECTORY_ENTRY_SIZE];
    make_new_entry(entry, ATTRIBUTE_DIRECTORY);
    uint32_t entry_sector = 0;
    uint16_t entry_offset = 0;
    mutex_lock(&volume->lock);
    int result = allocate_cluster(volume);
    if (result >= 0) {
        uint16_t cluster = (uint16_t)result;
        put_little_endian16(&entry[ENTRY_CLUSTER], cluster);
        result = clear_cluster(volume, cluster);
        if (result == 0) {
            result = write_dot_entries(fat_directory, cluster, entry);
        }
        if (result == 0) {
            result = write_fat_changes(volume);  // Before the entry that points to the cluster
        }
        if (result == 0) {
            result = add_entry(fat_directory, name, entry, &entry_sector, &entry_offset);
        }
        if (result < 0) {
            free_chain(volume, cluster);    // Nothing points to it yet
        }
    }
    mutex_unlock(&volume->lock);
    return (result < 0) ? result : 0;
}

/* True if name starts with "..", the second entry of every directory but the root */
static bool is_dot_dot_entry(const uint8_t *entry) {
    return (entry[0] == '.') && (entry[1] == '.') && (entry[2] == ' ');
}

/*
 * Check that the directory that starts at start_cluster is not
 * directory itself or one it is in, following ".." up to the root:
 * moved there, it would be cut off from the root. Returns 0, -EINVAL if
 * it is, or another negative error code. Lock held.
 */
static int check_not_inside(Fat16File *directory, uint16_t start_cluster) {
    Fat16Volume *volume = directory->volume;
    uint16_t cluster = directory->start_cluster;
    for (int depth = 0; depth < MAX_DIRECTORY_DEPTH; depth++) {
        if (cluster == 0) {
            return 0;           // The root
        }
        if (cluster == start_cluster) {
            return -EINVAL;
        }
        if (!is_valid_cluster(volume, cluster)) {
            return -EIO;
        }
        int result = load_sector(volume, cluster_first_sector(volume, cluster));
        if (result < 0) {
            return result;
        }
        const uint8_t *dot_dot = &volume->sector[DIRECTORY_ENTRY_SIZE];
        if (!is_dot_dot_entry(dot_dot)) {
            return -EIO;
        }
        cluster = get_little_endian16(&dot_dot[ENTRY_CLUSTER]);
    }
    return -EIO;                // Deeper than any path: the directories go in a circle
}

/* Let ".." of the directory that starts at cluster lead to parent. Returns 0, or a negative error code. Lock held */
static int set_parent(Fat16File *parent, uint16_t cluster) {
    Fat16Volume *volume = parent->volume;
    if (!is_valid_cluster(volume, cluster)) {
        return -EIO;
    }
    uint32_t sector = cluster_first_sector(volume, cluster);
    int result = load_sector(volume, sector);
    if (result < 0) {
        return result;
    }
    uint8_t *dot_dot = &volume->sector[DIRECTORY_ENTRY_SIZE];
    if (!is_dot_dot_entry(dot_dot)) {
        return -EIO;
    }
    put_little_endian16(&dot_dot[ENTRY_CLUSTER], parent->start_cluster);
    return write_sector(volume, sector, volume->sector);
}

/*
 * Give the file or directory name in directory the name new_name in
 * new_directory, which can be the same directory. Only entries change:
 * the contents stay in their clusters. The new entry is added before
 * the old one is deleted: a full disk changes nothing, and a crash in
 * between leaves the file with both names, never with none.
 */
static int fat16_rename(File *directory, const char *name, File *new_directory, const char *new_name) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16File *fat_new_directory = (Fat16File *)new_directory;
    Fat16Volume *volume = fat_directory->volume;
    if (fat_new_directory->volume != volume) {
        return -EXDEV;
    }
    if (!is_valid_long_name(new_name)) {
        return -EINVAL;
    }
    uint8_t entry[DIRECTORY_ENTRY_SIZE];
    uint8_t existing[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;
    EntryPlace existing_place;
    uint32_t entry_sector = 0;
    uint16_t entry_offset = 0;

    mutex_lock(&volume->lock);
    int result = find_entry(fat_directory, name, entry, &place);
    if (result == 0) {
        result = -ENOENT;
    }
    bool is_directory = (result == 1) && is_directory_entry(entry);
    uint16_t start_cluster = get_little_endian16(&entry[ENTRY_CLUSTER]);
    if (is_directory) {
        int error = check_not_inside(fat_new_directory, start_cluster);
        result = (error < 0) ? error : result;
    }
    if ((result == 1) && is_read_only_file(entry)) {
        result = -EACCES;
    }
    if ((result == 1) && (find_open_file(volume, place.sector, place.offset, NULL) != NULL)) {
        result = -EBUSY;        // It knows its entry by the place, which changes
    }
    if (result == 1) {
        result = find_entry(fat_new_directory, new_name, existing, &existing_place);
        if ((result == 1) && (existing_place.sector == place.sector) && (existing_place.offset == place.offset)) {
            result = 0;         // Itself: "readme" to "README"
        } else if (result == 1) {
            result = -EEXIST;
        }
    }
    if (result == 0) {
        result = add_entry(fat_new_directory, new_name, entry, &entry_sector, &entry_offset);
    }
    if ((result == 0) && is_directory && (fat_new_directory->start_cluster != fat_directory->start_cluster)) {
        result = set_parent(fat_new_directory, start_cluster);
    }
    if (result == 0) {
        result = delete_entries(fat_directory, &place);
    }
    mutex_unlock(&volume->lock);
    return result;
}

static int fat16_stat(File *directory, const char *name, DirectoryEntry *entry) {
    Fat16File *fat_directory = (Fat16File *)directory;
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;
    mutex_lock(&fat_directory->volume->lock);
    int result = find_entry(fat_directory, name, raw, &place);
    mutex_unlock(&fat_directory->volume->lock);
    if (result == 0) {
        return -ENOENT;
    }
    if (result < 0) {
        return result;
    }
    get_entry_information(raw, entry);
    return 0;
}

/*
 * Find name in directory, to change its 8.3 entry: *entry is where it
 * is in volume->sector, and *sector the sector to write afterwards.
 * Returns 0, -ENOENT, or another negative error code. Lock held.
 */
static int load_named_entry(Fat16File *directory, const char *name, uint8_t **entry, uint32_t *sector) {
    uint8_t raw[DIRECTORY_ENTRY_SIZE];
    EntryPlace place;
    int result = find_entry(directory, name, raw, &place);
    if (result == 0) {
        return -ENOENT;
    }
    if (result < 0) {
        return result;
    }
    *entry = &directory->volume->sector[place.offset];
    *sector = place.sector;
    return load_sector(directory->volume, place.sector);
}

/* Set the date of name in directory. A file open for writing gets the time now instead, when it is closed */
static int fat16_set_modified(File *directory, const char *name, uint32_t modified) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t *entry;
    uint32_t sector;
    mutex_lock(&volume->lock);
    int result = load_named_entry(fat_directory, name, &entry, &sector);
    if ((result == 0) && is_read_only_file(entry)) {
        result = -EACCES;
    }
    uint16_t fat_date;
    uint16_t fat_time;
    if ((result == 0) && !get_fat_time(modified, &fat_date, &fat_time)) {
        result = -EINVAL;
    }
    if (result == 0) {
        put_little_endian16(&entry[ENTRY_TIME], fat_time);
        put_little_endian16(&entry[ENTRY_DATE], fat_date);
        result = write_sector(volume, sector, volume->sector);
    }
    mutex_unlock(&volume->lock);
    return result;
}

/* Change the attributes in mask of name in directory. Only its entry changes, so it may be open */
static int fat16_set_attributes(File *directory, const char *name, int attributes, int mask) {
    Fat16File *fat_directory = (Fat16File *)directory;
    Fat16Volume *volume = fat_directory->volume;
    uint8_t *entry;
    uint32_t sector;
    uint8_t fat_attributes = 0;
    uint8_t fat_mask = 0;
    if ((mask & FILE_READ_ONLY) != 0) {
        fat_mask |= ATTRIBUTE_READ_ONLY;
        fat_attributes |= ((attributes & FILE_READ_ONLY) != 0) ? ATTRIBUTE_READ_ONLY : 0;
    }
    if ((mask & FILE_HIDDEN) != 0) {
        fat_mask |= ATTRIBUTE_HIDDEN;
        fat_attributes |= ((attributes & FILE_HIDDEN) != 0) ? ATTRIBUTE_HIDDEN : 0;
    }

    mutex_lock(&volume->lock);
    int result = load_named_entry(fat_directory, name, &entry, &sector);
    if ((result == 0) && is_directory_entry(entry) && ((fat_mask & ATTRIBUTE_READ_ONLY) != 0)) {
        result = -EISDIR;       // It would mean nothing: see is_read_only_file
    }
    if (result == 0) {
        entry[ENTRY_ATTRIBUTES] = (entry[ENTRY_ATTRIBUTES] & ~fat_mask) | fat_attributes;
        result = write_sector(volume, sector, volume->sector);
    }
    mutex_unlock(&volume->lock);
    return result;
}

static const FileOps fat16_file_ops = {
    .read = fat16_read,
    .write = fat16_write,
    .open_for_writing = fat16_open_for_writing,
    .truncate = fat16_truncate,
    .seek = fat16_seek,
    .read_directory = fat16_read_directory,
    .lookup = fat16_lookup,
    .create = fat16_create,
    .make_directory = fat16_make_directory,
    .unlink = fat16_unlink,
    .remove_directory = fat16_remove_directory,
    .rename = fat16_rename,
    .set_attributes = fat16_set_attributes,
    .stat = fat16_stat,
    .set_modified = fat16_set_modified,
    .close = fat16_close
};

static int fat16_root(FileSystem *file_system, File **directory) {
    Fat16Volume *volume = (Fat16Volume *)file_system;
    mutex_lock(&volume->lock);
    Fat16File *root = new_file(volume, 0, 0, true, 0, 0);
    mutex_unlock(&volume->lock);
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
    volume->open_files = NULL;
    volume->fat_sectors[0].number = 0;
    volume->fat_sectors[1].number = 0;
    volume->fat_sector = &volume->fat_sectors[0];
    volume->changed_fat_sector = NULL;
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
