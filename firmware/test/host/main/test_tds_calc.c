#include "unity.h"
#include "tds_calc.h"
#include "tests.h"

static void test_tds_reference_points(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tds_from_voltage(0.0f, 25.0f, 1.0f));
    /* 1 V at 25 °C: (133.42 - 255.86 + 857.39) µS/cm * 0.5 */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 367.475f, tds_from_voltage(1.0f, 25.0f, 1.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2 * 367.475f, tds_from_voltage(1.0f, 25.0f, 2.0f));
}

static void test_tds_temperature_compensation(void)
{
    /* +10 °C: the probe voltage is divided by 1.2 before the curve */
    TEST_ASSERT_FLOAT_WITHIN(0.01f, tds_from_voltage(1.0f / 1.2f, 25.0f, 1.0f),
                             tds_from_voltage(1.0f, 35.0f, 1.0f));
    TEST_ASSERT_TRUE(tds_from_voltage(1.0f, 15.0f, 1.0f) > tds_from_voltage(1.0f, 25.0f, 1.0f));
}

static void test_tds_never_negative(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tds_from_voltage(-0.5f, 25.0f, 1.0f));
}

void run_tds_calc_tests(void)
{
    RUN_TEST(test_tds_reference_points);
    RUN_TEST(test_tds_temperature_compensation);
    RUN_TEST(test_tds_never_negative);
}
