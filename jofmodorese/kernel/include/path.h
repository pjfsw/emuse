#ifndef _PATH_H
#define _PATH_H

// Paths: "VOLUME:DIRECTORY/FILE" is absolute, "/DIRECTORY/FILE" starts
// at the root of the current directory's volume, anything else starts
// in the current directory. "." and ".." work as in Unix. VOLUME can also
// be an assign, a name for a directory: "BIN:edit.exe" is
// "SD0:bin/edit.exe".

#define PATH_SIZE   128         // Longest path, with the terminator: also the current directory

#endif
