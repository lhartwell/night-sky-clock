idf_component_register(
  SRCS "app.cpp" "worker.cpp" "web.cpp" "fetch.cpp" "wifi.cpp" "settings.cpp" "board.cpp"
       "core/ui.cpp" "core/draw.cpp" "core/theme.cpp" "core/rules.cpp" "core/timetext.cpp" "core/qr.cpp" "core/sounds.cpp"
       "core/astro.cpp" "core/iss.cpp" "core/events.cpp" "core/geo.cpp" "core/launch.cpp" "core/SGP4.cpp"
  INCLUDE_DIRS "." "core"
  EMBED_TXTFILES "web/settings.css" "web/settings.js" "web/manual.html" "web/credits.html"
  REQUIRES esp_lcd esp_driver_spi esp_driver_i2c esp_driver_i2s esp_driver_ledc esp_driver_gpio esp_adc
           nvs_flash esp_wifi esp_netif esp_event esp_http_client esp_http_server mbedtls esp-tls json
           esp_timer lwip esp_psram)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wall -Wextra -Wno-missing-field-initializers
                       -Wno-format-truncation -Wno-unused-parameter)
set_source_files_properties("core/SGP4.cpp" PROPERTIES COMPILE_OPTIONS "-w")  # not ours

# idf.py -DQEMU_TEST=1 -DROUNDS=350 build makes a version that tests itself in the emulator
if(QEMU_TEST)
  target_sources(${COMPONENT_LIB} PRIVATE "selftest.cpp")
  target_compile_definitions(${COMPONENT_LIB} PRIVATE QEMU_TEST ROUNDS=${ROUNDS})
  target_link_libraries(${COMPONENT_LIB} PRIVATE idf::esp_eth)
endif()
