#include "libretro_audio_mock_core.cpp"

extern "C" {
size_t retro_serialize_size() { return 0; }
bool retro_serialize(void *, size_t) { return false; }
bool retro_unserialize(const void *, size_t) { return false; }
}
