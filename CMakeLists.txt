# Componente "main": une todos los módulos del proyecto
idf_component_register(
    SRCS                                   # Archivos .c que se compilan
        "main.c"
        "board/board_display.c"
        "board/lv_mem_psram.c"             # Memoria de LVGL en la PSRAM
        "settings/settings.c"
        "settings/ui_settings.c"
        "wifi/wifi_manager.c"
        "wifi/ui_wifi.c"
        "ui/ui.c"
        "ui/ui_apps.c"                     # Pantalla de aplicaciones
        "ui/home_clock.c"                  # Reloj del inicio (analogico / digital)
        "storage/storage.c"                # Partición "datos"
        "clock/clock.c"                    # Hora por internet
        "apps/notes/notes_store.c"         # Bloc de notas
        "apps/notes/ui_notes.c"
        "apps/calendar/calendar_sync.c"    # Calendario
        "apps/calendar/ui_calendar.c"
        "apps/sleep/sleep_store.c"         # Registro de sueño
        "apps/sleep/ui_sleep.c"
        "apps/eload/eload.c"               # Carga electrónica: control
        "apps/eload/ui_eload.c"            # Carga electrónica: pantalla
        "fonts/arial_16.c"                 # Arial (Liberation Sans) en 4 tamaños
        "fonts/arial_20.c"
        "fonts/arial_24.c"
        "fonts/arial_48.c"
        "fonts/times_16.c"                 # Times New Roman (Liberation Serif) en 4 tamaños
        "fonts/times_20.c"
        "fonts/times_24.c"
        "fonts/times_48.c"
        "fonts/icono_nota_32.c"            # Iconos de hoja y calendario
        "fonts/reloj_128.c"                # Fuentes Inter del reloj
        "fonts/reloj_48.c"
        "fonts/reloj_ico_24.c"             # Iconos del reloj (corazón, huella, hueso, gato, perro)
        "fonts/reloj_ico_40.c"
        "fonts/eload_56.c"                 # Números de la carga electrónica
        "fonts/eload_40.c"
        "fonts/reloj_txt_14.c"
        "fonts/reloj_txt_30.c"
    INCLUDE_DIRS                           # Carpetas donde se buscan los .h
        "."
        "board"
        "settings"
        "wifi"
        "ui"
        "fonts"
        "storage"
        "clock"
        "apps/notes"
        "apps/calendar"
        "apps/sleep"
        "apps/eload")

# lv_mem_psram.c solo lo usa LVGL (no main), así que hay que obligar al enlazador a incluirlo
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u lv_malloc_core")

# LVGL genera advertencias de formato en ESP-IDF: se silencian solo para LVGL
idf_build_get_property(build_components BUILD_COMPONENTS)
if("lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl COMPONENT_LIB)
elseif("lvgl__lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
endif()

if(lvgl_lib)
    target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
endif()
