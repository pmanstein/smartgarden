#include "unity.h"
#include "wsen_hids_calc.h"
#include "tests.h"

static void frame(uint8_t b[6], uint16_t st, uint16_t srh)
{
    b[0] = st >> 8; b[1] = st & 0xFF; b[2] = wsen_hids_crc8(&b[0], 2);
    b[3] = srh >> 8; b[4] = srh & 0xFF; b[5] = wsen_hids_crc8(&b[3], 2);
}

static void test_crc8_manual_example(void)
{
    const uint8_t d[2] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_HEX8(0x92, wsen_hids_crc8(d, 2));
}

static void test_decode(void)
{
    uint8_t b[6];
    float t, h;
    frame(b, 0x6666, 0x8000);
    TEST_ASSERT_TRUE(wsen_hids_decode(b, &t, &h));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, t);    /* -45 + 175 * 0.4 */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 56.5f, h);    /* -6 + 125 * 0.5 */
}

static void test_decode_clamps_humidity(void)
{
    uint8_t b[6];
    float t, h;
    frame(b, 0x6666, 0x0000);    /* -6 %RH */
    TEST_ASSERT_TRUE(wsen_hids_decode(b, &t, &h));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, h);
    frame(b, 0x6666, 0xFFFF);    /* 119 %RH */
    TEST_ASSERT_TRUE(wsen_hids_decode(b, &t, &h));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, h);
}

static void test_decode_rejects_crc_error(void)
{
    uint8_t b[6];
    float t, h;
    frame(b, 0x6666, 0x8000);
    b[2] ^= 1;
    TEST_ASSERT_FALSE(wsen_hids_decode(b, &t, &h));
    frame(b, 0x6666, 0x8000);
    b[5] ^= 0x80;
    TEST_ASSERT_FALSE(wsen_hids_decode(b, &t, &h));
}

void run_wsen_hids_tests(void)
{
    RUN_TEST(test_crc8_manual_example);
    RUN_TEST(test_decode);
    RUN_TEST(test_decode_clamps_humidity);
    RUN_TEST(test_decode_rejects_crc_error);
}
