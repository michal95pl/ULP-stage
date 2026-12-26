set(SRCS
    "main.c"
    "protocol_router.c"
    "gui_manager.c"
    "app_controller/app_controller.c"
    "app_controller/app_tunnel.c"
    "led/led_color.c"
    "led/led_effects_digital.c"
)

if(CONFIG_DEVICE_STAGE)
    list(APPEND SRCS
        "stage_state.c"
        "app_controller/app_device_stage.c"
        "led/led_stage_task.c"
        "audio_dsp.c"
        "led/led_effects_analog.c"
    )
    list(APPEND REQUIRES
        "esp-dsp"
    )
elseif(CONFIG_DEVICE_MOBILE)
    list(APPEND SRCS 
        "mobile_state.c" 
        "app_controller/app_device_mobile.c"
        "led/led_mobile_task.c"
        "led/led_effects_display.c"
        "led/mobile_binds.c"
    )
endif()

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "." "app_controller/include" "led/include"
    PRIV_INCLUDE_DIRS "app_controller" "led"
)