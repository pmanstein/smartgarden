# Hardware independent logic. Builds for esp32 and for the linux target
# (host unit tests in firmware/test/host).
idf_component_register(SRCS "light_logic.c" "sensor_core.c" "tds_calc.c" "sg_time.c" "wsen_hids_calc.c"
                       INCLUDE_DIRS "include"
                       REQUIRES sg_hal
                       PRIV_REQUIRES log)
