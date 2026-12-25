file(GLOB shore_fonts "src/fonts/shore_f*.c")
idf_component_register(
    SRCS src/model.c src/coast.c src/paint.c src/palette.c src/scene.c
         src/timeline.c src/timewheel.c src/shore_ui.c ${shore_fonts}
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS src
    REQUIRES lvgl__lvgl
    PRIV_REQUIRES heap
)
