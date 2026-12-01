/*
 * Holds the list of 57 C-related words players type. Provides the word count
 * and lookup by index.
 */

#include "words.h"

static const char *const WORDS[] = {
    "accept",   "bind",      "break",    "calloc",   "char",     "connect",
    "const",    "continue",  "default",  "double",   "enum",     "extern",
    "fclose",   "fgets",     "float",    "fopen",    "fork",     "fprintf",
    "free",     "include",   "inline",   "listen",   "malloc",   "memcpy",
    "memset",   "mutex",     "perror",   "pointer",  "printf",   "pthread",
    "realloc",  "recv",      "register", "restrict", "return",   "scanf",
    "send",     "signed",    "sizeof",   "size_t",   "snprintf", "socket",
    "static",   "stderr",    "stdio",    "strcmp",   "strlen",   "strncpy",
    "struct",   "switch",    "typedef",  "uint32_t", "union",    "unsigned",
    "void",     "volatile",  "while",
};

size_t words_count(void)
{
    return sizeof WORDS / sizeof WORDS[0];
}

const char *words_get(size_t index)
{
    return WORDS[index];
}
