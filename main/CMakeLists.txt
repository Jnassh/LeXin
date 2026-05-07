set(echomate_requires
    freertos
    esp_timer
    esp_system
    esp_common
    esp_event
    esp_netif
    esp_wifi
    nvs_flash
    esp_driver_gpio
    esp_driver_i2c
    esp_driver_i2s
    esp_driver_ledc
    esp_driver_cam
    esp_lcd
    esp_lcd_touch
    esp_hw_support
    espressif__esp32_p4_function_ev_board
)

if(CONFIG_ECHOMATE_ENABLE_ESP_WHO)
    list(APPEND echomate_requires espressif__human_face_detect)
endif()

if(CONFIG_ECHOMATE_ENABLE_ESP_DL)
    list(APPEND echomate_requires esp-dl)
endif()

idf_build_get_property(echomate_build_components BUILD_COMPONENTS)
if(espressif__esp-dsp IN_LIST echomate_build_components)
    idf_component_get_property(echomate_esp_dsp_lib espressif__esp-dsp COMPONENT_LIB)
    target_compile_options(${echomate_esp_dsp_lib} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-include>
        $<$<COMPILE_LANGUAGE:CXX>:cmath>
    )
endif()

if(espressif__esp-dl IN_LIST echomate_build_components)
    idf_component_get_property(echomate_esp_dl_lib espressif__esp-dl COMPONENT_LIB)
    target_include_directories(${echomate_esp_dl_lib} BEFORE PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/compat/esp_dl_mbedtls_compat"
    )
endif()

idf_component_register(
    SRCS
        "main.c"
        "tasks/camera_task.c"
        "tasks/vision_ai_task.c"
        "tasks/audio_task.c"
        "tasks/emotion_task.c"
        "tasks/dialogue_task.c"
        "tasks/ui_task.c"
        "tasks/motion_task.c"
        "tasks/network_task.c"
        "drivers/camera_port.c"
        "drivers/audio_port.c"
        "drivers/lcd_port.c"
        "drivers/touch_port.c"
        "drivers/servo_port.c"
        "drivers/imu_port.c"
        "drivers/wifi_port.c"
        "ai/vision_model.c"
        "ai/vision_input.c"
        "ai/expression_adapter.c"
        "ai/expression_adapter_esp_dl.cpp"
        "ai/face_detector_adapter.c"
        "ai/face_detector_esp_who.cpp"
        "ai/wakeword_model.c"
        "ai/emotion_engine.c"
        "ui/echomate_ui.c"
    INCLUDE_DIRS
        "."
        "tasks"
        "drivers"
        "ai"
        "ui"
    REQUIRES
        ${echomate_requires}
)

set(echomate_expression_model "${CMAKE_CURRENT_LIST_DIR}/models/expression.espdl")
if(CONFIG_ECHOMATE_ENABLE_ESP_DL AND EXISTS "${echomate_expression_model}")
    target_add_binary_data(${COMPONENT_LIB} "${echomate_expression_model}" BINARY)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        ECHOMATE_EXPRESSION_ESP_DL_MODEL_EMBEDDED=1
    )
else()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        ECHOMATE_EXPRESSION_ESP_DL_MODEL_EMBEDDED=0
    )
endif()
