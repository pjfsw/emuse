#ifndef _TEXT_STYLE_H
#define _TEXT_STYLE_H

/*
 * Codes that change how the text after them looks on the console, both
 * in a serial terminal and on the graphics card. They are strings, to be
 * put next to others:
 *
 *   printf(TEXT_BLUE "%s" TEXT_NORMAL "\n", name);
 *
 * Go back to TEXT_NORMAL before the end of the line. And keep them out of
 * strings that are padded, as in "%-20s": they count as characters there.
 *
 * Do not let the color alone tell something: a card can have fewer colors.
 */
#define TEXT_NORMAL     "\x1b[0m"

#define TEXT_BOLD       "\x1b[1m"       // On the graphics card: the brighter variant of the color
#define TEXT_INVERSE    "\x1b[7m"

#define TEXT_BLACK      "\x1b[30m"
#define TEXT_RED        "\x1b[31m"
#define TEXT_GREEN      "\x1b[32m"
#define TEXT_YELLOW     "\x1b[33m"      // Brown on the graphics card, yellow when bold
#define TEXT_BLUE       "\x1b[34m"
#define TEXT_MAGENTA    "\x1b[35m"
#define TEXT_CYAN       "\x1b[36m"
#define TEXT_WHITE      "\x1b[37m"      // Light gray, white when bold

#endif
