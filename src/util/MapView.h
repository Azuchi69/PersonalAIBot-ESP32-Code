#pragma once
// A map picture on the screen: the network task hands over a PNG, the UI task decodes and shows it.
#include <Arduino.h>
#include <esp_heap_caps.h>

namespace mapview {

struct State {
    uint8_t* png = nullptr;  // waiting for the UI task (owned by it once ready)
    size_t len = 0;
    volatile bool ready = false, open = false;
};
inline State& st() {
    static State s;
    return s;
}
inline bool active() { return st().open; }
inline void hide() { st().open = false; }

}  // namespace mapview
