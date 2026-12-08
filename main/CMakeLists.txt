set(SRCS
    "main.c"
    "protocol_router.c"
    "gui_manager.c"
    "app_controller/app_controller.c"
    "app_controller/app_tunnel.c"
)

if(CONFIG_DEVICE_STAGE)
    list(APPEND SRCS
        "stage_state.c"
        "app_controller/app_device_stage.c"
       
    )
elseif(CONFIG_DEVICE_MOBILE)
    list(APPEND SRCS 
        "mobile_state.c" 
        "app_controller/app_device_mobile.c"
    )
endif()

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "." "app_controller/include"
    PRIV_INCLUDE_DIRS "app_controller"
)