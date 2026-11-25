#pragma once

#include <d3d9.h>
#include <d3dcompiler.h>
#include <bit>
#include <cstring>
#include <memory>

namespace cube_probe {

constexpr int side = 128;
constexpr GLenum gl_cube = 0x8513, gl_cube_pos_x = 0x8515;
constexpr GLenum gl_max_anisotropy = 0x84fe;

struct cube_source {
    unsigned extent, levels;
    std::vector<unsigned char> blocks;

    template<class Upload>
    void visit(Upload upload) const {
        size_t offset = 0;
        for (unsigned face = 0; face < 6; ++face) {
            for (unsigned level = 0; level < levels; ++level) {
                const unsigned n = std::max(extent >> level, 1u);
                const unsigned dim = (n + 3) / 4;
                upload(face, level, n, dim, blocks.data() + offset);
                offset += dim * dim * 8;
            }
        }
    }
};

cube_source read_cube(char const* file) {
    std::ifstream input(file, std::ios::binary);
    std::array<uint32_t, 32> h{};
    if (!input.read(reinterpret_cast<char*>(h.data()), sizeof(h)) || h[0] != 0x20534444 || h[1] != 124 ||
            !std::has_single_bit(h[3]) || h[3] != h[4] || h[3] > 4096 || h[7] == 0 || h[7] > std::bit_width(h[3]) ||
            h[21] != 0x31545844 || (h[28] & 0xfe00) != 0xfe00)
        throw std::runtime_error("Expected a complete legacy DXT1 cubemap DDS");
    size_t byte_count = 0;
    for (unsigned level = 0; level < h[7]; ++level) {
        const unsigned dim = (std::max(h[3] >> level, 1u) + 3) / 4;
        byte_count += size_t(dim) * dim * 8 * 6;
    }
    cube_source cube{h[3], h[7], std::vector<unsigned char>(byte_count)};
    if (!input.read(reinterpret_cast<char*>(cube.blocks.data()), byte_count) || input.peek() != std::istream::traits_type::eof())
        throw std::runtime_error("Unexpected DXT1 cubemap payload size");
    return cube;
}

constexpr char vertex_glsl[] = R"glsl(#version 140
void main() {
    ivec2 point = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vec2(point) * 2.0 - 1.0, 0.0, 1.0);
})glsl";
constexpr char fragment_glsl[] = R"glsl(#version 140
uniform sampler2D rays;
uniform samplerCube sky;
uniform bool level_zero;
out vec4 result_color;
void main() {
    vec2 coord = vec2(gl_FragCoord.x, 128.0 - gl_FragCoord.y) / 128.0;
    vec3 ray = texture(rays, coord).xyz;
    result_color = level_zero ? textureLod(sky, ray, 0.0) : texture(sky, ray);
})glsl";
constexpr char fragment_hlsl[] = R"hlsl(
sampler2D rays : register(s0);
samplerCUBE sky : register(s1);
float4 mode : register(c0);
float4 main(float2 coord : TEXCOORD0) : COLOR0 {
    float3 ray = tex2D(rays, coord).xyz;
    if (mode.x > 0.5) return texCUBElod(sky, float4(ray, 0));
    return texCUBE(sky, ray);
})hlsl";

template<class T> struct release { void operator()(T* v) const { v->Release(); } };
template<class T> using com_ptr = std::unique_ptr<T, release<T>>;

void require_ok(HRESULT value, char const* action) {
    if (FAILED(value)) throw std::runtime_error(std::string(action) + " failed (HRESULT " + std::to_string(value) + ")");
}

class d3d_sampler {
    com_ptr<IDirect3D9> driver;
    com_ptr<IDirect3DDevice9> device;
    com_ptr<IDirect3DTexture9> rays;
    com_ptr<IDirect3DCubeTexture9> sky;
    com_ptr<IDirect3DSurface9> output, staging;
    com_ptr<IDirect3DPixelShader9> shader;

