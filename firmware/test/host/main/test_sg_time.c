#include "unity.h"
#include "sg_time.h"
#include "tests.h"

static void test_timegm_known_values(void)
{
    struct tm epoch = {.tm_year = 70, .tm_mon = 0, .tm_mday = 1};
    TEST_ASSERT_EQUAL_INT64(0, (int64_t)sg_timegm(&epoch));
    struct tm leap = {.tm_year = 124, .tm_mon = 1, .tm_mday = 29, .tm_hour = 12, .tm_min = 34, .tm_sec = 56};
    TEST_ASSERT_EQUAL_INT64(1709210096LL, (int64_t)sg_timegm(&leap));
}

static void test_timegm_matches_gmtime(void)
{
    /* 2000 .. 2099 (the range of the MCP7940 year register), odd step */
    for (int64_t t = 946684800LL; t < 4102444800LL; t += 86400LL * 13 + 3607) {
        time_t tt = (time_t)t;
        struct tm tm;
        gmtime_r(&tt, &tm);
        TEST_ASSERT_EQUAL_INT64(t, (int64_t)sg_timegm(&tm));
    }
}

static void test_bcd(void)
{
    TEST_ASSERT_EQUAL_UINT8(59, sg_bcd2bin(0x59));
    TEST_ASSERT_EQUAL_UINT8(0x59, sg_bin2bcd(59));
    for (int i = 0; i < 100; i++) TEST_ASSERT_EQUAL_UINT8(i, sg_bcd2bin(sg_bin2bcd(i)));
}

void run_sg_time_tests(void)
{
    RUN_TEST(test_timegm_known_values);
    RUN_TEST(test_timegm_matches_gmtime);
    RUN_TEST(test_bcd);
}
