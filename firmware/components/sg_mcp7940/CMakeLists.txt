# Implements sg_rtc when CONFIG_SG_RTC_MCP7940 is selected.
set(srcs)
if(CONFIG_SG_RTC_MCP7940)
    list(APPEND srcs "mcp7940.c" "mcp7940_hal.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal sg_core sg_i2c_bus log freertos)
