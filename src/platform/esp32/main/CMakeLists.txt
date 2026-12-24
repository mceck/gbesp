idf_component_register(
    SRCS "../../../main.c" "render.c" "input.c" "audio.c" "storage.c"
    INCLUDE_DIRS "../../.."
    LDFRAGMENTS "linker.lf"
    REQUIRES esp_driver_gpio esp_driver_spi esp_lcd esp_adc esp_driver_i2s esp_partition
)

# La ROM resta in flash, mappata in memoria: simboli _binary_rom_start/_end
target_add_binary_data(${COMPONENT_LIB} "${ROM}" BINARY RENAME_TO rom)
