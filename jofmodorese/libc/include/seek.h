#ifndef _SEEK_H
#define _SEEK_H

// Where lseek and fseek count from. C has these in stdio.h, POSIX also in
// unistd.h: both include this file
#define SEEK_SET    0           // The start of the file
#define SEEK_CUR    1           // The position now
#define SEEK_END    2           // The end of the file

#endif
