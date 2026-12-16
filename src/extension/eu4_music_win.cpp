// miniaudio and stb_vorbis compiled once, for the music player (eu4_music.hpp). miniaudio decodes Ogg Vorbis when
// stb_vorbis's declarations come before its implementation and stb_vorbis's implementation after it.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include "eu4_music.hpp"

namespace extension {

struct preview_music_player::impl {
	ma_engine engine{};
	bool engine_ready = false;
	ma_sound sound{};
	bool loaded = false;
};

preview_music_player::preview_music_player() : data(new impl) {
	data->engine_ready = ma_engine_init(nullptr, &data->engine) == MA_SUCCESS;
}
preview_music_player::~preview_music_player() {
	stop();
	if(data->engine_ready) ma_engine_uninit(&data->engine);
	delete data;
}
bool preview_music_player::ready() const { return data->engine_ready; }
bool preview_music_player::play(std::filesystem::path const& file, float volume) {
	stop();
	if(!data->engine_ready) return false;
	if(ma_sound_init_from_file_w(&data->engine, file.c_str(), MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, &data->sound) != MA_SUCCESS)
		return false;
	data->loaded = true;
	ma_sound_set_volume(&data->sound, volume);
	ma_sound_start(&data->sound);
	return true;
}
void preview_music_player::set_volume(float volume) {
	if(data->loaded) ma_sound_set_volume(&data->sound, volume);
}
void preview_music_player::stop() {
	if(!data->loaded) return;
	ma_sound_uninit(&data->sound);
	data->loaded = false;
}
bool preview_music_player::playing() const { return data->loaded && !ma_sound_at_end(&data->sound); }

} // namespace extension
