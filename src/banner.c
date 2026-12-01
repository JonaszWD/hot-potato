/*
 * Draws words as large letters made of '#'. Supports lowercase letters, digits
 * and '_', up to 12 characters.
 */

#include "banner.h"

#include <string.h>

#define GLYPH_WIDTH 5

static const char CHARACTERS[] = "abcdefghijklmnopqrstuvwxyz0123456789_";

/* One glyph per character above, five rows of five columns each. */
static const char *const GLYPHS[][BANNER_ROWS] = {
    {" ### ", "#   #", "#####", "#   #", "#   #"}, /* a */
    {"#### ", "#   #", "#### ", "#   #", "#### "}, /* b */
    {" ####", "#    ", "#    ", "#    ", " ####"}, /* c */
    {"#### ", "#   #", "#   #", "#   #", "#### "}, /* d */
    {"#####", "#    ", "#### ", "#    ", "#####"}, /* e */
    {"#####", "#    ", "#### ", "#    ", "#    "}, /* f */
    {" ####", "#    ", "#  ##", "#   #", " ####"}, /* g */
    {"#   #", "#   #", "#####", "#   #", "#   #"}, /* h */
    {"#####", "  #  ", "  #  ", "  #  ", "#####"}, /* i */
    {"#####", "   # ", "   # ", "#  # ", " ##  "}, /* j */
    {"#   #", "#  # ", "###  ", "#  # ", "#   #"}, /* k */
    {"#    ", "#    ", "#    ", "#    ", "#####"}, /* l */
    {"#   #", "## ##", "# # #", "#   #", "#   #"}, /* m */
    {"#   #", "##  #", "# # #", "#  ##", "#   #"}, /* n */
    {" ### ", "#   #", "#   #", "#   #", " ### "}, /* o */
    {"#### ", "#   #", "#### ", "#    ", "#    "}, /* p */
    {" ### ", "#   #", "# # #", "#  # ", " ## #"}, /* q */
    {"#### ", "#   #", "#### ", "#  # ", "#   #"}, /* r */
    {" ####", "#    ", " ### ", "    #", "#### "}, /* s */
    {"#####", "  #  ", "  #  ", "  #  ", "  #  "}, /* t */
    {"#   #", "#   #", "#   #", "#   #", " ### "}, /* u */
    {"#   #", "#   #", "#   #", " # # ", "  #  "}, /* v */
    {"#   #", "#   #", "# # #", "## ##", "#   #"}, /* w */
    {"#   #", " # # ", "  #  ", " # # ", "#   #"}, /* x */
    {"#   #", " # # ", "  #  ", "  #  ", "  #  "}, /* y */
    {"#####", "   # ", "  #  ", " #   ", "#####"}, /* z */
    {" ### ", "#  ##", "# # #", "##  #", " ### "}, /* 0 */
    {"  #  ", " ##  ", "  #  ", "  #  ", " ### "}, /* 1 */
    {" ### ", "#   #", "  ## ", " #   ", "#####"}, /* 2 */
    {"#### ", "    #", " ### ", "    #", "#### "}, /* 3 */
    {"#  # ", "#  # ", "#####", "   # ", "   # "}, /* 4 */
    {"#####", "#    ", "#### ", "    #", "#### "}, /* 5 */
    {" ### ", "#    ", "#### ", "#   #", " ### "}, /* 6 */
    {"#####", "    #", "   # ", "  #  ", "  #  "}, /* 7 */
    {" ### ", "#   #", " ### ", "#   #", " ### "}, /* 8 */
    {" ### ", "#   #", " ####", "    #", " ### "}, /* 9 */
    {"     ", "     ", "     ", "     ", "#####"}, /* _ */
};

size_t banner_render(const char *word, char *out, size_t size)
{
    size_t letters = strlen(word);
    /* Per row: 4 spaces of indent, the letters with gaps, "\r\n". */
    size_t needed = BANNER_ROWS * (4 + letters * (GLYPH_WIDTH + 1) + 2);

    if (size > 0)
        out[0] = '\0';
    if (letters == 0 || letters > BANNER_MAX_LETTERS || needed + 1 > size)
        return 0;
    for (size_t i = 0; i < letters; i++)
        if (strchr(CHARACTERS, word[i]) == NULL)
            return 0;

    char *p = out;
    for (int row = 0; row < BANNER_ROWS; row++) {
        memcpy(p, "    ", 4);
        p += 4;
        for (size_t i = 0; i < letters; i++) {
            size_t glyph = (size_t)(strchr(CHARACTERS, word[i]) - CHARACTERS);
            memcpy(p, GLYPHS[glyph][row], GLYPH_WIDTH);
            p += GLYPH_WIDTH;
            *p++ = ' ';
        }
        *p++ = '\r';
        *p++ = '\n';
    }
    *p = '\0';
    return (size_t)(p - out);
}
