#ifndef STDBOOL_H
#define STDBOOL_H

#if !defined(__cplusplus) && !(defined(__STDC_VERSION__) && __STDC_VERSION__ > 201710L)
#define true 1
#define false 0

typedef unsigned char bool;
#endif

#define __bool_true_false_are_defined 1

#endif