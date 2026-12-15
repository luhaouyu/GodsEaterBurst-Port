#pragma once

#include <string>

namespace mhf::psp {
class Frontend;
}

namespace geb::bridge {

struct Config {
    int render_scale = 2;    // 1..4x PSP resolution
    int aspect_mode = 1;     // 0=16:9 PSP Native, 1=Widescreen Fill
    int fps_limit = 30;      // 30 (native smooth), 60, 90, 120
    int texture_filter = 0;  // 0=Auto, 1=Linear, 2=Nearest
    bool smaa = false;
    int master_volume = 100;
    bool muted = false;
    int console_language = 1;
};

struct Paths {
    std::string project_dir;
    std::string internal_dir;
    std::string iso_path;
};

Paths wait_for_paths();
Config current_config();
void register_frontend(mhf::psp::Frontend *fe);
void apply_current_config_to_frontend();

} // namespace geb::bridge
