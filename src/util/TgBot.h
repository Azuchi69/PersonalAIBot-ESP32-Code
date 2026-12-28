#pragma once
// Remote control over Telegram. The bot token and the owner's chat id are typed on the console and kept in NVS.
// The network runs in its own task (PSRAM stack: it never writes flash); commands are run by the main loop.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <opus.h>

#include "../audio/AudioManager.h"

#include "../system/PsramTask.h"

namespace tgbot {

// Go Daddy Root Certificate Authority - G2 (api.telegram.org)
static const char kRootCa[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
)PEM";

struct State {
    char token[64] = "";
    char chat[24] = "";
    char cmd[256] = "";    // task -> loop
    char reply[256] = "";  // loop -> task
    AudioManager* audio = nullptr;  // voice messages play here
    volatile bool has = false, quiet = false, wantReboot = false, rebootNow = false;
};
inline State& st() {
    static State s;
    return s;
}

inline String encode(const char* s) {
    String out;
    for (; *s; s++) {
        const uint8_t c = *s;
        if (isalnum(c)) out += (char)c;
        else {
            char h[4];
            snprintf(h, sizeof(h), "%%%02X", c);
            out += h;
        }
    }
    return out;
}

inline int get(const String& method, String& body) {
    WiFiClientSecure tls;
    tls.setCACert(kRootCa);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    if (!http.begin(tls, String("https://api.telegram.org/bot") + st().token + "/" + method)) return -1;
    const int code = http.GET();
    if (code == 200) body = http.getString();
    http.end();
    return code;
}

inline void send(const String& chat, const char* text) {
    String unused;
    get("sendMessage?chat_id=" + chat + "&text=" + encode(text), unused);
}

// An Ogg/Opus voice message, decoded to the speaker's 24 kHz mono.
inline bool playOgg(const uint8_t* d, size_t n) {
    AudioManager* a = st().audio;
    int err = 0;
    OpusDecoder* dec = opus_decoder_create(24000, 1, &err);
    constexpr int kMaxSamples = 2880;  // 120 ms, the longest Opus packet
    constexpr size_t kMaxPacket = 8192;
    int16_t* pcm = (int16_t*)heap_caps_malloc(kMaxSamples * 2, MALLOC_CAP_SPIRAM);
    uint8_t* pkt = (uint8_t*)heap_caps_malloc(kMaxPacket, MALLOC_CAP_SPIRAM);
    bool played = false;
    if (dec && pcm && pkt) {
        size_t len = 0;
        for (size_t page = 0; page + 27 <= n && !memcmp(d + page, "OggS", 4);) {
            const int segs = d[page + 26];
            size_t at = page + 27 + segs;
            if (at > n) break;
            for (int i = 0; i < segs; i++) {
                const int l = d[page + 27 + i];
                if (at + l > n) break;
                if (len + l <= kMaxPacket) memcpy(pkt + len, d + at, l), len += l;
                at += l;
                if (l == 255) continue;  // the packet goes on
                if (len && !(len >= 8 && !memcmp(pkt, "Opus", 4))) {
                    const int got = opus_decode(dec, pkt, len, pcm, kMaxSamples, 0);
                    if (got > 0) {
                        for (int w = 0; w < 500 && a->playbackFree() < (size_t)got * 2; w++) vTaskDelay(pdMS_TO_TICKS(10));
                        a->writeVoice((const uint8_t*)pcm, got * 2);
                        played = true;
                    }
                }
                len = 0;
            }
            page = at;
        }
        a->flushPlayback();
    }
    if (dec) opus_decoder_destroy(dec);
    heap_caps_free(pcm);
    heap_caps_free(pkt);
    return played;
}

inline const char* playVoice(const char* fileId, int seconds) {
    constexpr size_t kMax = 200 * 1024;
    if (!st().audio) return "ลำโพงยังไม่พร้อม";
    if (seconds > 30) return "ยาวเกินไป ส่งไม่เกิน 30 วินาที";
    String body;
    if (get("getFile?file_id=" + String(fileId), body) != 200) return "โหลดเสียงไม่ได้";
    JsonDocument doc;
    if (deserializeJson(doc, body)) return "โหลดเสียงไม่ได้";
    const char* path = doc["result"]["file_path"] | "";
    if (!path[0]) return "โหลดเสียงไม่ได้";

    uint8_t* buf = (uint8_t*)heap_caps_malloc(kMax, MALLOC_CAP_SPIRAM);
    if (!buf) return "หน่วยความจำไม่พอ";
    size_t n = 0;
    {
        WiFiClientSecure tls;
        tls.setCACert(kRootCa);
        HTTPClient http;
        http.setConnectTimeout(8000);
        http.setTimeout(8000);
        if (http.begin(tls, String("https://api.telegram.org/file/bot") + st().token + "/" + path) && http.GET() == 200) {
            const int size = http.getSize();
            WiFiClient* in = http.getStreamPtr();
            const uint32_t t0 = millis();
            while (size > 0 && size <= (int)kMax && n < (size_t)size && millis() - t0 < 20000) {
                const int r = in->read(buf + n, size - n);
                if (r > 0) n += r;
                else vTaskDelay(pdMS_TO_TICKS(10));
            }
            if (n != (size_t)size) n = 0;
        }
        http.end();
    }  // the TLS memory is freed before playing
    const char* result = "โหลดเสียงไม่ได้";
    if (n) {
        for (int w = 0; w < 300 && st().audio->isPlaying(); w++) vTaskDelay(pdMS_TO_TICKS(100));  // let it finish
        result = playOgg(buf, n) ? "เล่นที่โต๊ะแล้ว" : "เล่นเสียงไม่ได้";
    }
    heap_caps_free(buf);
    return result;
}

inline void task(void*) {
    long long offset = -1;  // -1 = first call: skip what was sent while the board was off
    bool synced = false;
    uint32_t errorAt = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        State& s = st();
        if (!s.token[0] || s.quiet || WiFi.status() != WL_CONNECTED) continue;
        if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 48 * 1024) continue;  // a TLS handshake needs room
        String body;
        const int code = get("getUpdates?timeout=0&limit=1&offset=" + String(offset), body);
        if (code != 200) {
            if (millis() - errorAt > 60000) {
                errorAt = millis();
                Serial.printf("[Tg] request failed (%d)\n", code);
            }
            continue;
        }
        JsonDocument doc;
        if (deserializeJson(doc, body)) continue;
        JsonObject u = doc["result"][0];
        if (u.isNull()) {
            if (!synced) synced = true, offset = 0;
            continue;
        }
        offset = u["update_id"].as<long long>() + 1;
        if (!synced) {
            synced = true;
            continue;
        }
        const char* text = u["message"]["text"] | "";
        const long long id = u["message"]["chat"]["id"] | 0LL;
        const char* voice = u["message"]["voice"]["file_id"] | "";
        if (!id || (!text[0] && !voice[0])) continue;
        const String from(id);
        if (!s.chat[0]) {  // not paired yet: only tell the sender the id
            send(from, ("chat id: " + from + "\nพิมพ์ในช่องคำสั่งของบอท: tg chat " + from).c_str());
            continue;
        }
        if (from != s.chat || String(u["message"]["chat"]["type"] | "") != "private") continue;
        if (voice[0]) {  // intercom: the owner's own voice on the desk speaker
            send(from, playVoice(voice, u["message"]["voice"]["duration"] | 0));
            continue;
        }
        strlcpy(s.cmd, text, sizeof(s.cmd));
        s.has = true;
        for (int i = 0; i < 100 && s.has; i++) vTaskDelay(pdMS_TO_TICKS(100));
        if (s.has) continue;
        send(from, s.reply);
        if (s.wantReboot) {  // confirm the message first, or it would reboot the board again and again
            String ack;
            if (get("getUpdates?timeout=0&limit=1&offset=" + String(offset), ack) == 200) s.rebootNow = true;
            s.wantReboot = false;
        }
    }
}

inline void load() {
    Preferences p;
    if (p.begin("tg", true)) {
        strlcpy(st().token, p.getString("token", "").c_str(), sizeof(st().token));
        strlcpy(st().chat, p.getString("chat", "").c_str(), sizeof(st().chat));
        p.end();
    }
}

// console: tg token <t> | tg chat <id> | tg off   (main loop only: writes flash)
inline bool config(const String& rest) {
    Preferences p;
    if (!p.begin("tg", false)) return false;
    bool ok = true;
    if (rest.startsWith("token ")) p.putString("token", rest.substring(6));
    else if (rest.startsWith("chat ")) p.putString("chat", rest.substring(5));
    else if (rest == "off") p.clear();
    else ok = false;
    p.end();
    st().token[0] = st().chat[0] = 0;
    load();
    return ok;
}

inline void start() {
    static bool started = false;
    if (started) return;
    started = true;
    load();
    startPsramTask(task, "tgbot", 40 * 1024, nullptr, 1, nullptr, 0);
}

}  // namespace tgbot