    template<class T, class Create>
    static com_ptr<T> create(Create fn, char const* action) {
        T* ptr = nullptr;
        require_ok(fn(&ptr), action);
        return com_ptr<T>(ptr);
    }

public:
    d3d_sampler(HWND window, cube_source const& cube) {
        const auto d3d = LoadLibraryExW(L"d3d9.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto compiler = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!d3d || !compiler) throw std::runtime_error("D3D9 and D3DCompiler 47 are required for the optional cross-API probe");
        const auto initialize = reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(d3d, "Direct3DCreate9"));
        const auto compile_shader = reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(compiler, "D3DCompile"));
        if (!initialize || !compile_shader) throw std::runtime_error("D3D9 exports are unavailable");
        driver.reset(initialize(D3D_SDK_VERSION));
        if (!driver) throw std::runtime_error("Cannot initialize D3D9");
        D3DPRESENT_PARAMETERS present{};
        present.BackBufferWidth = side;
        present.BackBufferHeight = side;
        present.SwapEffect = D3DSWAPEFFECT_DISCARD;
        present.hDeviceWindow = window;
        present.Windowed = TRUE;
        device = create<IDirect3DDevice9>([&](auto out) {
            return driver->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,
                &present, out);
        }, "CreateDevice");
        rays = create<IDirect3DTexture9>([&](auto out) {
            return device->CreateTexture(side, side, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_MANAGED, out, nullptr);
        }, "CreateTexture rays");
        sky = create<IDirect3DCubeTexture9>([&](auto out) {
            return device->CreateCubeTexture(cube.extent, cube.levels, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, out, nullptr);
        }, "CreateCubeTexture");
        cube.visit([&](unsigned face, unsigned level, unsigned, unsigned dim, unsigned char const* source) {
            D3DLOCKED_RECT lock{};
            const auto target = static_cast<D3DCUBEMAP_FACES>(face);
            require_ok(sky->LockRect(target, level, &lock, nullptr, 0), "LockRect DDS cube");
            for (unsigned row = 0; row < dim; ++row)
                std::memcpy(static_cast<unsigned char*>(lock.pBits) + row * lock.Pitch, source + row * dim * 8, dim * 8);
            require_ok(sky->UnlockRect(target, level), "UnlockRect DDS cube");
        });
        output = create<IDirect3DSurface9>([&](auto out) {
            return device->CreateRenderTarget(side, side, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, out, nullptr);
        }, "CreateRenderTarget");
        staging = create<IDirect3DSurface9>([&](auto out) {
            return device->CreateOffscreenPlainSurface(side, side, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, out, nullptr);
        }, "CreateOffscreenPlainSurface");
        ID3DBlob *bytecode = nullptr, *errors = nullptr;
        const auto status = compile_shader(fragment_hlsl, sizeof(fragment_hlsl) - 1, "cube probe", nullptr, nullptr,
            "main", "ps_3_0", 0, 0, &bytecode, &errors);
        com_ptr<ID3DBlob> compiled(bytecode), diagnostics(errors);
        if (FAILED(status) && errors) throw std::runtime_error(static_cast<char const*>(errors->GetBufferPointer()));
        require_ok(status, "D3DCompile");
        shader = create<IDirect3DPixelShader9>([&](auto out) {
            return device->CreatePixelShader(static_cast<DWORD const*>(compiled->GetBufferPointer()), out);
        }, "CreatePixelShader");
        require_ok(device->SetRenderTarget(0, output.get()), "SetRenderTarget");
        D3DVIEWPORT9 viewport{0, 0, side, side, 0.f, 1.f};
        require_ok(device->SetViewport(&viewport), "SetViewport");
        require_ok(device->SetRenderState(D3DRS_ZENABLE, FALSE), "Disable depth");
        require_ok(device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE), "Disable culling");
        require_ok(device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1), "SetFVF");
        require_ok(device->SetPixelShader(shader.get()), "SetPixelShader");
        require_ok(device->SetTexture(0, rays.get()), "Bind rays");
        require_ok(device->SetTexture(1, sky.get()), "Bind cube");
        sampler(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        sampler(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        sampler(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        sampler(1, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
        sampler(1, D3DSAMP_ADDRESSU, D3DTADDRESS_MIRROR);
        sampler(1, D3DSAMP_ADDRESSV, D3DTADDRESS_MIRROR);
    }

    void sampler(DWORD unit, D3DSAMPLERSTATETYPE state, DWORD value) {
        require_ok(device->SetSamplerState(unit, state, value), "SetSamplerState");
    }

    void bind(float const* input) {
        D3DLOCKED_RECT lock{};
        require_ok(rays->LockRect(0, &lock, nullptr, 0), "LockRect rays");
        for (int y = 0; y < side; ++y)
            std::memcpy(static_cast<unsigned char*>(lock.pBits) + y * lock.Pitch, input + y * side * 4, side * 4 * sizeof(float));
        require_ok(rays->UnlockRect(0), "UnlockRect rays");
    }

    void draw(bool level_zero, unsigned anisotropy, unsigned char* pixels) {
        sampler(1, D3DSAMP_MINFILTER, anisotropy > 1 ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR);
        sampler(1, D3DSAMP_MAXANISOTROPY, anisotropy);
        const float mode[4]{level_zero ? 1.f : 0.f, 0.f, 0.f, 0.f};
        require_ok(device->SetPixelShaderConstantF(0, mode, 1), "SetPixelShaderConstantF");
        struct vertex { float x, y, z, rhw, u, v; };
        constexpr vertex quad[]{{-.5f,-.5f,0,1,0,0},{side-.5f,-.5f,0,1,1,0},
            {-.5f,side-.5f,0,1,0,1},{side-.5f,side-.5f,0,1,1,1}};
        require_ok(device->BeginScene(), "BeginScene");
        require_ok(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(vertex)), "DrawPrimitiveUP");
        require_ok(device->EndScene(), "EndScene");
        require_ok(device->GetRenderTargetData(output.get(), staging.get()), "GetRenderTargetData");
        D3DLOCKED_RECT lock{};
        require_ok(staging->LockRect(&lock, nullptr, D3DLOCK_READONLY), "LockRect readback");
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
            auto const* bgra = static_cast<unsigned char const*>(lock.pBits) + y * lock.Pitch + x * 4;
            auto* rgba = pixels + (y * side + x) * 4;
            rgba[0] = bgra[2]; rgba[1] = bgra[1]; rgba[2] = bgra[0]; rgba[3] = bgra[3];
        }
        require_ok(staging->UnlockRect(), "UnlockRect readback");
    }
};

