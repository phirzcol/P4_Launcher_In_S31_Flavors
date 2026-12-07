idf_build_get_property(target IDF_TARGET)
set(comp_requires esp_driver_ppa esp_mm esp_timer heap)
if(target STREQUAL "esp32s31")
    list(APPEND comp_requires lx_input)
endif()
idf_component_register(
    SRCS "lx_comp.c"
    INCLUDE_DIRS "include"
    REQUIRES bsp
    PRIV_REQUIRES ${comp_requires}
)
