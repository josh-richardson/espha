idf_component_register(
    SRCS
        "main.cpp"
        "launcher.cpp"
        "status_bar.cpp"
        "wifi_app.cpp"
    INCLUDE_DIRS "."
)

spiffs_create_partition_image(storage ../spiffs FLASH_IN_PROJECT)