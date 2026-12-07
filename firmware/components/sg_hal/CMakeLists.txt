# Hardware interfaces only. Each interface is implemented by exactly one driver
# component, chosen in menuconfig (Kconfig.projbuild of this component).
idf_component_register(INCLUDE_DIRS "include"
                       REQUIRES esp_common)
