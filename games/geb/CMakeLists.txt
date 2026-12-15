# Gods Eater Burst (PSP, ULUS10563) native static recompilation module.

set(GEB_GENERATED_DIR "${PROJECT_SOURCE_DIR}/generated/geb" CACHE PATH "Folder with mhf_recomp output for Gods Eater Burst")

file(GLOB geb_generated_sources CONFIGURE_DEPENDS "${GEB_GENERATED_DIR}/*.cpp")
if(NOT geb_generated_sources)
    message(FATAL_ERROR "No generated C++ files found in ${GEB_GENERATED_DIR}")
endif()

add_library(geb_generated STATIC ${geb_generated_sources})
target_include_directories(geb_generated PRIVATE "${GEB_GENERATED_DIR}")
target_link_libraries(geb_generated PRIVATE mhf_psp_runtime)
if(MSVC)
    target_compile_options(geb_generated PRIVATE /w /bigobj /O1)
else()
    target_compile_options(geb_generated PRIVATE -w -O1)
endif()

mhf_add_game_program(godseaterburst
    host/main.cpp
    host/geb_hle.cpp
    host/jni_bridge.cpp
)
target_include_directories(godseaterburst PRIVATE "${GEB_GENERATED_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/host")
target_link_libraries(godseaterburst PRIVATE
    geb_generated
    mhf_psp_runtime
    mhf_psp_tools
    mhf_core
    mhf_prx
)
if(TARGET mhf_psp_frontend)
    target_link_libraries(godseaterburst PRIVATE mhf_psp_frontend)
endif()
mhf_psp_copy_fonts(godseaterburst)
mhf_target_warnings(godseaterburst)
