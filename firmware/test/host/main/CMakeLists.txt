idf_component_register(SRCS "test_main.c" "test_light_logic.c" "test_sensor_core.c"
                            "test_tds_calc.c" "test_sg_time.c" "test_wsen_hids.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES unity sg_core sg_hal)
