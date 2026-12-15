#include "jni_bridge.hpp"

#include "psp_frontend.hpp"

#include <SDL3/SDL.h>

#if defined(__ANDROID__)
#include <android/log.h>
#include <jni.h>
#endif

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

namespace geb::bridge {

namespace {

std::mutex g_mutex;
std::condition_variable g_cv;
bool g_ready = false;
Paths g_paths;
Config g_cfg;
bool g_overlay_open = false;
mhf::psp::Frontend *g_frontend = nullptr;

std::mutex g_pad_mutex;
SDL_Joystick *g_pad = nullptr;

// Matches SDL_GamepadButton order (south..dpad_right)
constexpr int kButtons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
constexpr int kAxes = SDL_GAMEPAD_AXIS_RIGHTY + 1;

SDL_Joystick *ensure_virtual_pad() {
    if (g_pad != nullptr) return g_pad;
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) return nullptr;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = kAxes;
    desc.nbuttons = kButtons;
    desc.button_mask = (1u << kButtons) - 1u;
    desc.axis_mask = (1u << kAxes) - 1u;
    desc.name = "Gods Eater Touch Pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (id == 0) return nullptr;
    g_pad = SDL_OpenJoystick(id);
    return g_pad;
}

Sint16 to_axis(float v) {
    v = std::clamp(v, -1.0f, 1.0f);
    return static_cast<Sint16>(v * 32767.0f);
}

void push_config_locked() {
    if (!g_frontend) return;
    const bool wide = (g_cfg.aspect_mode != 0);
    const int fps = g_cfg.fps_limit <= 0 ? 120 : std::clamp(g_cfg.fps_limit, 30, 180);
    g_frontend->set_external_config(g_cfg.render_scale, fps, wide, g_cfg.texture_filter, g_cfg.smaa,
                                    g_cfg.master_volume, g_cfg.muted);
    g_frontend->set_external_pause(g_overlay_open);
}

} // namespace

Paths wait_for_paths() {
    std::unique_lock lock(g_mutex);
    g_cv.wait_for(lock, std::chrono::seconds(5), [] { return g_ready; });
    return g_paths;
}

Config current_config() {
    std::lock_guard lock(g_mutex);
    return g_cfg;
}

void register_frontend(mhf::psp::Frontend *fe) {
    std::lock_guard lock(g_mutex);
    g_frontend = fe;
    push_config_locked();
}

void apply_current_config_to_frontend() {
    std::lock_guard lock(g_mutex);
    push_config_locked();
}

} // namespace geb::bridge

#if defined(__ANDROID__)

namespace {
std::string jstr(JNIEnv *env, jstring s) {
    if (!s) return {};
    const char *c = env->GetStringUTFChars(s, nullptr);
    if (!c) return {};
    std::string out(c);
    env->ReleaseStringUTFChars(s, c);
    return out;
}
} // namespace

