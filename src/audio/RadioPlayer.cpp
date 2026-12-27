/**
 * @file RadioPlayer.cpp
 * @brief Internet radio and MP3 playback removed: empty player, so the decoders are not linked.
 */
#include "RadioPlayer.h"

RadioPlayer gRadio;
void (*RadioPlayer::onFileEnd)(bool played) = nullptr;

bool RadioPlayer::begin(AudioManager* audio) {
    _audio = audio;
    return true;
}
bool RadioPlayer::play(const char*, const char*) { return false; }
bool RadioPlayer::playFile(const char*, const char*, uint32_t) { return false; }
void RadioPlayer::stop() {}
const char* RadioPlayer::stateName() const { return "removed"; }
void RadioPlayer::info(char* name, size_t nameCap, char* title, size_t titleCap) const {
    if (name && nameCap) name[0] = 0;
    if (title && titleCap) title[0] = 0;
}
