/**
 * @file LiveLang.h
 * @brief T212 + 5-language support (th/en/zh/vi/id): interpreter / meeting modes' small rules (host tested):
 *        a language named in any of the 5 languages -> its BCP-47 code for Gemini Live Translate,
 *        its localized name for the screen, and the spoken phrases that end a mode in all 5 languages.
 * @see wiki/11-Data-Tools-and-Cards.md (live_translate, meeting_notes) · AgentLiveModes.cpp
 */

#pragma once

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "UiLang.h"

namespace livelang {

struct Lang {
    const char* code;        // what translationConfig.targetLanguageCode takes
    const char* th;          // Thai name
    const char* en;          // English name (lower case, also accepted from the model)
    const char* transcribe;  // T214: inputAudioTranscription.languageCodes of transcribe-live ("" = detect)
    const char* zh;          // Simplified Chinese name (GB2312 L1)
    const char* vi;          // Vietnamese name
    const char* id;          // Indonesian name
};

inline const Lang* table(size_t& n) {
    // transcribe-live's codes are BCP-47 with a region (its docs list them; Chinese is cmn-Hans-CN)
    static const Lang kLangs[] = {
        {"th", "ไทย", "thai", "th-TH", "泰语", "Thái", "Thailand"},
        {"en", "อังกฤษ", "english", "en-US", "英语", "Anh", "Inggris"},
        {"ja", "ญี่ปุ่น", "japanese", "ja-JP", "日语", "Nhật", "Jepang"},
        {"zh", "จีน", "chinese", "cmn-Hans-CN", "中文", "Trung", "Mandarin"},
        {"ko", "เกาหลี", "korean", "ko-KR", "韩语", "Hàn", "Korea"},
        {"fr", "ฝรั่งเศส", "french", "fr-FR", "法语", "Pháp", "Prancis"},
        {"de", "เยอรมัน", "german", "de-DE", "德语", "Đức", "Jerman"},
        {"es", "สเปน", "spanish", "es-US", "西语", "Tây Ban Nha", "Spanyol"},
        {"it", "อิตาลี", "italian", "it-IT", "意语", "Ý", "Italia"},
        {"pt", "โปรตุเกส", "portuguese", "pt-BR", "葡语", "Bồ Đào Nha", "Portugis"},
        {"ru", "รัสเซีย", "russian", "ru-RU", "俄语", "Nga", "Rusia"},
        {"vi", "เวียดนาม", "vietnamese", "vi-VN", "越南语", "Việt", "Vietnam"},
        {"lo", "ลาว", "lao", "", "老挝语", "Lào", "Laos"},
        {"my", "พม่า", "burmese", "my-MM", "缅甸语", "Miến Điện", "Myanmar"},
        {"km", "เขมร", "khmer", "km-KH", "高棉语", "Khmer", "Khmer"},
        {"ms", "มาเลย์", "malay", "ms-MY", "马来语", "Mã Lai", "Melayu"},
        {"id", "อินโดนีเซีย", "indonesian", "id-ID", "印尼语", "Indonesia", "Indonesia"},
        {"fil", "ฟิลิปปินส์", "filipino", "fil-PH", "菲语", "Philippines", "Filipina"},
        {"hi", "ฮินดี", "hindi", "hi-IN", "印地语", "Hindi", "Hindi"},
        {"ar", "อาหรับ", "arabic", "ar-EG", "阿拉伯语", "Ả Rập", "Arab"},
        {"tr", "ตุรกี", "turkish", "tr-TR", "土耳其语", "Thổ Nhĩ Kỳ", "Turki"},
        {"nl", "ดัตช์", "dutch", "nl-NL", "荷兰语", "Hà Lan", "Belanda"},
        {"bn", "เบงกาลี", "bengali", "bn-BD", "孟加拉语", "Bengal", "Bengali"},
    };
    n = sizeof(kLangs) / sizeof(kLangs[0]);
    return kLangs;
}

inline std::string lower(const char* s) {
    std::string out;
    for (; s && *s; s++) out += (char)tolower((unsigned char)*s);
    return out;
}

/** "ja", "JA", "ja-JP", "ญี่ปุ่น", "Japanese", "日语", "tiếng nhật", "bahasa jepang" -> the entry; nullptr = not known. */
inline const Lang* find(const char* name) {
    if (!name || !*name) return nullptr;
    std::string s = lower(name);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    size_t n;
    const Lang* t = table(n);
    const size_t dash = s.find_first_of("-_");
    const std::string base = dash == std::string::npos ? s : s.substr(0, dash);
    for (size_t i = 0; i < n; i++) {
        if (base == t[i].code || s == t[i].en) return &t[i];
    }
    if (s == "cn" || s == "mandarin" || s.find("汉语") != std::string::npos || s.find("普通话") != std::string::npos ||
        s.find("华语") != std::string::npos)
        return find("zh");
    if (s == "jp") return find("ja");
    if (s == "kr") return find("ko");
    if (s == "vn") return find("vi");
    if (s == "indo" || s.find("bahasa indonesia") != std::string::npos) return find("id");
    for (size_t i = 0; i < n; i++) {
        if (s.find(t[i].th) != std::string::npos || s.find(t[i].zh) != std::string::npos ||
            s.find(lower(t[i].id)) != std::string::npos || s.find(lower(t[i].vi)) != std::string::npos) {
            return &t[i];
        }
    }
    return nullptr;
}

/** Localized display name for a code in UI language `ui` (English capitalized when `ui == En`). */
inline const char* label(const char* code, uilang::Lang ui) {
    const Lang* l = find(code);
    if (!l) return code ? code : "";
    switch (ui) {
        case uilang::Lang::Zh: return l->zh;
        case uilang::Lang::Vi: return l->vi;
        case uilang::Lang::Id: return l->id;
        case uilang::Lang::En: {
            static const char* const kEnCap[] = {
                "Thai",       "English",    "Japanese", "Chinese",  "Korean", "French",     "German",   "Spanish",
                "Italian",    "Portuguese", "Russian",  "Vietnam",  "Lao",    "Burmese",    "Khmer",    "Malay",
                "Indonesian", "Filipino",   "Hindi",    "Arabic",   "Turkish","Dutch",      "Bengali",
            };
            size_t n;
            const Lang* base = table(n);
            const size_t idx = (size_t)(l - base);
            return idx < sizeof(kEnCap) / sizeof(kEnCap[0]) ? kEnCap[idx] : l->en;
        }
        default: return l->th;
    }
}

/** Localized name in the currently active UI language (defaults to Thai -> backward compatible). */
inline const char* label(const char* code) { return label(code, uilang::current()); }

/**
 * What the user said (a transcript) asks to end the mode: phrases compared without spaces in all 5 languages.
 * meeting = the meeting notes' phrases, else the interpreter's.
 */
inline bool stopWord(const char* heard, bool meeting) {
    if (!heard || !*heard) return false;
    std::string s;
    for (const char* p = heard; *p; p++) {
        if (*p != ' ' && *p != '\n' && *p != '\t') s += (char)tolower((unsigned char)*p);
    }
    static const char* const kTranslate[] = {
        // Thai
        "หยุดแปล", "เลิกแปล", "ปิดโหมดแปล", "ปิดโหมดล่าม", "ปิดโหมดภาษา", "ปิดโหมดการแปล", "ปิดโหมดแล้วไปภาษา",
        "ออกจากโหมดแปล", "ปิดล่าม", "หยุดล่าม", "หยุดการแปล", "จบการแปล", "ปิดการแปล", "ออกจากโหมดล่าม",
        // English
        "stoptranslat", "stopinterpret", "stopthetranslat", "turnoffthemode", "turnofftranslat",
        "turnoffthetranslat", "exittranslat", "endtranslat",
        // Chinese
        "停止翻译", "关闭翻译", "退出翻译", "结束翻译", "停止同声传译", "关闭翻译模式", "退出翻译模式",
        // Vietnamese
        "dừngdịch", "ngừngdịch", "tắtdịch", "tắtphiêndịch", "thoátchếđộdịch", "kếtthúcdịch", "dừngphiêndịch",
        // Indonesian
        "berhentimenerjemahkan", "berhentiterjemah", "matikannterjemahan", "matikanterjemahan", "keluarmodeterjemahan",
        "stopterjemahan", "hentikanterjemahan",
        nullptr};
    static const char* const kMeeting[] = {
        // Thai
        "จบการประชุม", "จบประชุม", "หยุดจด", "เลิกจด", "หยุดบันทึก", "จบการบันทึก", "เลิกบันทึก",
        // English
        "stoprecording", "stoptranscrib", "endmeeting", "endthemeeting", "stopmeetingnotes",
        // Chinese
        "结束会议", "停止记录", "停止录音", "结束记录", "停止会议记录",
        // Vietnamese
        "kếtthúccuộchọp", "dừngghichép", "dừngghiâm", "ngừngghiâm", "kếtthúcghichép",
        // Indonesian
        "akhirirapat", "selesairapat", "berhentimerekam", "berhentimencatat", "hentikanrekaman",
        nullptr};
    for (const char* const* w = meeting ? kMeeting : kTranslate; *w; w++) {
        if (s.find(*w) != std::string::npos) return true;
    }
    return false;
}

/**
 * T247: the interpreter heard a short "หยุดแปล" as "หยุดแป๊บ" - ends the mode only when it is the entire heard piece.
 */
inline bool stopWordAlone(const char* piece) {
    if (!piece) return false;
    std::string s;
    for (const char* p = piece; *p; p++) {
        if (*p != ' ' && *p != '\n' && *p != '\t' && *p != '.' && *p != '!' && *p != '?' && *p != ',') s += *p;
    }
    static const char* const kAlone[] = {"หยุดแป๊บ", "หยุดแปป", "หยุดแป๊ป", "หยุดแปบ", "หยุดแป้บ", nullptr};
    for (const char* const* w = kAlone; *w; w++) {
        if (s == *w) return true;
    }
    return false;
}

/**
 * T251: assistant's reply claims it turned the interpreter on without calling live_translate (supported in all 5 langs).
 */
inline bool claimsInterpreterOn(const char* reply, std::string& target, std::string& from) {
    target.clear();
    from.clear();
    if (!reply || !*reply) return false;
    std::string s;
    for (const char* p = reply; *p; p++) {
        if (*p != ' ' && *p != '\n' && *p != '\t') s += (char)tolower((unsigned char)*p);
    }
    if (s.find("ไม่") != std::string::npos || s.find("not") != std::string::npos ||
        s.find("n't") != std::string::npos || s.find("无法") != std::string::npos ||
        s.find("没有") != std::string::npos || s.find("không") != std::string::npos ||
        s.find("tidak") != std::string::npos || s.find("belum") != std::string::npos) {
        return false;
    }
    static const char* const kThai[] = {"เปิดโหมดแปล", "เปิดโหมดล่าม", "เปิดโหมดการแปล", "เปิดล่าม", "เปิดการแปล",
                                        "เปิดตัวแปล", "เปิดระบบแปล", nullptr};
    static const char* const kOther[] = {
        // English
        "interpreterison", "interpretermodeison", "translationmodeison", "interpreterisnowon", "translationisnowon",
        "turnedontheinterpreter", "turnedoninterpreter", "turnedonthetranslat", "turnedontranslat",
        "switchedontheinterpreter", "startedtheinterpreter",
        // Chinese
        "已开启翻译模式", "翻译模式已开启", "已打开翻译模式", "开启了翻译模式",
        // Vietnamese
        "đãbậtchếđộphiêndịch", "đãbậtchếđộdịch", "chếđộphiêndịchđãbật", "chếđộdịchđãbật",
        // Indonesian
        "modeterjemahansudahaktif", "modepenerjemahaktif", "mengaktifkanmodeterjemahan", "terjemahanlangsungaktif",
        nullptr};
    size_t at = std::string::npos, end = 0;
    for (const char* const* w = kThai; *w; w++) {
        const size_t i = s.find(*w);
        if (i == std::string::npos || i >= at) continue;
        size_t done = s.find("แล้ว", i);
        const size_t tidy = s.find("เรียบร้อย", i);
        if (tidy < done) done = tidy;
        if (done == std::string::npos || done - i > 240) continue;
        const std::string between = s.substr(i, done - i);
        if (between.find("ไหม") != std::string::npos || between.find("มั้ย") != std::string::npos ||
            between.find('?') != std::string::npos) {
            continue;
        }
        at = i;
        end = i + strlen(*w);
    }
    for (const char* const* w = kOther; *w; w++) {
        const size_t i = s.find(*w);
        if (i != std::string::npos && i < at) {
            at = i;
            end = i;
        }
    }
    if (at == std::string::npos) return false;
    size_t n;
    const Lang* t = table(n);
    const std::string tail = s.substr(at == end ? 0 : (at > 90 ? at - 90 : 0));
    const char* defaultFrom = uilang::id(uilang::current());
    for (size_t i = 0; i < n && target.empty(); i++) {
        const std::string into[] = {
            std::string("เป็นภาษา") + t[i].th,
            std::string("into") + t[i].en,
            std::string("to") + t[i].en,
            std::string("翻译成") + t[i].zh,
            std::string("译成") + t[i].zh,
            std::string("sangtiếng") + lower(t[i].vi),
            std::string("kebahasa") + lower(t[i].id),
        };
        for (const std::string& k : into) {
            if (tail.find(k) != std::string::npos) {
                target = t[i].code;
                break;
            }
        }
    }
    for (size_t i = 0; i < n; i++) {
        if (target == t[i].code) continue;
        const bool hit = tail.find(std::string("ภาษา") + t[i].th) != std::string::npos ||
                         tail.find(t[i].en) != std::string::npos ||
                         tail.find(t[i].zh) != std::string::npos ||
                         tail.find(std::string("tiếng") + lower(t[i].vi)) != std::string::npos ||
                         tail.find(std::string("bahasa") + lower(t[i].id)) != std::string::npos;
        if (!hit) continue;
        if (target.empty() && strcmp(t[i].code, defaultFrom) != 0) {
            target = t[i].code;
        } else if (from.empty()) {
            from = t[i].code;
        }
    }
    return true;
}

/**
 * T272 + 5-language support: setup-time system instruction for gemini-4-live-translate.
 * Keeps brand/product/people/ticker names intact and applies polite register per target language.
 */
inline int translateInstruction(char* out, size_t size, const char* target, int gender) {
    const char* extra = "";
    if (target && !strcmp(target, "th")) {
        extra = gender == 0 ? " In Thai, end sentences with the polite particle \"ค่ะ\" (\"คะ\" in questions)."
                            : (gender == 1 ? " In Thai, end sentences with the polite particle \"ครับ\"." : "");
    } else if (target && !strcmp(target, "zh")) {
        extra = " In Chinese, use natural, polite standard Mandarin (普通话).";
    } else if (target && !strcmp(target, "vi")) {
        extra = " In Vietnamese, use natural, polite standard Vietnamese.";
    } else if (target && !strcmp(target, "id")) {
        extra = " In Indonesian, use natural, polite standard Bahasa Indonesia.";
    }
    return snprintf(out, size,
                    "Only translate what you hear; never answer it or add words of your own. Keep brand, product, "
                    "company and people's names, ticker symbols and technical terms in their original form (e.g. "
                    "iPhone, Google, XAUUSD, RSI) - never translate or transliterate them. Use a polite, natural "
                    "spoken register.%s",
                    extra);
}

}  // namespace livelang
