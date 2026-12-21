#ifndef EIDOLON_TEST_COMMON_H
#define EIDOLON_TEST_COMMON_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int eid_test_failures = 0;

#define TEST_ASSERT(expr)                                                          \
    do {                                                                           \
        if (!(expr)) {                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);        \
            eid_test_failures += 1;                                                \
        }                                                                          \
    } while (0)

#define TEST_ASSERT_NEAR(a, b, eps)                                                \
    do {                                                                           \
        double _a = (double)(a);                                                   \
        double _b = (double)(b);                                                   \
        double _e = (double)(eps);                                                 \
        if (fabs(_a - _b) > _e) {                                                  \
            fprintf(                                                               \
                stderr,                                                            \
                "FAIL %s:%d: |%s (%.8f) - %s (%.8f)| > %.8f\n",                    \
                __FILE__,                                                          \
                __LINE__,                                                          \
                #a, _a, #b, _b, _e                                                 \
            );                                                                     \
            eid_test_failures += 1;                                                \
        }                                                                          \
    } while (0)

#define TEST_RETURN()                                                              \
    do {                                                                           \
        if (eid_test_failures == 0) {                                              \
            printf("PASS: %s\n", __FILE__);                                        \
            return 0;                                                              \
        }                                                                          \
        fprintf(stderr, "%d failure(s) in %s\n", eid_test_failures, __FILE__);     \
        return 1;                                                                  \
    } while (0)

#endif /* EIDOLON_TEST_COMMON_H */
