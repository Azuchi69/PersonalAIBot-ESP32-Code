/**
 * @file EmotionCue.h
 * @brief The eyes follow what the assistant says across all 5 languages (th/en/zh/vi/id) (T140, host tested)
 *
 * set_expression is no longer declared to the model: 3.8 Live sometimes wrote the call as text and said
 * "set_expression{emotion:thinking}" out loud (T138/T140) - spoken audio cannot be taken back. The board picks
 * the expression from words in the reply instead. The first group in the table that matches wins (specific first).
 */

#pragma once

#include <string.h>

#include "../ui/Emotion.h"

namespace emotioncue {

struct Cue {
    Emotion emotion;
    const char* const* words;  // nullptr-terminated, UTF-8 / lower-case ASCII
};

inline const Cue* cues() {
    static const char* const kSleepy[] = {
        "ฝันดี", "ราตรีสวัสดิ์", "ง่วง",
        "good night", "sweet dreams", "sleepy",
        "晚安", "好梦", "困了",
        "chúc ngủ ngon", "ngủ ngon", "buồn ngủ",
        "selamat tidur", "mimpi indah", "mengantuk",
        nullptr};
    static const char* const kLove[] = {
        "รัก", "คิดถึง",
        "love", "miss you",
        "爱你", "喜欢你", "想你",
        "yêu bạn", "nhớ bạn", "thương",
        "sayang", "cinta", "rindu",
        nullptr};
    static const char* const kSad[] = {
        "เสียใจ", "เศร้า", "น่าเสียดาย",
        "sorry to hear", "sad", "unfortunately",
        "难过", "遗憾", "伤心",
        "rất tiếc", "buồn", "đáng tiếc",
        "turut sedih", "sedih", "sayang sekali",
        nullptr};
    static const char* const kWorried[] = {
        "ขอโทษ", "ขออภัย", "ระวัง", "อันตราย", "น่าเป็นห่วง", "ไม่สำเร็จ",
        "sorry", "apologize", "careful", "danger", "warning",
        "抱歉", "对不起", "小心", "危险", "注意安全",
        "xin lỗi", "cẩn thận", "nguy hiểm", "cảnh báo",
        "maaf", "hati-hati", "bahaya", "peringatan",
        nullptr};
    static const char* const kAngry[] = {
        "โกรธ", "โมโห",
        "angry", "furious",
        "生气", "愤怒",
        "tức giận", "giận",
        "marah", "kesal",
        nullptr};
    static const char* const kSurprised[] = {
        "ว้าว", "โอ้โห", "จริงเหรอ", "จริงหรอ", "ไม่น่าเชื่อ",
        "wow", "unbelievable", "amazing", "really?",
        "哇", "真的吗", "太惊人", "不可思议",
        "ồ", "thật sao", "không thể tin", "kinh ngạc",
        "wah", "benarkah", "luar biasa", "mengejutkan",
        nullptr};
    static const char* const kExcited[] = {
        "สุดยอด", "เยี่ยม", "ยินดีด้วย", "เย้",
        "awesome", "great", "congratulations", "yay", "fantastic",
        "太棒了", "恭喜", "厉害", "非常好",
        "tuyệt vời", "chúc mừng", "xuất sắc",
        "keren", "hebat", "selamat", "mantap",
        nullptr};
    static const char* const kShy[] = {
        "เขิน", "อายจัง",
        "blush", "embarrassed",
        "害羞", "不好意思",
        "ngại quá", "xấu hổ",
        "malu", "tersipu",
        nullptr};
    static const char* const kWink[] = {
        "ล้อเล่น", "แอบบอก",
        "just kidding", "joking",
        "开玩笑", "逗你",
        "đùa thôi", "nói đùa",
        "bercanda", "canda",
        nullptr};
    static const char* const kConfused[] = {
        "ไม่แน่ใจ", "งง", "ไม่เข้าใจ",
        "not sure", "confused", "don't understand",
        "不确定", "不太明白", "搞不懂",
        "không chắc", "không hiểu", "bối rối",
        "kurang yakin", "bingung", "tidak mengerti",
        nullptr};
    static const char* const kThinking[] = {
        "ขอเช็ค", "ขอดู", "ขอคิด", "แป๊บนึง", "สักครู่",
        "let me check", "one moment", "checking", "hang on",
        "查一下", "请稍等", "稍等", "我看一下",
        "để tôi kiểm tra", "chờ chút", "đợi một chút", "đang kiểm tra",
        "sebentar", "saya cek", "tunggu sebentar", "sedang memeriksa",
        nullptr};
    static const char* const kCurious[] = {
        "น่าสนใจ", "อยากรู้",
        "interesting", "curious",
        "有趣", "有意思", "好奇",
        "thú vị", "tò mò",
        "menarik", "penasaran",
        nullptr};
    static const char* const kHappy[] = {
        "ขอบคุณ", "ยินดี", "ดีใจ", "สวัสดี", "ได้เลย", "ฮ่าๆ", "555", "สนุก",
        "thank", "hello", "happy", "glad", "haha", "welcome",
        "谢谢", "你好", "开心", "高兴", "哈哈", "没问题", "不客气",
        "cảm ơn", "xin chào", "chào bạn", "vui", "haha", "không có gì",
        "terima kasih", "halo", "senang", "sama-sama", "siap",
        nullptr};
    static const Cue kCues[] = {
        {Emotion::Sleepy, kSleepy},     {Emotion::Love, kLove},         {Emotion::Sad, kSad},
        {Emotion::Worried, kWorried},   {Emotion::Angry, kAngry},       {Emotion::Surprised, kSurprised},
        {Emotion::Excited, kExcited},   {Emotion::Shy, kShy},           {Emotion::Wink, kWink},
        {Emotion::Confused, kConfused}, {Emotion::Thinking, kThinking}, {Emotion::Curious, kCurious},
        {Emotion::Happy, kHappy},       {Emotion::Neutral, nullptr},
    };
    return kCues;
}

/** The expression for a piece of the reply; false = nothing in it (keep the eyes as they are). */
inline bool find(const char* text, Emotion& out) {
    if (!text || !*text) return false;
    for (const Cue* c = cues(); c->words; c++) {
        for (const char* const* w = c->words; *w; w++) {
            if (strstr(text, *w)) {
                out = c->emotion;
                return true;
            }
        }
    }
    return false;
}

}  // namespace emotioncue