class gl_sampler {
    GLuint rays{}, sky{}, target{}, framebuffer{}, vao{};
    GLint level_uniform{};
    GLfloat max_anisotropy = 1.f;
    void(APIENTRY* active)(GLenum) = gl_proc<void(APIENTRY*)(GLenum)>("glActiveTexture");
    void(APIENTRY* uniform)(GLint, GLint) = gl_proc<void(APIENTRY*)(GLint, GLint)>("glUniform1i");
    static constexpr GLenum ray_unit = 0x84c0, sky_unit = 0x84c1;

public:
    explicit gl_sampler(cube_source const& cube) {
        auto create_program = gl_proc<GLuint(APIENTRY*)()>("glCreateProgram");
        auto attach = gl_proc<void(APIENTRY*)(GLuint, GLuint)>("glAttachShader");
        const auto program = create_program();
        attach(program, compile(vertex_shader, vertex_glsl));
        attach(program, compile(fragment_shader, fragment_glsl));
        gl_proc<void(APIENTRY*)(GLuint)>("glLinkProgram")(program);
        GLint link{};
        gl_proc<void(APIENTRY*)(GLuint, GLenum, GLint*)>("glGetProgramiv")(program, link_status, &link);
        if (!link) throw std::runtime_error("Cannot link OpenGL cube test program");
        gl_proc<void(APIENTRY*)(GLuint)>("glUseProgram")(program);
        const auto location = gl_proc<GLint(APIENTRY*)(GLuint, char const*)>("glGetUniformLocation");
        uniform(location(program, "rays"), 0);
        uniform(location(program, "sky"), 1);
        level_uniform = location(program, "level_zero");

        glGenTextures(1, &target);
        glBindTexture(GL_TEXTURE_2D, target);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, side, side, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        constexpr GLenum fbo = 0x8d40, color = 0x8ce0;
        gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenFramebuffers")(1, &framebuffer);
        gl_proc<void(APIENTRY*)(GLenum, GLuint)>("glBindFramebuffer")(fbo, framebuffer);
        gl_proc<void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint)>("glFramebufferTexture2D")(fbo, color, GL_TEXTURE_2D, target, 0);
        if (gl_proc<GLenum(APIENTRY*)(GLenum)>("glCheckFramebufferStatus")(fbo) != 0x8cd5)
            throw std::runtime_error("OpenGL cube framebuffer is incomplete");
        glViewport(0, 0, side, side);
        gl_proc<void(APIENTRY*)(GLsizei, GLuint*)>("glGenVertexArrays")(1, &vao);
        gl_proc<void(APIENTRY*)(GLuint)>("glBindVertexArray")(vao);

