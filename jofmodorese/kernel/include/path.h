#ifndef _PATH_H
#define _PATH_H

// Paths: "VOLUME:DIRECTORY/FILE" is absolute, "/DIRECTORY/FILE" starts
// at the root of the current directory's volume, anything else starts
// in the current directory. "." and ".." work as in Unix.

#define PATH_SIZE   128         // Longest path, with the terminator: also the current directory

#endif
