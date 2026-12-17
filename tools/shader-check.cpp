// Headless GLES shader compile checker for the Android vendor EGL (no window, pbuffer/surfaceless).
// Usage: shader-check [-I dir]... file.{vert,frag}...   (expands #include "x", drops GL_ARB_shading_language_include)
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
namespace fs = std::filesystem;

static std::vector<fs::path> incs;
static std::string slurp(const fs::path& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }

static std::string expand(const fs::path& file, int depth = 0) {
    std::istringstream in(slurp(file)); std::string line, out;
    while (std::getline(in, line)) {
        if (line.find("GL_ARB_shading_language_include") != std::string::npos) continue;
        auto p = line.find("#include");
        if (p != std::string::npos && depth < 8) {
            auto a = line.find('"', p), b = line.find('"', a + 1);
            std::string name = line.substr(a + 1, b - a - 1);
            fs::path found; for (auto d : [&] { auto v = incs; v.insert(v.begin(), file.parent_path()); return v; }()) if (fs::exists(d / name)) { found = d / name; break; }
            if (found.empty()) { std::cerr << "include not found: " << name << "\n"; continue; }
            out += expand(found, depth + 1) + "\n"; continue;
        }
        out += line + "\n";
    }
    return out;
}

int main(int argc, char** argv) {
    std::vector<fs::path> files;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "-I" && i + 1 < argc) incs.push_back(argv[++i]); else files.push_back(a); }
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(d, nullptr, nullptr)) { std::cerr << "eglInitialize failed 0x" << std::hex << eglGetError() << "\n"; return 2; }
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
    EGLConfig cfg; EGLint n = 0; eglChooseConfig(d, ca, &cfg, 1, &n);
    const EGLint pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, cfg, pa);
    const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(d, s, s, c)) { std::cerr << "makeCurrent failed 0x" << std::hex << eglGetError() << "\n"; return 2; }
    std::cout << "GL_RENDERER: " << glGetString(GL_RENDERER) << "\nGL_VERSION: " << glGetString(GL_VERSION) << "\n";
    int bad = 0;
    for (auto& f : files) {
        auto ext = f.extension().string();
        GLenum t = ext == ".vert" ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER;
        if (ext != ".vert" && ext != ".frag") continue;
        std::string src = expand(f); const char* sp = src.c_str();
        GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &sp, nullptr); glCompileShader(sh);
        GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        char log[4096] = {}; glGetShaderInfoLog(sh, sizeof(log) - 1, nullptr, log);
        std::cout << (ok ? "OK   " : "FAIL ") << f.string() << "\n";
        if (!ok) { bad++; std::cout << log << "\n"; }
    }
    return bad ? 1 : 0;
}
