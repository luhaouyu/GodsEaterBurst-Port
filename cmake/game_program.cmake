# mhf_add_game_program(<target> <sources>...): a game's program, the one the launcher starts.
#
# On Windows and Linux it is an executable. On Android it is the shared library lib<output name>.so that the app's
# SDL activity loads in its game process and starts through SDL_main (platforms/android/sdl_main.c), which calls the
# program's own main(). The library carries SDL's Java side itself: SDL's JNI_OnLoad registers every function SDL's
# Java classes call, so keeping JNI_OnLoad brings in the rest. The touch controls are one more SDL gamepad
# (platforms/android/touch_pad.cpp).
function(mhf_add_game_program target)
    if(ANDROID)
        add_library(${target} SHARED ${ARGN} ${PROJECT_SOURCE_DIR}/platforms/android/sdl_main.c)
        target_link_libraries(${target} PRIVATE SDL3::SDL3-static android log)
        target_link_options(${target} PRIVATE -Wl,--undefined=JNI_OnLoad -Wl,-z,max-page-size=16384 -Wl,-Bsymbolic
                                              -Wl,--no-undefined)
    else()
        add_executable(${target} ${ARGN})
    endif()
endfunction()
