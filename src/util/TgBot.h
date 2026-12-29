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
#include "MapView.h"
#include "../phone/PhoneLink.h"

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
    char mapKey[48] = "";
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

// public roots for the map service
static const char kMapCa[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo
27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w
Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw
TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl
qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH
szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8
Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk
MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92
wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p
aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN
VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb
C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe
QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy
h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4
7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J
ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef
MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/
Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT
6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ
0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm
2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb
bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi
QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR
HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D
9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8
p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIF3jCCA8agAwIBAgIQAf1tMPyjylGoG7xkDjUDLTANBgkqhkiG9w0BAQwFADCB
iDELMAkGA1UEBhMCVVMxEzARBgNVBAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0pl
cnNleSBDaXR5MR4wHAYDVQQKExVUaGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNV
BAMTJVVTRVJUcnVzdCBSU0EgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMTAw
MjAxMDAwMDAwWhcNMzgwMTE4MjM1OTU5WjCBiDELMAkGA1UEBhMCVVMxEzARBgNV
BAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNleSBDaXR5MR4wHAYDVQQKExVU
aGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMTJVVTRVJUcnVzdCBSU0EgQ2Vy
dGlmaWNhdGlvbiBBdXRob3JpdHkwggIiMA0GCSqGSIb3DQEBAQUAA4ICDwAwggIK
AoICAQCAEmUXNg7D2wiz0KxXDXbtzSfTTK1Qg2HiqiBNCS1kCdzOiZ/MPans9s/B
3PHTsdZ7NygRK0faOca8Ohm0X6a9fZ2jY0K2dvKpOyuR+OJv0OwWIJAJPuLodMkY
tJHUYmTbf6MG8YgYapAiPLz+E/CHFHv25B+O1ORRxhFnRghRy4YUVD+8M/5+bJz/
Fp0YvVGONaanZshyZ9shZrHUm3gDwFA66Mzw3LyeTP6vBZY1H1dat//O+T23LLb2
VN3I5xI6Ta5MirdcmrS3ID3KfyI0rn47aGYBROcBTkZTmzNg95S+UzeQc0PzMsNT
79uq/nROacdrjGCT3sTHDN/hMq7MkztReJVni+49Vv4M0GkPGw/zJSZrM233bkf6
c0Plfg6lZrEpfDKEY1WJxA3Bk1QwGROs0303p+tdOmw1XNtB1xLaqUkL39iAigmT
Yo61Zs8liM2EuLE/pDkP2QKe6xJMlXzzawWpXhaDzLhn4ugTncxbgtNMs+1b/97l
c6wjOy0AvzVVdAlJ2ElYGn+SNuZRkg7zJn0cTRe8yexDJtC/QV9AqURE9JnnV4ee
UB9XVKg+/XRjL7FQZQnmWEIuQxpMtPAlR1n6BB6T1CZGSlCBst6+eLf8ZxXhyVeE
Hg9j1uliutZfVS7qXMYoCAQlObgOK6nyTJccBz8NUvXt7y+CDwIDAQABo0IwQDAd
BgNVHQ4EFgQUU3m/WqorSs9UgOHYm8Cd8rIDZsswDgYDVR0PAQH/BAQDAgEGMA8G
A1UdEwEB/wQFMAMBAf8wDQYJKoZIhvcNAQEMBQADggIBAFzUfA3P9wF9QZllDHPF
Up/L+M+ZBn8b2kMVn54CVVeWFPFSPCeHlCjtHzoBN6J2/FNQwISbxmtOuowhT6KO
VWKR82kV2LyI48SqC/3vqOlLVSoGIG1VeCkZ7l8wXEskEVX/JJpuXior7gtNn3/3
ATiUFJVDBwn7YKnuHKsSjKCaXqeYalltiz8I+8jRRa8YFWSQEg9zKC7F4iRO/Fjs
8PRF/iKz6y+O0tlFYQXBl2+odnKPi4w2r78NBc5xjeambx9spnFixdjQg3IM8WcR
iQycE0xyNN+81XHfqnHd4blsjDwSXWXavVcStkNr/+XeTWYRUc+ZruwXtuhxkYze
Sf7dNXGiFSeUHM9h4ya7b6NnJSFd5t0dCy5oGzuCr+yDZ4XUmFF0sbmZgIn/f3gZ
XHlKYC6SQK5MNyosycdiyA5d9zZbyuAlJQG03RoHnHcAP9Dc1ew91Pq7P8yF1m9/
qS3fuQL39ZeatTXaw2ewh0qpKJ4jjv9cJ2vhsE/zB+4ALtRZh8tSQZXq9EfX7mRB
VXyNWQKV3WKdwrnuWih0hKWbt5DHDAff9Yk2dDLWKMGwsAvgnEzDHNb842m1R0aB
L6KCq9NjRHDEjf8tM7qtj3u1cIiuPhnPQCjY/MiQu12ZIvVS5ljFH4gxQ+6IHdfG
jjxDah2nGN59PRbxYvnKkKj9
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICjzCCAhWgAwIBAgIQXIuZxVqUxdJxVt7NiYDMJjAKBggqhkjOPQQDAzCBiDEL
MAkGA1UEBhMCVVMxEzARBgNVBAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNl
eSBDaXR5MR4wHAYDVQQKExVUaGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMT
JVVTRVJUcnVzdCBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMTAwMjAx
MDAwMDAwWhcNMzgwMTE4MjM1OTU5WjCBiDELMAkGA1UEBhMCVVMxEzARBgNVBAgT
Ck5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNleSBDaXR5MR4wHAYDVQQKExVUaGUg
VVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMTJVVTRVJUcnVzdCBFQ0MgQ2VydGlm
aWNhdGlvbiBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQarFRaqflo
I+d61SRvU8Za2EurxtW20eZzca7dnNYMYf3boIkDuAUU7FfO7l0/4iGzzvfUinng
o4N+LZfQYcTxmdwlkWOrfzCjtHDix6EznPO/LlxTsV+zfTJ/ijTjeXmjQjBAMB0G
A1UdDgQWBBQ64QmG1M8ZwpZ2dEl23OA1xmNjmjAOBgNVHQ8BAf8EBAMCAQYwDwYD
VR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjA2Z6EWCNzklwBBHU6+4WMB
zzuqQhFkoJ2UOQIReVx7Hfpkue4WQrO/isIJxOzksU0CMQDpKmFHjFJKS04YcPbW
RNZu9YO6bVi9JNlWSOrvxKJGgYhqOkbRqZtNyWHa0V1Xahg=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDQTCCAimgAwIBAgITBmyfz5m/jAo54vB4ikPmljZbyjANBgkqhkiG9w0BAQsF
ADA5MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6
b24gUm9vdCBDQSAxMB4XDTE1MDUyNjAwMDAwMFoXDTM4MDExNzAwMDAwMFowOTEL
MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv
b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj
ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM
9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw
IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6
VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L
93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm
jgSubJrIqg0CAwEAAaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMC
AYYwHQYDVR0OBBYEFIQYzIU07LwMlJQuCFmcx7IQTgoIMA0GCSqGSIb3DQEBCwUA
A4IBAQCY8jdaQZChGsV2USggNiMOruYou6r4lK5IpDB/G/wkjUu0yKGX9rbxenDI
U5PMCCjjmCXPI6T53iHTfIUJrU6adTrCC2qJeHZERxhlbI1Bjjt/msv0tadQ1wUs
N+gDS63pYaACbvXy8MWy7Vu33PqUXHeeE6V/Uq2V8viTO96LXFvKWlJbYK8U90vv
o/ufQJVtMVT8QtPHRh8jrdkPSHCa2XV4cdFyQzR1bldZwgJcJmApzyMZFo6IQ6XU
5MsI+yMRQ+hDKXJioaldXgjUkK642M4UwtBV8ob2xJNDd2ZhwLnoQdeXeGADbkpy
rqXRfboQnoZsG4q5WTP468SQvvG5
-----END CERTIFICATE-----
)PEM";