        glGenTextures(1, &rays);
        active(ray_unit);
        glBindTexture(GL_TEXTURE_2D, rays);
        glTexImage2D(GL_TEXTURE_2D, 0, 0x8814, side, side, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenTextures(1, &sky);
        active(sky_unit);
        glBindTexture(gl_cube, sky);
        auto upload = gl_proc<void(APIENTRY*)(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, void const*)>(
            "glCompressedTexImage2D");
        cube.visit([&](unsigned face, unsigned level, unsigned n, unsigned blocks, unsigned char const* bytes) {
            upload(gl_cube_pos_x + face, level, 0x83f0, n, n, 0, blocks * blocks * 8, bytes);
        });
        glTexParameteri(gl_cube, 0x813d, cube.levels - 1);
        glTexParameteri(gl_cube, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(gl_cube, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        for (auto edge : std::array<GLenum, 3>{GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, 0x8072})
            glTexParameteri(gl_cube, edge, 0x812f);
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL cube texture setup failed");
        glGetFloatv(0x84ff, &max_anisotropy); // GL_MAX_TEXTURE_MAX_ANISOTROPY
        if (glGetError() != GL_NO_ERROR) max_anisotropy = 1.f;
    }

    void bind(float const* input) {
        active(ray_unit);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side, side, GL_RGBA, GL_FLOAT, input);
    }

    bool supports_anisotropy(unsigned level) const { return level <= max_anisotropy; }

    void draw(bool level_zero, unsigned anisotropy, bool seamless, unsigned char* pixels) {
        constexpr GLenum seamless_cube = 0x884f;
        if (seamless) glEnable(seamless_cube);
        else glDisable(seamless_cube);
        active(sky_unit);
        if (max_anisotropy > 1.f) glTexParameterf(gl_cube, gl_max_anisotropy, float(anisotropy));
        uniform(level_uniform, level_zero);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glReadPixels(0, 0, side, side, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        for (int y = 0; y < side / 2; ++y) {
            auto row = pixels + y * side * 4;
            std::swap_ranges(row, row + side * 4, pixels + (side - y - 1) * side * 4);
        }
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL cube readback failed");
    }
};

void run(HWND window, char const* dds, char const* ray_file) {
    std::ifstream input(ray_file, std::ios::binary);
    std::array<uint32_t, 3> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), sizeof(header)) || header[0] != 0x31594152 ||
            header[1] != side || header[2] == 0 || header[2] > 32)
        throw std::runtime_error("Invalid RAY1 fixture header");
    const auto cube = read_cube(dds);
    d3d_sampler d3d(window, cube);
    gl_sampler gl(cube);
    std::vector<float> rays(side * side * 4);
    std::vector<unsigned char> dx(side * side * 4), ogl(dx.size());
    std::cout << "patch\tfilter\tgl_seamless\td3d_luma\tgl_luma\td3d_detail\tgl_detail\tmae_rgb\tmax_rgb\tpixels_gt_3\t"
                 "seam_pixels\tseam_mae_rgb\tinterior_mae_rgb\n";
    for (unsigned patch = 0; patch < header[2]; ++patch) {
        std::array<char, 32> name{};
        if (!input.read(name.data(), name.size()) || name.back() != '\0' ||
                !input.read(reinterpret_cast<char*>(rays.data()), rays.size() * sizeof(float)))
            throw std::runtime_error("Truncated ray fixture");
        d3d.bind(rays.data());
        gl.bind(rays.data());
        struct mode { char const* name; bool explicit_lod; unsigned anisotropy; };
        for (auto const& variant : {mode{"base", true, 1}, mode{"trilinear", false, 1}, mode{"anisotropy4", false, 4}}) {
            if (!gl.supports_anisotropy(variant.anisotropy)) continue;
            d3d.draw(variant.explicit_lod, variant.anisotropy, dx.data());
            for (const bool seamless : {true, false}) {
                gl.draw(variant.explicit_lod, variant.anisotropy, seamless, ogl.data());
                double total = 0., seam_total = 0., dx_sum = 0., gl_sum = 0., dx_detail = 0., gl_detail = 0.;
                int largest = 0, above = 0, count = 0, seam_count = 0;
                const auto luma = [](auto const& data, int center) {
                    return (.2126 * data[4*center] + .7152 * data[4*center+1] + .0722 * data[4*center+2]);
                };
                const auto contrast = [&](auto const& data, int center) {
                    const double high = luma(data, center) - .25 * (luma(data, center-2) + luma(data, center+2) +
                        luma(data, center-2*side) + luma(data, center+2*side));
                    return high * high;
                };
                for (int y = 2; y < side - 2; ++y) for (int x = 2; x < side - 2; ++x) {
                    const int center = y * side + x;
                    dx_sum += luma(dx, center);
                    gl_sum += luma(ogl, center);
                    dx_detail += contrast(dx, center);
                    gl_detail += contrast(ogl, center);
                    int maximum = 0;
                    std::array values{std::abs(rays[4*center]), std::abs(rays[4*center+1]), std::abs(rays[4*center+2])};
                    std::sort(values.begin(), values.end());
                    const bool at_seam = values[1] >= .95f * values[2];
                    seam_count += at_seam;
                    for (int channel = 0; channel < 3; ++channel) {
                        const auto delta = std::abs(int(dx[4*center+channel]) - int(ogl[4*center+channel]));
                        total += delta;
                        if (at_seam) seam_total += delta;
                        maximum = std::max(maximum, delta);
                    }
                    largest = std::max(maximum, largest);
                    above += maximum > 3;
                    ++count;
                }
                std::cout << name.data() << '\t' << variant.name << '\t' << seamless << '\t' << dx_sum/count << '\t' << gl_sum/count << '\t'
                          << std::sqrt(dx_detail/count) << '\t' << std::sqrt(gl_detail/count) << '\t'
                          << total/(3*count) << '\t' << largest << '\t' << above << '\t' << seam_count << '\t'
                          << seam_total/(3*std::max(seam_count, 1)) << '\t' << (total-seam_total)/(3*std::max(count-seam_count, 1)) << '\n';
            }
        }
    }
    if (input.peek() != std::istream::traits_type::eof()) throw std::runtime_error("Unexpected ray fixture data");
}

} // namespace cube_probe
