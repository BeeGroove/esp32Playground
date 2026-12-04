idf_component_register(
    SRCS "main.c" "cube3d.c" "compass.c" "runner_game.c" "space_game.c" "app_menu.c" "cat_toy.c" "liquid_sim.c" "casio_clock.c" "draw_board.c" "display_port.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES nvs_flash esp_timer esp_driver_gpio esp_driver_i2c
)
