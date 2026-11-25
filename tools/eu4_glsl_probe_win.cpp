#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

// The water shader's stock noise currently uses this single-level legacy DDS layout.
void probe_water_waves(GLuint program, char const* path) {
    std::ifstream input(path, std::ios::binary);
    std::array<unsigned char, 128> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size()))
        throw std::runtime_error("Cannot read the installed water noise DDS");
    const auto word = [&](unsigned offset) {
        return uint32_t(header[offset]) | (uint32_t(header[offset + 1]) << 8u) |
            (uint32_t(header[offset + 2]) << 16u) | (uint32_t(header[offset + 3]) << 24u);
    };
    if (word(0) != 0x20534444 || word(4) != 124 || word(12) != 256 || word(16) != 256 ||
            word(28) > 1 || word(84) != 0 || word(88) != 32 || word(92) != 0xff0000 ||
            word(96) != 0xff00 || word(100) != 0xff || word(104) != 0xff000000)
        throw std::runtime_error("Expected the stock 256x256 one-level BGRA water noise DDS");
    std::vector<unsigned char> image(256 * 256 * 4);
    if (!input.read(reinterpret_cast<char*>(image.data()), image.size()) || input.peek() != std::istream::traits_type::eof())
        throw std::runtime_error("Unexpected water noise payload size");
    GLuint noise{}, color{}, framebuffer{};
    glGenTextures(1, &noise);
    glBindTexture(GL_TEXTURE_2D, noise);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 256, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, image.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    constexpr GLenum rgba32f = 0x8814, framebuffer_target = 0x8d40, color_attachment = 0x8ce0;
    constexpr GLenum framebuffer_complete = 0x8cd5;
    glTexImage2D(GL_TEXTURE_2D, 0, rgba32f, 32, 32, 0, GL_RGBA, GL_FLOAT, nullptr);
    auto bind_framebuffer = gl_proc<void(APIENTRY*)(GLenum, GLuint)>("glBindFramebuffer");
    gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenFramebuffers")(1, &framebuffer);
    bind_framebuffer(framebuffer_target, framebuffer);
    gl_proc<void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint)>("glFramebufferTexture2D")(
        framebuffer_target, color_attachment, GL_TEXTURE_2D, color, 0);
    if (gl_proc<GLenum(APIENTRY*)(GLenum)>("glCheckFramebufferStatus")(framebuffer_target) != framebuffer_complete)
        throw std::runtime_error("Cannot allocate the floating-point water test framebuffer");
    glBindTexture(GL_TEXTURE_2D, noise);
    glViewport(0, 0, 32, 32);
    auto uniform = gl_proc<GLint(APIENTRY*)(GLuint, char const*)>("glGetUniformLocation");
    auto set_float = gl_proc<void(APIENTRY*)(GLint, GLfloat)>("glUniform1f");
    auto set_int = gl_proc<void(APIENTRY*)(GLint, GLint)>("glUniform1i");
    const auto time = uniform(program, "wave_time");
    const auto patch = uniform(program, "probe_patch");
    const auto clock = uniform(program, "probe_clock_multiplier");
    if (time < 0 || patch < 0 || clock < 0) throw std::runtime_error("Water test uniforms are inactive");
    set_int(uniform(program, "wave_noise"), 0);
    GLuint vao{};
    gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenVertexArrays")(1, &vao);
    gl_proc<void(APIENTRY*)(GLuint)>("glBindVertexArray")(vao);
    std::array<float, 32 * 32 * 4> values{};
    for (int area = 0; area < 3; ++area) {
        set_int(patch, area);
        for (const float phase : {0.f, .8f, 2.12f, 13.7f}) {
            set_float(time, phase);
            for (const float ratio : {1.f, 14.f / 3.f}) {
                set_float(clock, ratio);
                glDrawArrays(GL_TRIANGLES, 0, 3);
                glReadPixels(0, 0, 32, 32, GL_RGBA, GL_FLOAT, values.data());
                float maximum = 0.f, lake_error = 0.f;
                double sum = 0.;
                for (size_t i = 0; i < values.size(); i += 4) {
                    for (size_t channel = 0; channel < 3; ++channel) {
                        const auto delta = values[i + channel];
                        if (!std::isfinite(delta)) throw std::runtime_error("Non-finite water normal difference");
                        maximum = std::max(maximum, delta);
                        sum += delta;
                    }
                    lake_error = std::max(lake_error, values[i + 3]);
                }
                const auto mean = sum / (32 * 32 * 3);
                if (glGetError() != GL_NO_ERROR || lake_error > .000001f ||
                        ((ratio == 1.f || phase == 0.f) ? maximum > .001f : mean < .003))
                    throw std::runtime_error("Water wave texture readback differs from the expected relationship");
                std::cout << area << '\t' << phase << '\t' << ratio << '\t' << mean << '\t' << maximum << '\t' << lake_error << '\n';
            }
        }
    }
}

