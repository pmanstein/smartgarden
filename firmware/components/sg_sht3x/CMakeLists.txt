# Implements sg_climate when CONFIG_SG_CLIMATE_SHT3X is selected.
set(srcs)
if(CONFIG_SG_CLIMATE_SHT3X)
    list(APPEND srcs "sht3x.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal sg_core sg_i2c_bus log freertos)
