#pragma once
#include <filesystem>

namespace extension {

// Music: one streamed track at a time through miniaudio, which decodes EU4's Ogg Vorbis files with stb_vorbis
// (eu4_music_win.cpp). DirectShow and Media Foundation have no Ogg decoder on a stock Windows install.
class preview_music_player {
public:
	preview_music_player();
	~preview_music_player();
	preview_music_player(preview_music_player const&) = delete;
	preview_music_player& operator=(preview_music_player const&) = delete;
	bool ready() const; // the audio device opened
	bool play(std::filesystem::path const& file, float volume); // replaces the current track; false when it cannot be read
	void set_volume(float volume);
	void stop();
	bool playing() const; // a track is loaded and has not reached its end
private:
	struct impl;
	impl* data = nullptr;
};

} // namespace extension
