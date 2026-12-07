# Implements sg_tds when CONFIG_SG_TDS_ADC is selected (GPIO: CONFIG_SG_PIN_TDS).
set(srcs)
if(CONFIG_SG_TDS_ADC)
    list(APPEND srcs "tds.c" "tds_hal.c")
endif()
idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES sg_hal esp_adc log freertos)