// Fetch a 320x240 map with a pin and hand it to the screen.
inline const char* showMap(double lat, double lon, bool live = false) {
    constexpr size_t kMax = 900 * 1024;
    const int w = live ? mapview::kLiveW : 320, h = live ? mapview::kLiveH : 240;
    mapview::State& m = mapview::st();
    if (!st().mapKey[0]) return "ยังไม่ได้ใส่ key แผนที่ (tg map <key>)";
    if (!live) m.live = false;
    if (m.ready) return "กำลังแสดงแผนที่ก่อนหน้า";
    uint8_t* buf = (uint8_t*)heap_caps_malloc(kMax, MALLOC_CAP_SPIRAM);
    if (!buf) return "หน่วยความจำไม่พอ";
    const String at = String(lon, 6) + "," + String(lat, 6);
    size_t n = 0;
    int code = -1;
    {
        WiFiClientSecure tls;
        tls.setCACert(kMapCa);
        HTTPClient http;
        http.setConnectTimeout(8000);
        http.setTimeout(10000);
        http.useHTTP10(true);  // no chunked encoding: the body ends when the server closes
        if (http.begin(tls, "https://maps.geoapify.com/v1/staticmap?style=osm-bright&format=png"
                            "&width=" + String(w) + "&height=" + String(h) + "&zoom=" + String(mapview::kZoom) +
                                "&center=lonlat:" + at +
                                (live ? String() : "&marker=lonlat:" + at + ";color:%23ff0000;size:42") +  // live: the board draws the dot
                                "&apiKey=" + st().mapKey)) {
            code = http.GET();
            if (code == 200) {
                const int size = http.getSize();  // -1 when the server does not say
                WiFiClient* in = http.getStreamPtr();
                const uint32_t t0 = millis();
                while (n < kMax && (size < 0 || n < (size_t)size) && millis() - t0 < 20000) {
                    const int r = in->read(buf + n, kMax - n);
                    if (r > 0) n += r;
                    else if (!in->connected() && !in->available()) break;
                    else vTaskDelay(pdMS_TO_TICKS(10));
                }
                if (size > 0 && n != (size_t)size) n = 0;
            }
        }
        http.end();
    }
    if (n < 100 || memcmp(buf, "\x89PNG", 4)) {
        heap_caps_free(buf);
        Serial.printf("[Map] failed (%d)\n", code);
        return code == 401 ? "key แผนที่ไม่ถูกต้อง" : "โหลดแผนที่ไม่ได้";
    }
    if (live && !m.live) {  // closed while downloading
        heap_caps_free(buf);
        return "ปิดแผนที่แล้ว";
    }
    m.w = w, m.h = h, m.lat = lat, m.lon = lon;
    m.png = buf;
    m.len = n;
    m.ready = true;
    m.open = true;
    return "แสดงแผนที่ที่โต๊ะแล้ว";
}

