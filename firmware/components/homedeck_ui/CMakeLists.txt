# HomeDeck UI: every screen, shared with the PC/browser simulator (sim/). No ESP-IDF calls in here.
file(GLOB UI_SRCS "*.c" "fonts/*.c")
idf_component_register(SRCS ${UI_SRCS} INCLUDE_DIRS ".")
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format-truncation)
