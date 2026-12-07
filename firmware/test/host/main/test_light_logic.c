#include <stdlib.h>
#include <time.h>
#include "unity.h"
#include "light_logic.h"
#include "sg_time.h"
#include "tests.h"

/* 2026-06-01 hh:mm UTC (+ days) */
static time_t at(int day, int hh, int mm)
{
    struct tm tm = {.tm_year = 126, .tm_mon = 5, .tm_mday = 1 + day, .tm_hour = hh, .tm_min = mm};
    return sg_timegm(&tm);
}

static light_cfg_t cfg_default(void)
{
    /* settings.c defaults: 80 %, on, schedule 06:00-22:00 */
    return (light_cfg_t){
        .light_on = true, .brightness = 80, .schedule_enabled = true,
        .on_minute = 6 * 60, .off_minute = 22 * 60, .pause_until = 0,
    };
}

static light_out_t eval(light_logic_t *l, light_cfg_t *c, time_t now)
{
    light_out_t o;
    light_logic_eval(l, c, now, true, &o);
    return o;
}

static void test_schedule_window_same_day(void)
{
    light_cfg_t c = cfg_default();
    TEST_ASSERT_FALSE(light_logic_schedule_wants_on(&c, 5 * 60 + 59));
    TEST_ASSERT_TRUE(light_logic_schedule_wants_on(&c, 6 * 60));
    TEST_ASSERT_TRUE(light_logic_schedule_wants_on(&c, 21 * 60 + 59));
    TEST_ASSERT_FALSE(light_logic_schedule_wants_on(&c, 22 * 60));
}

static void test_schedule_window_across_midnight(void)
{
    light_cfg_t c = cfg_default();
    c.on_minute = 22 * 60;
    c.off_minute = 6 * 60;
    TEST_ASSERT_TRUE(light_logic_schedule_wants_on(&c, 23 * 60));
    TEST_ASSERT_TRUE(light_logic_schedule_wants_on(&c, 0));
    TEST_ASSERT_TRUE(light_logic_schedule_wants_on(&c, 5 * 60 + 59));
    TEST_ASSERT_FALSE(light_logic_schedule_wants_on(&c, 6 * 60));
    TEST_ASSERT_FALSE(light_logic_schedule_wants_on(&c, 12 * 60));
}

static void test_schedule_inactive_without_clock_or_window(void)
{
    light_cfg_t c = cfg_default();
    TEST_ASSERT_TRUE(light_logic_schedule_active(&c, true));
    TEST_ASSERT_FALSE(light_logic_schedule_active(&c, false));
    c.off_minute = c.on_minute;
    TEST_ASSERT_FALSE(light_logic_schedule_active(&c, true));
    c = cfg_default();
    c.schedule_enabled = false;
    TEST_ASSERT_FALSE(light_logic_schedule_active(&c, true));
}

static void test_eval_follows_schedule(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    c.light_on = false;   /* ignored while the schedule is active */
    light_out_t o = eval(&l, &c, at(0, 12, 0));
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_EQUAL_UINT8(80, o.pct);
    TEST_ASSERT_EQUAL_INT(0, o.pause_min);
    o = eval(&l, &c, at(0, 23, 0));
    TEST_ASSERT_FALSE(o.on);
    TEST_ASSERT_EQUAL_UINT8(0, o.pct);
}

static void test_eval_without_valid_clock_uses_last_command(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    light_out_t o;
    c.light_on = false;
    light_logic_eval(&l, &c, at(0, 12, 0), false, &o);
    TEST_ASSERT_FALSE(o.on);
    c.light_on = true;
    light_logic_eval(&l, &c, at(0, 23, 0), false, &o);
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_EQUAL_UINT8(80, o.pct);
}

