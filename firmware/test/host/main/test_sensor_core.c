/* sensor_core against fake drivers: the same interfaces the real and mock drivers implement. */
#include <math.h>
#include "unity.h"
#include "sensor_core.h"
#include "tds_calc.h"
#include "tests.h"

static struct {
    esp_err_t init_err, read_err;
    float t, h;
    int reads;
} s_clim;
static struct {
    esp_err_t init_err, read_err;
    uint16_t mm;
} s_water;
static struct {
    esp_err_t init_err, read_err;
    float volts;
} s_tds;

static esp_err_t clim_init(void) { return s_clim.init_err; }
static esp_err_t clim_read(float *t, float *h)
{
    s_clim.reads++;
    if (s_clim.read_err != ESP_OK) return s_clim.read_err;
    *t = s_clim.t;
    *h = s_clim.h;
    return ESP_OK;
}
static esp_err_t water_init(void) { return s_water.init_err; }
static esp_err_t water_read(uint16_t *mm)
{
    if (s_water.read_err != ESP_OK) return s_water.read_err;
    *mm = s_water.mm;
    return ESP_OK;
}
static esp_err_t tds_init(void) { return s_tds.init_err; }
static esp_err_t tds_read(float *v)
{
    if (s_tds.read_err != ESP_OK) return s_tds.read_err;
    *v = s_tds.volts;
    return ESP_OK;
}

static const sg_climate_sensor_t k_clim = {"fake climate", clim_init, clim_read};
static const sg_water_sensor_t k_water = {"fake water", water_init, water_read};
static const sg_tds_probe_t k_tds = {"fake tds", tds_init, tds_read};

static sg_sensor_set_t fakes(void)
{
    s_clim = (typeof(s_clim)){.init_err = ESP_OK, .read_err = ESP_OK, .t = 21.5f, .h = 55.0f};
    s_water = (typeof(s_water)){.init_err = ESP_OK, .read_err = ESP_OK, .mm = 42};
    s_tds = (typeof(s_tds)){.init_err = ESP_OK, .read_err = ESP_OK, .volts = 1.0f};
    return (sg_sensor_set_t){&k_clim, &k_water, &k_tds};
}

static void test_measure_all_sensors(void)
{
    sg_sensor_set_t s = fakes();
    sensor_core_init(&s);
    sensor_values_t v = {0};
    sensor_core_measure(&s, &v, 1.0f);
    TEST_ASSERT_TRUE(v.th_valid);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, v.temperature);
    TEST_ASSERT_EQUAL_FLOAT(55.0f, v.humidity);
    TEST_ASSERT_TRUE(v.water_valid);
    TEST_ASSERT_EQUAL_UINT16(42, v.water_mm);
    TEST_ASSERT_TRUE(v.tds_valid);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, v.tds_volts);
    /* compensated with the air temperature */
    TEST_ASSERT_EQUAL_FLOAT(tds_from_voltage(1.0f, 21.5f, 1.0f), v.tds_ppm);
    TEST_ASSERT_EQUAL_FLOAT(v.tds_ppm / 500.0f, v.ec_ms);
}

static void test_failed_init_removes_driver(void)
{
    sg_sensor_set_t s = fakes();
    s_clim.init_err = ESP_ERR_NOT_FOUND;
    s_tds.init_err = ESP_FAIL;
    sensor_core_init(&s);
    TEST_ASSERT_NULL(s.climate);
    TEST_ASSERT_NOT_NULL(s.water);
    TEST_ASSERT_NULL(s.tds);
    sensor_values_t v = {0};
    sensor_core_measure(&s, &v, 1.0f);
    TEST_ASSERT_EQUAL_INT(0, s_clim.reads);
    TEST_ASSERT_FALSE(v.th_valid);
    TEST_ASSERT_FALSE(v.tds_valid);
    TEST_ASSERT_TRUE(v.water_valid);
}

static void test_read_error_keeps_last_value_but_clears_valid(void)
{
    sg_sensor_set_t s = fakes();
    sensor_values_t v = {0};
    sensor_core_measure(&s, &v, 1.0f);
    s_clim.read_err = ESP_ERR_INVALID_CRC;
    s_water.read_err = ESP_FAIL;
    s_tds.read_err = ESP_ERR_TIMEOUT;
    s_clim.t = 99.0f;
    sensor_core_measure(&s, &v, 1.0f);
    TEST_ASSERT_FALSE(v.th_valid);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, v.temperature);
    TEST_ASSERT_FALSE(v.water_valid);
    TEST_ASSERT_EQUAL_UINT16(42, v.water_mm);
    TEST_ASSERT_FALSE(v.tds_valid);
}

static void test_tds_without_climate_uses_25_degrees(void)
{
    sg_sensor_set_t s = fakes();
    s_clim.read_err = ESP_FAIL;
    sensor_values_t v = {0};
    sensor_core_measure(&s, &v, 1.2f);
    TEST_ASSERT_FALSE(v.th_valid);
    TEST_ASSERT_EQUAL_FLOAT(25.0f, sensor_core_water_temp(&v));
    TEST_ASSERT_EQUAL_FLOAT(tds_from_voltage(1.0f, 25.0f, 1.2f), v.tds_ppm);
}

static void test_tds_calibration_factor(void)
{
    float f = 0;
    float raw = tds_from_voltage(1.0f, 25.0f, 1.0f);   /* ~367 ppm */
    TEST_ASSERT_EQUAL(ESP_OK, sensor_core_tds_factor(1.0f, 25.0f, 400, &f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 400.0f / raw, f);
    /* probe not in the solution */
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_RESPONSE, sensor_core_tds_factor(0.01f, 25.0f, 400, &f));
    /* factor outside 0.5..2 */
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, sensor_core_tds_factor(1.0f, 25.0f, 1000, &f));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, sensor_core_tds_factor(1.0f, 25.0f, 100, &f));
}

void run_sensor_core_tests(void)
{
    RUN_TEST(test_measure_all_sensors);
    RUN_TEST(test_failed_init_removes_driver);
    RUN_TEST(test_read_error_keeps_last_value_but_clears_valid);
    RUN_TEST(test_tds_without_climate_uses_25_degrees);
    RUN_TEST(test_tds_calibration_factor);
}
