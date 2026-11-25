idf_component_register(
    SRCS "pcm1808.c"
    INCLUDE_DIRS "include"
    REQUIRES driver
    PRIV_REQUIRES common
)