void probe_border_material(GLuint program) {
    constexpr GLenum framebuffer_target = 0x8d40, color_attachment = 0x8ce0;
    constexpr GLenum framebuffer_complete = 0x8cd5, rgba32f = 0x8814, texture0 = 0x84c0;
    GLuint color{}, framebuffer{}, vao{};
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, rgba32f, 1, 1, 0, GL_RGBA, GL_FLOAT, nullptr);
    gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenFramebuffers")(1, &framebuffer);
    gl_proc<void(APIENTRY*)(GLenum, GLuint)>("glBindFramebuffer")(framebuffer_target, framebuffer);
    gl_proc<void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint)>("glFramebufferTexture2D")(
        framebuffer_target, color_attachment, GL_TEXTURE_2D, color, 0);
    if (gl_proc<GLenum(APIENTRY*)(GLenum)>("glCheckFramebufferStatus")(framebuffer_target) != framebuffer_complete)
        throw std::runtime_error("Cannot allocate the floating-point border test framebuffer");
    gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenVertexArrays")(1, &vao);
    gl_proc<void(APIENTRY*)(GLuint)>("glBindVertexArray")(vao);
    glViewport(0, 0, 1, 1);

    auto get_location = gl_proc<GLint(APIENTRY*)(GLuint, char const*)>("glGetUniformLocation");
    const auto uniform = [&](char const* name) {
        const auto location = get_location(program, name);
        if (location < 0) throw std::runtime_error(std::string("Inactive border fixture uniform: ") + name);
        return location;
    };
    auto set_int = gl_proc<void(APIENTRY*)(GLint, GLint)>("glUniform1i");
    auto set_float = gl_proc<void(APIENTRY*)(GLint, GLfloat)>("glUniform1f");
    auto set_vec4 = gl_proc<void(APIENTRY*)(GLint, GLsizei, GLfloat const*)>("glUniform4fv");
    auto active = gl_proc<void(APIENTRY*)(GLenum)>("glActiveTexture");
    constexpr std::array names{"BorderDiffuse", "BorderData", "FoWTexture", "FoWDiffuse", "ShadowMap"};
    std::array<GLuint, names.size()> textures{};
    glGenTextures(GLsizei(textures.size()), textures.data());
    for (size_t i = 0; i < textures.size(); ++i) {
        set_int(uniform(names[i]), GLint(i));
        active(texture0 + GLenum(i));
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    const auto texel = [&](unsigned unit, std::array<float, 4> const& value) {
        active(texture0 + unit);
        glTexImage2D(GL_TEXTURE_2D, 0, rgba32f, 1, 1, 0, GL_RGBA, GL_FLOAT, value.data());
    };
    texel(0, {.0625f, .125f, .1875f, .625f});
    texel(2, {0.f, 0.f, 0.f, 1.f});
    texel(3, {.5f, 0.f, 0.f, 1.f});
    texel(4, {1.f, 0.f, 0.f, 1.f});

    auto set_vec3 = gl_proc<void(APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat)>("glUniform3f");
    set_vec3(uniform("vCamPos"), 0.f, 1.f, 0.f);
    set_vec3(uniform("vFoWOpacity_Time"), 1.f, 0.f, 0.f);
    constexpr std::array<GLfloat, 24> tints{
        .5f, 0.f, 0.f, .8f, 0.f, .25f, 0.f, 0.f, 0.f, 0.f, .25f, 0.f,
        0.f, 0.f, .5f, .4f, 0.f, .5f, 0.f, 0.f, .25f, 0.f, 0.f, 0.f,
    };
    set_vec4(uniform("COLOR_TINT[0]"), 6, tints.data());
    constexpr std::array<float, 4> first{.1875f, .25f, .21875f, .5f};
    constexpr std::array<float, 4> second{.09375f, .375f, .3125f, .25f};
    std::cout << "case\tred\tgreen\tblue\talpha\n";
    const auto check = [&](char const* name, std::array<float, 4> const& expected) {
        std::array<float, 4> value{};
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, value.data());
        std::cout << name;
        for (auto channel : value) std::cout << '\t' << channel;
        std::cout << '\n';
        for (size_t i = 0; i < value.size(); ++i)
            if (!std::isfinite(value[i]) || std::abs(expected[i] - value[i]) > .00001f)
                throw std::runtime_error(std::string("Unexpected border fixture readback: ") + name);
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL border fixture error");
    };
    texel(1, {.25f, .5f, .125f, 0.f});
    check("first_tint_triplet", first);
    texel(1, {.25f, .5f, .125f, 1.f});
    check("second_tint_triplet", second);
    texel(1, {.25f, .5f, .125f, .5f});
    check("equal_tint_mix", {.140625f, .3125f, .265625f, .375f});
    texel(4, {0.f, 0.f, 0.f, 1.f});
    check("shadow", {.0421875f, .09375f, .0796875f, .375f});
    texel(4, {1.f, 0.f, 0.f, 1.f});
    const std::array<GLfloat, 4> blue_glow{0.f, 0.f, .25f, 1.f};
    set_vec4(uniform("GLOW_COLOR"), 1, blue_glow.data());
    set_float(uniform("GLOW_AMOUNT"), 1.5f);
    check("glow", {.140625f, .3125f, .4828125f, .8f});
    texel(2, {1.f, 0.f, 0.f, 1.f});
    check("terra_incognita", {});
}

#include "eu4_cube_sampling_probe.hpp"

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
        if (argc > 1 && std::string_view(argv[1]) == "cube-api") {
            if (argc != 4) throw std::runtime_error("cube-api requires a cubemap DDS and RAY1 fixture");
            cube_probe::run(window, argv[2], argv[3]);
            return 0;
        }
        const std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
        const std::string_view mode = argc > 1 ? argv[1] : "";
        const bool pair = mode == "pair" || mode == "border";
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
            if (mode == "pair") return 0;
            use(program);
            if (mode == "border") {
                probe_border_material(program);
                return 0;
            }
            if (mode == "wave") {
                if (argc != 3) throw std::runtime_error("Wave readback requires the local water noise DDS path");
                std::cout << "patch\tphase_seconds\tclock_ratio\tmean_absolute_error\tmax_absolute_error\tsea_lake_error\n";
                probe_water_waves(program, argv[2]);
                return 0;
            }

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
