#include "unity.h"
#include "sensirion.h"
#include "tests.h"

static void test_crc8_datasheet_example(void)
{
    const uint8_t d[2] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_HEX8(0x92, sensirion_crc8(d, 2));
}

static void test_sht3x_decode(void)
{
    uint8_t b[6] = {0x66, 0x66, 0, 0x80, 0x00, 0};
    b[2] = sensirion_crc8(&b[0], 2);
    b[5] = sensirion_crc8(&b[3], 2);
    float t, h;
    TEST_ASSERT_TRUE(sht3x_decode(b, &t, &h));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, t);     /* -45 + 175 * 0.4 */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, h);
    b[5] ^= 1;
    TEST_ASSERT_FALSE(sht3x_decode(b, &t, &h));
}

void run_sensirion_tests(void)
{
    RUN_TEST(test_crc8_datasheet_example);
    RUN_TEST(test_sht3x_decode);
}
