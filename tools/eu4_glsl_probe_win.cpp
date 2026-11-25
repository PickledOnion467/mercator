#include <windows.h>
#include <GL/gl.h>
#include <array>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

constexpr GLenum vertex_shader = 0x8B31;
constexpr GLenum fragment_shader = 0x8B30;
constexpr GLenum compile_status = 0x8B81;
constexpr GLenum link_status = 0x8B82;

template<class Function>
Function gl_proc(char const* name) {
    auto address = wglGetProcAddress(name);
    if (!address) throw std::runtime_error(std::string("OpenGL function unavailable: ") + name);
    return reinterpret_cast<Function>(address);
}

GLuint compile(GLenum stage, std::string const& text) {
    auto create = gl_proc<GLuint(APIENTRY*)(GLenum)>("glCreateShader");
    auto set_source = gl_proc<void(APIENTRY*)(GLuint, GLsizei, char const* const*, GLint const*)>("glShaderSource");
    auto run = gl_proc<void(APIENTRY*)(GLuint)>("glCompileShader");
    auto read = gl_proc<void(APIENTRY*)(GLuint, GLenum, GLint*)>("glGetShaderiv");
    auto log = gl_proc<void(APIENTRY*)(GLuint, GLsizei, GLsizei*, char*)>("glGetShaderInfoLog");
    const auto shader = create(stage);
    const auto source = text.c_str();
    set_source(shader, 1, &source, nullptr);
    run(shader);
    GLint status{};
    read(shader, compile_status, &status);
    if (!status) {
        std::array<char, 16384> message{};
        log(shader, GLsizei(message.size()), nullptr, message.data());
        throw std::runtime_error(message.data());
    }
    return shader;
}

int main(int argc, char** argv) {
    HWND window = CreateWindowExW(0, L"STATIC", L"Local OpenGL shader compile probe",
        WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 32, 32, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 2;
    auto dc = GetDC(window);
    PIXELFORMATDESCRIPTOR pixels{};
    pixels.nSize = sizeof(pixels);
    pixels.nVersion = 1;
    pixels.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pixels.iPixelType = PFD_TYPE_RGBA;
    pixels.cColorBits = 32;
    pixels.cDepthBits = 24;
    const int format = ChoosePixelFormat(dc, &pixels);
    if (!format || !SetPixelFormat(dc, format, &pixels)) return 3;
    auto context = wglCreateContext(dc);
    if (!context || !wglMakeCurrent(dc, context)) return 4;

    try {
        const auto create_context = gl_proc<HGLRC(APIENTRY*)(HDC, HGLRC, int const*)>("wglCreateContextAttribsARB");
        constexpr int major_version = 0x2091, minor_version = 0x2092, profile_mask = 0x9126, core_profile = 1;
        constexpr int version[] = {major_version, 4, minor_version, 3, profile_mask, core_profile, 0};
        const auto core = create_context(dc, nullptr, version);
        if (!core || !wglMakeCurrent(dc, core))
            throw std::runtime_error("Cannot create an OpenGL 4.3 core context");
        wglDeleteContext(context);
        context = core;
        std::cout << "Renderer " << glGetString(GL_RENDERER) << ", OpenGL " << glGetString(GL_VERSION) << '\n';
        const std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
        const bool pair = argc > 1 && std::string_view(argv[1]) == "pair";
        constexpr std::string_view delimiter = "\n@@MERCATOR_FRAGMENT@@\n";
        const auto separator = pair ? input.find(delimiter) : std::string::npos;
        if (pair && separator == std::string::npos)
            throw std::runtime_error("Missing shader stage delimiter");
        const auto fragment = compile(fragment_shader, pair ? input.substr(separator + delimiter.size()) : input);
        std::cout << "Fragment compiled\n";
        if (argc > 1) {
            const auto vertex = compile(vertex_shader, pair ? input.substr(0, separator) : R"(
#version 140
out vec4 shadow_coord;
uniform float probe_depth;
void main() {
    ivec2 point = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vec2(point) * 2.0 - 1.0, 0.0, 1.0);
    shadow_coord = vec4(0.5, 0.5, probe_depth, 1.0);
})");
            auto create_program = gl_proc<GLuint(APIENTRY*)()>("glCreateProgram");
            auto attach = gl_proc<void(APIENTRY*)(GLuint, GLuint)>("glAttachShader");
            auto link = gl_proc<void(APIENTRY*)(GLuint)>("glLinkProgram");
            auto program_status = gl_proc<void(APIENTRY*)(GLuint, GLenum, GLint*)>("glGetProgramiv");
            auto use = gl_proc<void(APIENTRY*)(GLuint)>("glUseProgram");
            auto uniform = gl_proc<GLint(APIENTRY*)(GLuint, char const*)>("glGetUniformLocation");
            auto set_float = gl_proc<void(APIENTRY*)(GLint, GLfloat)>("glUniform1f");
            const auto program = create_program();
            attach(program, vertex);
            attach(program, fragment);
            link(program);
            GLint status{};
            program_status(program, link_status, &status);
            if (!status) {
                auto program_log = gl_proc<void(APIENTRY*)(GLuint, GLsizei, GLsizei*, char*)>("glGetProgramInfoLog");
                std::array<char, 16384> message{};
                program_log(program, GLsizei(message.size()), nullptr, message.data());
                throw std::runtime_error(message.data());
            }
            std::cout << "Stages linked\n";
            if (pair) return 0;
            use(program);

            GLuint sample{};
            glGenTextures(1, &sample);
            glBindTexture(GL_TEXTURE_2D, sample);
            std::array<unsigned char, 4> color{80, 80, 80, 255};
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glViewport(0, 0, 32, 32);
            GLuint vao{};
            gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenVertexArrays")(1, &vao);
            gl_proc<void(APIENTRY*)(GLuint)>("glBindVertexArray")(vao);
            const auto depth = uniform(program, "probe_depth");
            auto run = [&](float value) {
                set_float(depth, value);
                glDrawArrays(GL_TRIANGLES, 0, 3);
                glReadPixels(16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
                return color[0];
            };
            const int lit = run(.15f), shadowed = run(.60f);
            if (glGetError() != GL_NO_ERROR || lit != 255 || shadowed < 24 || shadowed > 27)
                throw std::runtime_error("Shadow fixture pixels differ from the expected readback");
            std::cout << "Shadow fixture red channel: lit " << lit << ", shadowed " << shadowed << '\n';
        }
    } catch (std::exception const& error) {
        std::cerr << error.what() << '\n';
        return 5;
    }
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    ReleaseDC(window, dc);
    DestroyWindow(window);
}