// live map: a new picture only when the car nears the edge of the one on screen
inline void liveStep() {
    mapview::State& m = mapview::st();
    static uint32_t tried = 0;
    if (!m.live || m.ready || millis() - tried < 10000) return;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 48 * 1024) return;
    const phone::Gps g = gPhone.gps();
    if (!g.fresh(millis())) return;
    double x, y, cx, cy;
    mapview::toPixel(g.lat, g.lon, x, y);
    mapview::toPixel(m.lat, m.lon, cx, cy);
    if (tried && fabs(x - cx) < 110 && fabs(y - cy) < 80) return;
    tried = millis();
    const char* r = showMap(g.lat, g.lon, true);
    Serial.printf("[Map] live: %s\n", r);
}

inline void task(void*) {
    long long offset = -1;  // -1 = first call: skip what was sent while the board was off
    bool synced = false;
    uint32_t errorAt = 0, mapAt = 0;
    bool live = false;  // a shared live location is being followed
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        State& s = st();
        if (!s.quiet && WiFi.status() == WL_CONNECTED) liveStep();  // needs no bot token, only the map key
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
        const bool edited = u["message"].isNull();  // live location updates come as edits
        JsonObject msg = u[edited ? "edited_message" : "message"];
        const char* text = msg["text"] | "";
        const long long id = msg["chat"]["id"] | 0LL;
        JsonObject loc = msg["location"];
        const char* voice = msg["voice"]["file_id"] | "";
        if (!id || (!text[0] && !voice[0] && loc.isNull())) continue;
        if (edited && loc.isNull()) continue;  // an edited text is not run again
        const String from(id);
        if (!s.chat[0]) {  // not paired yet: only tell the sender the id
            send(from, ("chat id: " + from + "\nพิมพ์ในช่องคำสั่งของบอท: tg chat " + from).c_str());
            continue;
        }
        if (from != s.chat || String(msg["chat"]["type"] | "") != "private") continue;
        if (!loc.isNull()) {
            const double lat = loc["latitude"] | 0.0, lon = loc["longitude"] | 0.0;
            if (!edited) {
                live = !loc["live_period"].isNull();
                send(from, showMap(lat, lon));
                mapAt = millis();
            } else if (live && mapview::active() && millis() - mapAt > 20000) {  // closed on the desk = stop following
                showMap(lat, lon);
                mapAt = millis();
            }
            continue;
        }
        if (voice[0]) {  // intercom: the owner's own voice on the desk speaker
            send(from, playVoice(voice, msg["voice"]["duration"] | 0));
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
        strlcpy(st().mapKey, p.getString("map", "").c_str(), sizeof(st().mapKey));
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
    else if (rest.startsWith("map ")) p.putString("map", rest.substring(4));
    else if (rest == "off") p.clear();
    else ok = false;
    p.end();
    st().token[0] = st().chat[0] = st().mapKey[0] = 0;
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
