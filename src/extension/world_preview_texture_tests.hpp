#pragma once

namespace extension {
namespace {
void verify_preview_dds_cube() {
	// Four-by-four BC1 faces followed by their two-by-two mip, in DDS face order.
	std::array<uint8_t, 128 + 6 * 16> bytes{};
	const auto dword = [&](size_t at, uint32_t value) {
		for(unsigned i = 0; i < 4; ++i) bytes[at + i] = uint8_t(value >> (8 * i));
	};
	dword(0, 0x20534444);
	dword(4, 124);
	dword(8, 0x000A1007);
	dword(12, 4);
	dword(16, 4);
	dword(20, 8);
	dword(28, 2);
	dword(76, 32);
	dword(80, 4);
	dword(84, 0x31545844);
	dword(108, 0x00401008);
	dword(112, 0x0000FE00);
	constexpr std::array<uint16_t, 6> colors{0xf800, 0x07e0, 0x001f, 0xffe0, 0xf81f, 0x07ff};
	for(size_t face = 0; face < colors.size(); ++face) {
		dword(128 + face * 16, colors[face]);
		dword(136 + face * 16, colors[5 - face]);
	}
	const auto load = [&](uint32_t size, int flags) {
		uint32_t width = 0, height = 0;
		return ogl::SOIL_direct_load_DDS_from_memory(bytes.data(), size, width, height, flags);
	};
	GLuint result = load(uint32_t(bytes.size()), 0);
	result |= load(uint32_t(bytes.size() - 1), ogl::SOIL_FLAG_DDS_CUBEMAP);
	if(result) throw std::runtime_error("DDS loader accepted a cube as a 2D texture or accepted a truncated cube");
	const auto texture = load(uint32_t(bytes.size()), ogl::SOIL_FLAG_DDS_CUBEMAP);
	if(!texture) throw std::runtime_error("DDS cube could not load");
	bool valid = true;
	for(unsigned face = 0; face < colors.size(); ++face) {
		for(unsigned mip = 0; mip < 2; ++mip) {
			GLint side = 0, compressed = GL_FALSE;
			const auto target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + face;
			glGetTexLevelParameteriv(target, mip, GL_TEXTURE_WIDTH, &side);
			glGetTexLevelParameteriv(target, mip, GL_TEXTURE_COMPRESSED, &compressed);
			std::array<uint8_t, 64> pixels{};
			glGetTexImage(target, mip, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
			const auto expected = colors[mip ? 5 - face : face];
			valid = valid && side == (4 >> mip) && compressed && pixels[0] == (expected & 0xf800 ? 255 : 0) &&
				pixels[1] == (expected & 0x07e0 ? 255 : 0) && pixels[2] == (expected & 0x001f ? 255 : 0) && pixels[3] == 255;
		}
	}
	glDeleteTextures(1, &texture);
	if(!valid || glGetError() != GL_NO_ERROR)
		throw std::runtime_error("DDS cube lost compression, face order, channel order, alpha or mip data");
}
}
}
