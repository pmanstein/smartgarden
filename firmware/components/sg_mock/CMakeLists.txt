# Mock drivers for a bare ESP32 without sensors/RTC. Each one implements its
# interface only when selected in menuconfig; sg_mock.c (override values) is
# always built so mqtt_ha.c needs no #ifdef.
set(srcs "sg_mock.c")
if(CONFIG_SG_CLIMATE_MOCK)
    list(APPEND srcs "mock_climate.c")
endif()
if(CONFIG_SG_RTC_MOCK)
    list(APPEND srcs "mock_rtc.c")
endif()
if(CONFIG_SG_WATER_MOCK)
    list(APPEND srcs "mock_water.c")
endif()
if(CONFIG_SG_TDS_MOCK)
    list(APPEND srcs "mock_tds.c")
endif()
idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "include"
                       REQUIRES esp_common
                       PRIV_REQUIRES sg_hal log freertos esp_hw_support)