extern "C" {

JNIEXPORT void JNICALL Java_com_godseaterburst_port_NativeEngine_nativeInitBridge(
    JNIEnv *env, jclass, jstring projectDir, jstring internalDir, jstring customIsoPath) {
    {
        std::lock_guard lock(geb::bridge::g_mutex);
        geb::bridge::g_paths.project_dir = jstr(env, projectDir);
        geb::bridge::g_paths.internal_dir = jstr(env, internalDir);
        geb::bridge::g_paths.iso_path = jstr(env, customIsoPath);
        geb::bridge::g_ready = true;
    }
    geb::bridge::g_cv.notify_all();
    __android_log_print(ANDROID_LOG_INFO, "GEB", "nativeInitBridge: project=%s iso=%s",
                        geb::bridge::g_paths.project_dir.c_str(), geb::bridge::g_paths.iso_path.c_str());
}

JNIEXPORT void JNICALL Java_com_godseaterburst_port_NativeEngine_nativeApplyConfig(
    JNIEnv *, jclass, jint renderScale, jint aspectMode, jint fpsLimit, jboolean /*vsync*/, jboolean /*frameSkip*/,
    jint /*anisotropy*/, jint textureFilter, jboolean smaa, jint masterVolume, jboolean muted, jint /*audioLatency*/,
    jboolean /*hapticTouch*/, jboolean /*gamepadRumble*/, jint consoleLanguage, jboolean /*showFpsHud*/,
    jboolean /*verboseLog*/) {
    std::lock_guard lock(geb::bridge::g_mutex);
    geb::bridge::g_cfg.render_scale = std::clamp<int>(renderScale, 1, 6);
    geb::bridge::g_cfg.aspect_mode = aspectMode;
    geb::bridge::g_cfg.fps_limit = fpsLimit;
    geb::bridge::g_cfg.texture_filter = textureFilter;
    geb::bridge::g_cfg.smaa = (smaa == JNI_TRUE);
    geb::bridge::g_cfg.master_volume = std::clamp<int>(masterVolume, 0, 100);
    geb::bridge::g_cfg.muted = (muted == JNI_TRUE);
    geb::bridge::g_cfg.console_language = consoleLanguage;
    geb::bridge::push_config_locked();
}

JNIEXPORT void JNICALL Java_com_godseaterburst_port_NativeEngine_nativeSetOverlayOpen(JNIEnv *, jclass,
                                                                                      jboolean open) {
    std::lock_guard lock(geb::bridge::g_mutex);
    geb::bridge::g_overlay_open = (open == JNI_TRUE);
    if (geb::bridge::g_frontend) {
        geb::bridge::g_frontend->set_external_pause(geb::bridge::g_overlay_open);
    }
}

// buttonsMask bits:
//  0=CROSS(south), 1=CIRCLE(east), 2=SQUARE(west), 3=TRIANGLE(north),
//  4=SELECT(back), 5=START(start), 6=L(left_shoulder), 7=R(right_shoulder),
//  8=DPAD_UP, 9=DPAD_DOWN, 10=DPAD_LEFT, 11=DPAD_RIGHT
JNIEXPORT void JNICALL Java_com_godseaterburst_port_NativeEngine_nativeSetTouchState(
    JNIEnv *, jclass, jint mask, jfloat lx, jfloat ly, jfloat rx, jfloat ry) {
    std::lock_guard lock(geb::bridge::g_pad_mutex);
    SDL_Joystick *j = geb::bridge::ensure_virtual_pad();
    if (!j) return;
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_SOUTH, (mask >> 0) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_EAST, (mask >> 1) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_WEST, (mask >> 2) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_NORTH, (mask >> 3) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_BACK, (mask >> 4) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_START, (mask >> 5) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, (mask >> 6) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, (mask >> 7) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_UP, (mask >> 8) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_DOWN, (mask >> 9) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_LEFT, (mask >> 10) & 1);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, (mask >> 11) & 1);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, geb::bridge::to_axis(lx));
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTY, geb::bridge::to_axis(ly));
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHTX, geb::bridge::to_axis(rx));
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHTY, geb::bridge::to_axis(ry));
}

JNIEXPORT jfloatArray JNICALL Java_com_godseaterburst_port_NativeEngine_nativeGetTelemetry(JNIEnv *env, jclass) {
    float fps = 0.0f, ms = 0.0f, speed = 0.0f;
    {
        std::lock_guard lock(geb::bridge::g_mutex);
        if (geb::bridge::g_frontend) {
            geb::bridge::g_frontend->get_telemetry(fps, ms, speed);
        }
    }
    jfloat vals[4] = {fps, ms, 0.0f, speed};
    jfloatArray arr = env->NewFloatArray(4);
    if (arr) env->SetFloatArrayRegion(arr, 0, 4, vals);
    return arr;
}

JNIEXPORT jstring JNICALL Java_com_godseaterburst_port_NativeEngine_nativeReadLogTail(JNIEnv *env, jclass,
                                                                                      jint maxLines) {
    std::string log_path;
    {
        std::lock_guard lock(geb::bridge::g_mutex);
        log_path = geb::bridge::g_paths.project_dir + "/geb.log";
    }
    std::ifstream in(log_path);
    if (!in) return env->NewStringUTF("No log written yet.");
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(std::move(line));
    const std::size_t keep = static_cast<std::size_t>(std::max<int>(1, maxLines));
    const std::size_t start = lines.size() > keep ? lines.size() - keep : 0;
    std::ostringstream oss;
    for (std::size_t i = start; i < lines.size(); ++i) {
        if (i > start) oss << '\n';
        oss << lines[i];
    }
    return env->NewStringUTF(oss.str().c_str());
}

JNIEXPORT void JNICALL Java_com_godseaterburst_port_NativeEngine_nativeClearLogs(JNIEnv *, jclass) {
    std::string log_path;
    {
        std::lock_guard lock(geb::bridge::g_mutex);
        log_path = geb::bridge::g_paths.project_dir + "/geb.log";
    }
    std::ofstream out(log_path, std::ios::trunc);
}

} // extern "C"

#endif
