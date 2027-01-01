#ifndef TEXT_FILE_H
#define TEXT_FILE_H

#include "text.h"

/*
 * Add the lines of the file at path to text. Tabs become a space,
 * characters that are not ASCII a '?', and lines that are too long are
 * divided. Lines after MAX_LINES are left out.
 *
 * Returns 0, also for a file that does not exist: a new one. Or
 * LOAD_DOES_NOT_FIT if lines were divided or left out, or a negative error
 * code (-EBUSY). After both of those, text must not be saved over the file.
 */
#define LOAD_DOES_NOT_FIT 1

int loadText(Text *text, const char *path);

/*
 * Write all lines to the file at path, a newline after each. Returns the
 * number of bytes written, or a negative error code (-ENOSPC: the disk is
 * full).
 */
int saveText(Text *text, const char *path);

#endif
