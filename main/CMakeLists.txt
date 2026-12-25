# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
file(GLOB DEMO "../src/*.c")
file(GLOB PICTURES "../pictures/*.jpg")
idf_component_register(
	SRCS "main.c" "hw.c" "band_hp.c" "ppa_words.c" ${DEMO}
	REQUIRES ulp esp_driver_uart
	PRIV_REQUIRES esp_app_format esp_driver_ppa esp_driver_jpeg esp_driver_dma esp_mm esp_timer fatfs nvs_flash badge-bsp tpk_display tpk_audio tpk_sdlog tpk_crashlog
	INCLUDE_DIRS "."
	EMBED_FILES ${PICTURES}
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-misleading-indentation -Wno-parentheses)
set_source_files_properties(${DEMO} PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math;-fno-finite-math-only")
# The LP core's program: a binary of its own, put into this one
ulp_add_project("ulp_band" "${CMAKE_CURRENT_LIST_DIR}/../lp/")
set_source_files_properties("band_hp.c" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/ulp_band/ulp_band.h")