static void test_manual_override_lasts_until_next_edge(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    eval(&l, &c, at(0, 12, 0));

    light_logic_manual(&l, &c, false, -1, true);
    light_out_t o = eval(&l, &c, at(0, 12, 1));
    TEST_ASSERT_FALSE(o.on);
    o = eval(&l, &c, at(0, 21, 59));
    TEST_ASSERT_FALSE(o.on);
    TEST_ASSERT_FALSE(o.override_cleared);

    /* 22:00 schedule edge clears the override (schedule says off anyway) */
    o = eval(&l, &c, at(0, 22, 0));
    TEST_ASSERT_FALSE(o.on);
    TEST_ASSERT_TRUE(o.override_cleared);

    /* manual on at night lasts until 06:00 ... */
    light_logic_manual(&l, &c, true, -1, true);
    o = eval(&l, &c, at(1, 3, 0));
    TEST_ASSERT_TRUE(o.on);
    /* ... where the schedule takes over again (on) and turns off at 22:00 */
    o = eval(&l, &c, at(1, 6, 0));
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_TRUE(o.override_cleared);
    o = eval(&l, &c, at(1, 22, 0));
    TEST_ASSERT_FALSE(o.on);
    TEST_ASSERT_FALSE(o.override_cleared);
}

static void test_manual_without_schedule_sets_stored_state(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    c.schedule_enabled = false;
    light_logic_manual(&l, &c, false, -1, true);
    TEST_ASSERT_EQUAL(LIGHT_OVR_NONE, l.override);
    TEST_ASSERT_FALSE(c.light_on);
    TEST_ASSERT_FALSE(eval(&l, &c, at(0, 12, 0)).on);
    light_logic_manual(&l, &c, true, 40, true);
    light_out_t o = eval(&l, &c, at(0, 12, 0));
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_EQUAL_UINT8(40, o.pct);
}

static void test_manual_brightness_rules(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    c.schedule_enabled = false;
    light_logic_manual(&l, &c, true, 150, true);
    TEST_ASSERT_EQUAL_UINT8(100, c.brightness);
    light_logic_manual(&l, &c, true, -1, true);
    TEST_ASSERT_EQUAL_UINT8(100, c.brightness);
    TEST_ASSERT_TRUE(c.light_on);
    /* brightness 0 means off and keeps the stored brightness */
    light_logic_manual(&l, &c, true, 0, true);
    TEST_ASSERT_FALSE(c.light_on);
    TEST_ASSERT_EQUAL_UINT8(100, c.brightness);
    TEST_ASSERT_EQUAL_UINT8(1, light_logic_clamp_brightness(-5));
    TEST_ASSERT_EQUAL_UINT8(55, light_logic_clamp_brightness(55));
}

static void test_pause_counts_down_and_expires(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    time_t t0 = at(0, 12, 0);
    c.pause_until = t0 + 30 * 60;

    light_out_t o = eval(&l, &c, t0);
    TEST_ASSERT_FALSE(o.on);
    TEST_ASSERT_EQUAL_UINT8(0, o.pct);
    TEST_ASSERT_EQUAL_INT(30, o.pause_min);

    o = eval(&l, &c, t0 + 29 * 60 - 1);   /* 61 s left: rounded up */
    TEST_ASSERT_EQUAL_INT(2, o.pause_min);
    o = eval(&l, &c, t0 + 30 * 60 - 1);
    TEST_ASSERT_EQUAL_INT(1, o.pause_min);
    TEST_ASSERT_FALSE(o.pause_expired);

    o = eval(&l, &c, t0 + 30 * 60);
    TEST_ASSERT_TRUE(o.pause_expired);
    TEST_ASSERT_EQUAL_INT64(0, c.pause_until);
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_EQUAL_INT(0, o.pause_min);
}

static void test_pause_beats_manual_override_and_manual_on_ends_it(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    time_t t0 = at(0, 23, 0);
    eval(&l, &c, t0);
    light_logic_manual(&l, &c, true, -1, true);   /* override on at night */
    c.pause_until = t0 + 600;
    TEST_ASSERT_FALSE(eval(&l, &c, t0 + 1).on);
    light_logic_manual(&l, &c, true, -1, true);
    TEST_ASSERT_EQUAL_INT64(0, c.pause_until);
    TEST_ASSERT_TRUE(eval(&l, &c, t0 + 2).on);
}

