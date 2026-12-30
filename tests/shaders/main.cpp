// Every shader program of the 3D viewer compiles and links, those only used in rain and at night too: a mistake in
// one of them is otherwise only a warning in the log. Needs a display and OpenGL 3.3; without, exit code 77 (skipped).
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gfx.hpp"

namespace {
constexpr int kSkipped = 77;
bool starting = true;

void onLog(int level, const char* text, va_list args) {
    if (level < LOG_WARNING) return;
    std::vfprintf(stderr, text, args);
    std::fputc('\n', stderr);
    // raylib gives up, or runs on and crashes, when it cannot open a window
    if (starting && (level == LOG_FATAL || std::strstr(text, "Failed to initialize"))) {
        std::puts("no display: skipped");
        std::fflush(stdout);
        std::_Exit(kSkipped);
    }
    if (level == LOG_FATAL) std::exit(1);
}
}  // namespace

int main() {
    SetTraceLogCallback(onLog);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(64, 64, "shaders");
    if (!IsWindowReady()) {
        std::puts("no display: skipped");
        return kSkipped;
    }
    starting = false;
    const int bad = gfx::Renderer::checkShaders();
    CloseWindow();
    if (bad) std::fprintf(stderr, "%d shader programs failed\n", bad);
    return bad ? 1 : 0;
}
