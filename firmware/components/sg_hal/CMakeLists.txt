# Hardware interfaces only. Each interface is implemented by exactly one driver
# component, chosen in menuconfig → Smart Garden → Hardware drivers
# (main/Kconfig.projbuild).
idf_component_register(INCLUDE_DIRS "include"
                       REQUIRES esp_common)
