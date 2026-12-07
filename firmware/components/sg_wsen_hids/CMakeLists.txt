# Implements sg_climate when CONFIG_SG_CLIMATE_WSEN_HIDS is selected.
set(srcs)
if(CONFIG_SG_CLIMATE_WSEN_HIDS)
    list(APPEND srcs "wsen_hids.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal sg_core sg_i2c_bus log freertos)
