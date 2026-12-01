/*
 * Provides small test macros such as CHECK and RUN. Removes the need for an
 * outside test library.
 */
#ifndef HOTPOTATO_TEST_H
#define HOTPOTATO_TEST_H

#include <stdio.h>
#include <string.h>

static int test_failures = 0;

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__,           \
                   #condition);                                               \
            test_failures++;                                                  \
        }                                                                     \
    } while (0)

#define CHECK_STR(actual, expected)                                           \
    do {                                                                      \
        if (strcmp((actual), (expected)) != 0) {                              \
            printf("%s:%d: expected \"%s\", got \"%s\"\n", __FILE__,          \
                   __LINE__, (expected), (actual));                           \
            test_failures++;                                                  \
        }                                                                     \
    } while (0)

#define RUN(test)                                                             \
    do {                                                                      \
        int before = test_failures;                                           \
        test();                                                               \
        printf("%s %s\n", test_failures == before ? "ok  " : "FAIL", #test);  \
    } while (0)

#define TEST_RESULT() (test_failures == 0 ? 0 : 1)

#endif
