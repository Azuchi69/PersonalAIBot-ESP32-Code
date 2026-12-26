#pragma once
// Payment QR (EMVCo, e.g. LAO QR). The account's payload is typed in once on the console and kept in
// flash (NVS): it is never part of the source code.
#include <Arduino.h>
#include <Preferences.h>

namespace payqr {

inline String& text() { static String s; return s; }          // what is on the screen
inline uint32_t& amountLak() { static uint32_t a = 0; return a; }
inline volatile uint32_t& until() { static volatile uint32_t t = 0; return t; }

inline String crc16(const String& s) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < s.length(); i++) {
        c ^= (uint16_t)((uint8_t)s[i]) << 8;
        for (int b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    char h[5];
    snprintf(h, sizeof(h), "%04X", c);
    return String(h);
}

inline bool valid(const String& p) {
    return p.length() > 20 && p.startsWith("000201") && crc16(p.substring(0, p.length() - 4)) == p.substring(p.length() - 4);
}

inline String saved() {
    Preferences p;
    String s;
    if (p.begin("payqr", true)) {
        s = p.getString("q", "");
        p.end();
    }
    return s;
}

inline bool save(const String& s) {
    Preferences p;
    if ((s.length() && !valid(s)) || !p.begin("payqr", false)) return false;
    p.putString("q", s);
    p.end();
    return true;
}

// amount 0 = the saved QR as it is (the payer types the amount)
inline String build(const String& src, uint32_t amount) {
    if (!amount) return src;
    String out;
    bool added = false;
    for (size_t i = 0; i + 4 <= src.length();) {
        const String tag = src.substring(i, i + 2);
        const int n = src.substring(i + 2, i + 4).toInt();
        if (tag == "63") break;
        String field = src.substring(i, i + 4 + n);
        i += 4 + n;
        if (tag == "54") continue;
        if (tag == "01") field = "010212";  // one-time QR with an amount
        out += field;
        if (tag == "53") {
            const String v(amount);
            char len[3];
            snprintf(len, sizeof(len), "%02u", (unsigned)v.length());
            out += String("54") + len + v;
            added = true;
        }
    }
    if (!added) return String();
    out += "6304";
    return out + crc16(out);
}

inline bool active() { return until() && (int32_t)(until() - millis()) > 0; }
inline void hide() { until() = 0; }

inline bool show(uint32_t amount) {
    const String src = saved();
    if (!valid(src)) return false;
    const String q = build(src, amount);
    if (!q.length()) return false;
    until() = 0;
    text() = q;
    amountLak() = amount;
    until() = millis() + 90000;  // closes by itself
    return true;
}

}  // namespace payqr
