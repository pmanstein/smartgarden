#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "unity.h"
#include "tests.h"

void setUp(void) {}
void tearDown(void) {}

void app_main(void)
{
    /* Schedule tests use local time: run them in UTC unless a test changes it. */
    setenv("TZ", "UTC0", 1);
    tzset();

    UNITY_BEGIN();
    run_light_logic_tests();
    run_sensor_core_tests();
    run_tds_calc_tests();
    run_sg_time_tests();
    run_sensirion_tests();
    int failures = UNITY_END();
    exit(failures ? 1 : 0);
}
