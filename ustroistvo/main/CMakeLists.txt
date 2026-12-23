set(CHIP ${CMAKE_CURRENT_LIST_DIR}/../../chip)
set(KLUCH ${CMAKE_CURRENT_LIST_DIR}/kluch.bin)          # вашият публичен ключ: python obnovi.py kluch
if(NOT EXISTS ${KLUCH})                                 # без ключ всяко обновяване по мрежата се отказва
  set(KLUCH ${CMAKE_CURRENT_LIST_DIR}/bez_kluch/kluch.bin)
endif()
idf_component_register(
    SRCS main.c glas.c stranica.c ekran.c mrezha.c obnovi.c
         ${CHIP}/tekst/bg_tekst.c ${CHIP}/tekst/bg_udar.c ${CHIP}/src/saanotts.c ${CHIP}/src/saanotts_int8.c ${CHIP}/src/saanotts_stream.c ${CHIP}/src/fft.c
    INCLUDE_DIRS "." ${CHIP}/tekst ${CHIP}/src
    EMBED_FILES stranica.html shrift.ttf ${KLUCH}
    REQUIRES p4_audio p4_ethernet p4_wifi p4_lvgl p4_board esp_http_server esp_partition spiffs nvs_flash app_update esp_app_format mbedtls esp_timer esp_driver_i2c espressif__mdns)
set_source_files_properties(${CHIP}/tekst/bg_udar.c ${CHIP}/src/saanotts.c ${CHIP}/src/saanotts_int8.c ${CHIP}/src/saanotts_stream.c ${CHIP}/src/fft.c PROPERTIES COMPILE_OPTIONS "-O3;-Wno-error")
set_source_files_properties(${CHIP}/tekst/bg_tekst.c PROPERTIES COMPILE_OPTIONS "-O2;-Wno-error=misleading-indentation;-Wno-misleading-indentation")
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-misleading-indentation)
if(DEFINED ENV{PROBA_KODEK})   # пробна версия: регистри, готов звук, обратна връзка от кодека
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PROBA_KODEK=1)
endif()
set(D ${CMAKE_CURRENT_LIST_DIR}/../danni)
if(EXISTS ${D}/glas.bin)
  esptool_py_flash_to_partition(flash "glas_0" ${D}/glas.bin)
  esptool_py_flash_to_partition(flash "tablici_0" ${D}/tablici.bin)
endif()
