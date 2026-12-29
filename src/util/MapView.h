#pragma once
// A map picture on the screen: the network task hands over a PNG, the UI task decodes and shows it.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>

namespace mapview {

struct State {
    uint8_t* png = nullptr;  // waiting for the UI task (owned by it once ready)
    size_t len = 0;
    volatile bool ready = false, open = false;
    volatile bool live = false;  // follow the phone's GPS
    int w = 320, h = 240;        // size of the waiting picture
    double lat = 0, lon = 0;     // its centre
};
constexpr int kZoom = 15, kLiveW = 640, kLiveH = 480;  // bigger than the screen: scroll inside it

// metres-free Web Mercator: position in world pixels (512 px tiles)
inline void toPixel(double lat, double lon, double& x, double& y) {
    const double world = 512.0 * (1 << kZoom), s = sin(lat * M_PI / 180.0);
    x = (lon + 180.0) / 360.0 * world;
    y = (0.5 - log((1 + s) / (1 - s)) / (4 * M_PI)) * world;
}
inline State& st() {
    static State s;
    return s;
}
inline bool active() { return st().open; }
inline void hide() { st().open = false; st().live = false; }
inline void startLive() { st().live = true; st().open = true; }

}  // namespace mapview
