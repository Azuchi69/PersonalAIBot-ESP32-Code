#pragma once
// Remote control over Telegram. The bot token and the owner's chat id are typed on the console and kept in NVS.
// The network runs in its own task (PSRAM stack: it never writes flash); commands are run by the main loop.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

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
        if (!id || !text[0]) continue;
        const String from(id);
        if (!s.chat[0]) {  // not paired yet: only tell the sender the id
            send(from, ("chat id: " + from + "\nพิมพ์ในช่องคำสั่งของบอท: tg chat " + from).c_str());
            continue;
        }
        if (from != s.chat || String(u["message"]["chat"]["type"] | "") != "private") continue;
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
    startPsramTask(task, "tgbot", 12 * 1024, nullptr, 1, nullptr, 0);
}

}  // namespace tgbot
