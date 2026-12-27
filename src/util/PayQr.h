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

inline bool& locked() { static bool l = false; return l; }  // the QR on screen carries the amount itself

// amount 0 = the owner's plain QR; else the bank's own QR made for exactly that amount
inline String saved(uint32_t amount = 0) {
    Preferences p;
    String s;
    if (p.begin("payqr", true)) {
        const String key = amount ? "a" + String(amount) : String("q");
        s = p.getString(key.c_str(), "");
        p.end();
    }
    return s;
}

// "<QR text>" = the plain QR, "add <amount> <QR text>" = a bank-made QR for that amount, "" = forget all
inline bool save(const String& in) {
    String s = in, key = "q";
    if (s.startsWith("add ")) {
        const int sp = s.indexOf(' ', 4);
        const long amount = s.substring(4, sp).toInt();
        if (sp < 0 || amount <= 0 || amount > 1000000000L) return false;
        key = "a" + String(amount);
        s = s.substring(sp + 1);
    }
    s.trim();
    Preferences p;
    if ((in.length() && !valid(s)) || !p.begin("payqr", false)) return false;
    if (in.length()) p.putString(key.c_str(), s);
    else p.clear();
    p.end();
    return true;
}

inline bool active() { return until() != 0; }  // until Cancel is tapped
inline String commas(uint32_t v) {
    String s(v);
    for (int i = (int)s.length() - 3; i > 0; i -= 3) s = s.substring(0, i) + "," + s.substring(i);
    return s;
}
inline void hide() { until() = 0; }

// A OnePay shop QR (merchant id "mch...") takes the amount as EMV tag 54, written here.
inline bool isShop(const String& q) { return q.indexOf("mch") > 0; }

inline String withAmount(const String& src, uint32_t amount) {
    String out;
    bool added = false;
    for (size_t i = 0; i + 4 <= src.length();) {
        const String tag = src.substring(i, i + 2);
        const int n = src.substring(i + 2, i + 4).toInt();
        if (tag == "63") break;
        const String field = src.substring(i, i + 4 + n);
        i += 4 + n;
        if (tag == "54") continue;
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

// Shop QR: any amount. A personal QR cannot take one: a bank-made QR saved for that amount is used,
// else the plain QR is shown and the payer types the amount.
inline bool show(uint32_t amount) {
    const String plain = saved();
    String q = plain;
    bool isLocked = false;
    if (amount && valid(plain) && isShop(plain)) {
        q = withAmount(plain, amount);
        isLocked = true;
    } else if (amount && valid(saved(amount))) {
        q = saved(amount);
        isLocked = true;
    }
    if (!valid(q)) return false;
    until() = 0;
    locked() = isLocked;
    text() = q;
    amountLak() = amount;
    until() = 1;
    return true;
}

}  // namespace payqr