static void test_pause_clamp(void)
{
    TEST_ASSERT_EQUAL_INT(0, light_logic_clamp_pause(-3));
    TEST_ASSERT_EQUAL_INT(90, light_logic_clamp_pause(90));
    TEST_ASSERT_EQUAL_INT(1440, light_logic_clamp_pause(5000));
}

static void test_schedule_change_drops_override(void)
{
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    eval(&l, &c, at(0, 12, 0));
    light_logic_manual(&l, &c, false, -1, true);
    TEST_ASSERT_FALSE(eval(&l, &c, at(0, 12, 1)).on);
    c.off_minute = 23 * 60;           /* new off time, schedule still says on */
    light_logic_schedule_changed(&l);
    light_out_t o = eval(&l, &c, at(0, 12, 2));
    TEST_ASSERT_TRUE(o.on);
    TEST_ASSERT_TRUE(o.override_cleared);
}

static void test_schedule_uses_local_time(void)
{
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    light_logic_t l = LIGHT_LOGIC_INIT;
    light_cfg_t c = cfg_default();
    /* 2026-06-01 04:00 UTC = 06:00 CEST */
    TEST_ASSERT_FALSE(eval(&l, &c, at(0, 3, 59)).on);
    TEST_ASSERT_TRUE(eval(&l, &c, at(0, 4, 0)).on);
    /* 2026-12-01 05:00 UTC = 06:00 CET */
    struct tm w = {.tm_year = 126, .tm_mon = 11, .tm_mday = 1, .tm_hour = 4, .tm_min = 59};
    TEST_ASSERT_FALSE(eval(&l, &c, sg_timegm(&w)).on);
    w.tm_hour = 5;
    w.tm_min = 0;
    TEST_ASSERT_TRUE(eval(&l, &c, sg_timegm(&w)).on);
    setenv("TZ", "UTC0", 1);
    tzset();
}

static void test_parse_time(void)
{
    TEST_ASSERT_EQUAL_INT(390, light_parse_time("06:30"));
    TEST_ASSERT_EQUAL_INT(390, light_parse_time("06:30:15"));
    TEST_ASSERT_EQUAL_INT(425, light_parse_time("7:5"));
    TEST_ASSERT_EQUAL_INT(425, light_parse_time("2026-01-01T07:05:00"));
    TEST_ASSERT_EQUAL_INT(0, light_parse_time("00:00"));
    TEST_ASSERT_EQUAL_INT(1439, light_parse_time("23:59"));
    TEST_ASSERT_EQUAL_INT(-1, light_parse_time("24:00"));
    TEST_ASSERT_EQUAL_INT(-1, light_parse_time("12:60"));
    TEST_ASSERT_EQUAL_INT(-1, light_parse_time("noon"));
    TEST_ASSERT_EQUAL_INT(-1, light_parse_time("12"));
    TEST_ASSERT_EQUAL_INT(-1, light_parse_time(NULL));
}

void run_light_logic_tests(void)
{
    RUN_TEST(test_schedule_window_same_day);
    RUN_TEST(test_schedule_window_across_midnight);
    RUN_TEST(test_schedule_inactive_without_clock_or_window);
    RUN_TEST(test_eval_follows_schedule);
    RUN_TEST(test_eval_without_valid_clock_uses_last_command);
    RUN_TEST(test_manual_override_lasts_until_next_edge);
    RUN_TEST(test_manual_without_schedule_sets_stored_state);
    RUN_TEST(test_manual_brightness_rules);
    RUN_TEST(test_pause_counts_down_and_expires);
    RUN_TEST(test_pause_beats_manual_override_and_manual_on_ends_it);
    RUN_TEST(test_pause_clamp);
    RUN_TEST(test_schedule_change_drops_override);
    RUN_TEST(test_schedule_uses_local_time);
    RUN_TEST(test_parse_time);
}
