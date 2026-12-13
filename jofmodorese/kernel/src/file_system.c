#include "file_system.h"
#include "errors.h"
#include "fs/fat16.h"

#define MAX_VOLUMES         MAX_BLOCK_DEVICES
#define VOLUME_NAME_SIZE    8

// A kind of file system: mount returns -EINVAL if the device does not hold one
typedef struct {
    const char *name;
    int (*mount)(BlockDevice *device, FileSystem **file_system);
} FileSystemType;

static const FileSystemType file_system_types[] = {
    { "fat16", fat16_mount }
};

#define FILE_SYSTEM_TYPE_COUNT (sizeof(file_system_types) / sizeof(file_system_types[0]))

// A mounted file system and the name it is found by
typedef struct {
    char name[VOLUME_NAME_SIZE];
    FileSystem *file_system;
} Volume;

static Volume volumes[MAX_VOLUMES];
static int volume_count;

static char to_upper(char c) {
    return ((c >= 'a') && (c <= 'z')) ? (c - 'a' + 'A') : c;
}

/* True if the first length characters of text are name, ignoring case */
static bool name_matches(const char *name, const char *text, size_t length) {
    for (size_t i = 0; i < length; i++) {
        if ((name[i] == '\0') || (to_upper(name[i]) != to_upper(text[i]))) {
            return false;
        }
    }
    return (name[length] == '\0');
}

/* The volume called name (length characters, not terminated), or NULL */
static Volume *find_volume(const char *name, size_t length) {
    for (int i = 0; i < volume_count; i++) {
        if (name_matches(volumes[i].name, name, length)) {
            return &volumes[i];
        }
    }
    return NULL;
}

int file_system_mount_all(void) {
    for (int index = 0; index < MAX_BLOCK_DEVICES; index++) {
        BlockDevice *device = block_device_get(index);
        if (device == NULL) {
            break;              // Devices are numbered from 0 without gaps
        }
        for (size_t type = 0; type < FILE_SYSTEM_TYPE_COUNT; type++) {
            FileSystem *file_system;
            if (file_system_types[type].mount(device, &file_system) == 0) {
                Volume *volume = &volumes[volume_count++];
                volume->name[0] = 'S';
                volume->name[1] = 'D';
                volume->name[2] = '0' + index;
                volume->name[3] = '\0';
                volume->file_system = file_system;
                break;
            }
        }
    }
    return volume_count;
}

int file_open(const char *path, File **file) {
    const char *colon = path;
    while ((*colon != '\0') && (*colon != ':')) {
        colon++;
    }
    if (*colon == '\0') {
        return -EINVAL;         // TODO: relative paths, once tasks have a current directory
    }
    Volume *volume = find_volume(path, colon - path);
    if (volume == NULL) {
        return -ENOENT;
    }

    File *current;
    int result = volume->file_system->ops->root(volume->file_system, &current);
    if (result < 0) {
        return result;
    }

    // Walk the rest one name at a time, each looked up in the directory before it
    // TODO: "." and "..", by normalising the path first
    const char *rest = colon + 1;
    while (true) {
        while (*rest == '/') {
            rest++;             // Also skips doubled and trailing slashes
        }
        if (*rest == '\0') {
            break;
        }
        size_t length = 0;
        while ((rest[length] != '\0') && (rest[length] != '/')) {
            length++;
        }
        if (length >= FILE_NAME_SIZE) {
            current->ops->close(current);
            return -ENAMETOOLONG;
        }
        char name[FILE_NAME_SIZE];
        for (size_t i = 0; i < length; i++) {
            name[i] = rest[i];
        }
        name[length] = '\0';
        rest += length;

        File *next;
        if (current->is_directory) {
            result = current->ops->lookup(current, name, &next);
        } else {
            result = -ENOTDIR;  // "FILE.TXT/MORE"
        }
        current->ops->close(current);   // Done with the parent either way
        if (result < 0) {
            return result;
        }
        current = next;
    }
    *file = current;
    return 0;
}
