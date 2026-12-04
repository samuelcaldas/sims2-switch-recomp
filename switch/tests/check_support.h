/* Minimal host test support for switch/app checks: counts failures, prints a summary line.
 * Every check program ends with `return check_finish("<name>")`; the Python driver requires
 * the text "<name> checks passed" in stdout. */
#ifndef SWITCH_TESTS_CHECK_SUPPORT_H
#define SWITCH_TESTS_CHECK_SUPPORT_H

#include <stdio.h>

static int check_failures;
static int check_total;

#define CHECK(condition) \
    do { \
        ++check_total; \
        if (!(condition)) { \
            ++check_failures; \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        } \
    } while (0)

#define CHECK_EQ(actual, expected) \
    do { \
        long long actual_value = (long long)(actual); \
        long long expected_value = (long long)(expected); \
        ++check_total; \
        if (actual_value != expected_value) { \
            ++check_failures; \
            printf("FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #actual, \
                   actual_value, expected_value); \
        } \
    } while (0)

#define CHECK_NEAR(actual, expected, tolerance) \
    do { \
        double actual_value = (double)(actual); \
        double expected_value = (double)(expected); \
        double difference = actual_value - expected_value; \
        ++check_total; \
        if (difference > (tolerance) || difference < -(tolerance)) { \
            ++check_failures; \
            printf("FAIL %s:%d: %s == %g, expected %g\n", __FILE__, __LINE__, #actual, \
                   actual_value, expected_value); \
        } \
    } while (0)

static int check_finish(const char *name)
{
    if (check_failures != 0) {
        printf("%s: %d of %d assertions failed\n", name, check_failures, check_total);
        return 1;
    }
    printf("%s checks passed (%d assertions)\n", name, check_total);
    return 0;
}

#endif
