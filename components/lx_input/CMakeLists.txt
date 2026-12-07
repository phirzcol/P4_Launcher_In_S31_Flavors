idf_component_register(
    SRCS "lx_input.c" "lx_input_usb.c" "lx_pad_decode.c" "lx_input_hidpad.c" "lx_hid_parse.c" "lx_input_xinput.c" "lx_padmap.c" "lx_pad_wii.c"
    INCLUDE_DIRS "include"
    REQUIRES papp_abi
    PRIV_REQUIRES bsp esp_timer usb nvs_flash hal lx_common
)
idf_build_get_property(target IDF_TARGET)
if(target STREQUAL "esp32s31")
    target_sources(${COMPONENT_LIB} PRIVATE "lx_input_xboxone.c" "lx_input_tilt.c")
endif()
if(target STREQUAL "esp32p4")
    # IDF 5.5 P4-only host-controller workarounds
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=usb_dwc_hal_chan_decode_intr")
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=hcd_port_command")
endif()
