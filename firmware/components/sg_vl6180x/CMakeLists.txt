# Implements sg_water when CONFIG_SG_WATER_VL6180X is selected.
set(srcs)
if(CONFIG_SG_WATER_VL6180X)
    list(APPEND srcs "vl6180x.c" "vl6180x_hal.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal sg_i2c_bus log freertos)
