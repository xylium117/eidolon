#include "eidolon/core/rng.h"
#include "test_common.h"

int main(void) {
    /* 1. Determinism */
    eid_rng_t a, b;
    eid_rng_seed(&a, 42ULL, 1ULL);
    eid_rng_seed(&b, 42ULL, 1ULL);
    for (int i = 0; i < 1000; ++i) {
        TEST_ASSERT(eid_rng_next_u32(&a) == eid_rng_next_u32(&b));
    }

    /* 2. Stream independence */
    eid_rng_streams_t s;
    eid_rng_streams_init(&s, 99ULL);
    TEST_ASSERT(eid_rng_next_u32(&s.world) != eid_rng_next_u32(&s.mutation));

    /* 3. Uniform [0, 1) bounds and mean */
    eid_rng_seed(&a, 123ULL, 7ULL);
    double sum = 0.0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        float u = eid_rng_float01(&a);
        TEST_ASSERT(u >= 0.0f && u < 1.0f);
        sum += (double)u;
    }
    TEST_ASSERT_NEAR(sum / (double)n, 0.5, 0.015);

    /* 4. Bounded integer range */
    for (int i = 0; i < 2000; ++i) {
        uint32_t v = eid_rng_bounded_u32(&a, 17U);
        TEST_ASSERT(v < 17U);
    }

    /* 5. Gaussian distribution mean and stddev */
    eid_rng_seed(&a, 777ULL, 2ULL);
    double gsum = 0.0;
    double gsq = 0.0;
    for (int i = 0; i < n; ++i) {
        double x = (double)eid_rng_gaussian(&a, 2.5f, 1.5f);
        gsum += x;
        gsq += x * x;
    }
    double mean = gsum / (double)n;
    double var = gsq / (double)n - mean * mean;
    TEST_ASSERT_NEAR(mean, 2.5, 0.06);
    TEST_ASSERT_NEAR(sqrt(var), 1.5, 0.06);

    TEST_RETURN();
}
