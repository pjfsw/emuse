#include "build_date.h"

// The compiler puts in the time it compiles this file. CMakeLists.txt makes
// it the last one, and compiles it again when any other file has changed
const char build_date[] = __DATE__ " " __TIME__;
