# Implements sg_climate when CONFIG_SG_CLIMATE_ENS210 is selected.
set(srcs)
if(CONFIG_SG_CLIMATE_ENS210)
    list(APPEND srcs "ens210.c" "ens210_hal.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal sg_i2c_bus log freertos)
