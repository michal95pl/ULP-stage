idf_component_register(
    SRCS "analog_led.c"
    INCLUDE_DIRS "include"
    REQUIRES driver 
    PRIV_REQUIRES common
)