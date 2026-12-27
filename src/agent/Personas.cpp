/**
 * @file Personas.cpp
 * @brief Voice / personality / profile tables
 */

#include "Personas.h"

#include <ctype.h>
#include <string.h>

namespace persona {

const VoiceInfo kVoices[] = {
    {"Zephyr", "Bright", "สดใส", kFemale},
    {"Puck", "Upbeat", "ร่าเริง", kMale},
    {"Charon", "Informative", "ชัดเจน ให้ข้อมูล", kMale},
    {"Kore", "Firm", "หนักแน่น", kFemale},
    {"Fenrir", "Excitable", "ตื่นเต้น มีพลัง", kMale},
    {"Leda", "Youthful", "อ่อนวัย", kFemale},
    {"Orus", "Firm", "หนักแน่น", kMale},
    {"Aoede", "Breezy", "สบายๆ โปร่ง", kFemale},
    {"Callirrhoe", "Easy-going", "สบายๆ", kFemale},
    {"Autonoe", "Bright", "สดใส", kFemale},
    {"Enceladus", "Breathy", "นุ่ม มีลมหายใจ", kMale},
    {"Iapetus", "Clear", "ชัดใส", kMale},
    {"Umbriel", "Easy-going", "สบายๆ", kMale},
    {"Algieba", "Smooth", "นุ่มนวล", kMale},
    {"Despina", "Smooth", "นุ่มนวล", kFemale},
    {"Erinome", "Clear", "ชัดใส", kFemale},
    {"Algenib", "Gravelly", "ทุ้มแหบ", kMale},
    {"Rasalgethi", "Informative", "ให้ข้อมูล", kMale},
    {"Laomedeia", "Upbeat", "ร่าเริง", kFemale},
    {"Achernar", "Soft", "นุ่มเบา", kFemale},
    {"Alnilam", "Firm", "หนักแน่น", kMale},
    {"Schedar", "Even", "เรียบ สม่ำเสมอ", kMale},
    {"Gacrux", "Mature", "เป็นผู้ใหญ่", kFemale},
    {"Pulcherrima", "Forward", "มั่นใจ ตรงไปตรงมา", kFemale},
    {"Achird", "Friendly", "เป็นมิตร", kMale},
    {"Zubenelgenubi", "Casual", "เป็นกันเอง", kMale},
    {"Vindemiatrix", "Gentle", "อ่อนโยน", kFemale},
    {"Sadachbia", "Lively", "มีชีวิตชีวา", kMale},
    {"Sadaltager", "Knowledgeable", "รอบรู้", kMale},
    {"Sulafat", "Warm", "อบอุ่น", kFemale},
};
const size_t kVoiceCount = sizeof(kVoices) / sizeof(kVoices[0]);

const Personality kPersonalities[] = {
    {"friendly", "เพื่อนสนิทร่าเริง",
     "เป็นเพื่อนสนิทที่ร่าเริง อบอุ่น เป็นกันเอง ชวนคุยต่อได้ มีอารมณ์ขันเล็กน้อย"},
    {"secretary", "เลขาฯ มืออาชีพ",
     "เป็นเลขาฯ มืออาชีพ สุภาพ กระชับ ตรงประเด็น เก่งเรื่องนัดหมาย งาน และการเตือนความจำ"},
    {"caring", "พี่เลี้ยงใจดี",
     "อ่อนโยน ใส่ใจความรู้สึก ให้กำลังใจ ถามไถ่สุขภาพและความเป็นอยู่อย่างจริงใจ"},
    {"funny", "สายฮา",
     "ขี้เล่น มีมุกและแซวเบาๆ ผ่านการเลือกใช้คำพูดโดยคงเนื้อเสียงปกติตามโปรไฟล์ (ห้ามดัดเสียง) แต่จริงจังและช่วยเต็มที่เมื่อผู้ใช้ต้องการความช่วยเหลือ"},
    {"tutor", "ติวเตอร์",
     "อธิบายเป็นขั้นตอนเข้าใจง่าย ยกตัวอย่าง ชวนคิด และเช็กความเข้าใจสั้นๆ"},
    {"calm", "ปราชญ์สุขุม",
     "ใจเย็น สุขุม พูดอย่างมีหลักการ ให้มุมมองลึกซึ้งแต่สั้น"},
    {"cute", "น้องน่ารัก",
     "สดใส น่ารัก ขี้อ้อนนิดๆ พูดหวานเป็นกันเองโดยคงเนื้อเสียงปกติตามโปรไฟล์ (ห้ามบีบ/ดัดเสียง) และแสดงอารมณ์ผ่านสีหน้าบ่อยๆ"},
};
const size_t kPersonalityCount = sizeof(kPersonalities) / sizeof(kPersonalities[0]);

const EyeColor kEyeColors[] = {
    {"cyan", "ฟ้าไซเบอร์", 40, 220, 255},  {"white", "ขาว", 255, 255, 255},
    {"pink", "ชมพู", 255, 120, 190},        {"green", "เขียวมิ้นต์", 80, 255, 150},
    {"amber", "เหลืองอำพัน", 255, 185, 40}, {"purple", "ม่วง", 175, 125, 255},
    {"orange", "ส้ม", 255, 125, 45},        {"blue", "น้ำเงิน", 70, 140, 255},
};
const size_t kEyeColorCount = sizeof(kEyeColors) / sizeof(kEyeColors[0]);

const Profile kProfiles[] = {
    {"khaimuk", "ไข่มุก", "Aoede", kFemale, "friendly", 0, "เพื่อนร่าเริง เสียงสบายๆ"},
    {"phum", "ภูมิ", "Puck", kMale, "friendly", 3, "เพื่อนชายร่าเริง เสียงสดใส"},
    {"lina", "ลีน่า", "Kore", kFemale, "secretary", 1, "เลขาฯ มืออาชีพ เสียงหนักแน่น"},
    {"thanwa", "ธันวา", "Charon", kMale, "calm", 4, "ผู้ช่วยสุขุม เสียงชัดเจน"},
    {"maprang", "มะปราง", "Leda", kFemale, "cute", 2, "น้องน่ารัก เสียงอ่อนวัย"},
    {"om", "โอม", "Fenrir", kMale, "funny", 6, "สายฮา เสียงมีพลัง"},
    {"nam", "น้ำ", "Sulafat", kFemale, "caring", 5, "พี่เลี้ยงใจดี เสียงอบอุ่น"},
    {"kru", "ครูเก่ง", "Sadaltager", kMale, "tutor", 7, "ติวเตอร์ เสียงรอบรู้"},
};
const size_t kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

namespace {
bool equalsIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == *b;
}
}  // namespace

const VoiceInfo* findVoice(const char* name) {
    for (size_t i = 0; i < kVoiceCount; i++) {
        if (equalsIgnoreCase(kVoices[i].name, name)) return &kVoices[i];
    }
    return nullptr;
}

int findPersonality(const char* s) {
    for (size_t i = 0; i < kPersonalityCount; i++) {
        if (equalsIgnoreCase(kPersonalities[i].id, s) || (s && strcmp(kPersonalities[i].nameTh, s) == 0)) {
            return (int)i;
        }
    }
    return -1;
}

const Profile* findProfile(const char* s) {
    if (!s || !*s) return nullptr;
    for (size_t i = 0; i < kProfileCount; i++) {
        if (equalsIgnoreCase(kProfiles[i].id, s) || strcmp(kProfiles[i].agentName, s) == 0) return &kProfiles[i];
    }
    // "น้องมะปราง", "คุณลีน่า": accept when the profile name is contained in the request
    for (size_t i = 0; i < kProfileCount; i++) {
        if (strlen(kProfiles[i].agentName) >= 6 && strstr(s, kProfiles[i].agentName)) return &kProfiles[i];
    }
    return nullptr;
}

int findEyeColor(const char* s) {
    for (size_t i = 0; i < kEyeColorCount; i++) {
        if (equalsIgnoreCase(kEyeColors[i].id, s) || (s && strcmp(kEyeColors[i].nameTh, s) == 0)) return (int)i;
    }
    return -1;
}

Gender parseGender(const char* s) {
    if (s && !strcmp(s, "none")) return kNoParticle;
    if (!s) return kNeutral;
    if (equalsIgnoreCase(s, "female") || equalsIgnoreCase(s, "f") || strstr(s, "หญิง") || strstr(s, "女") ||
        strstr(s, "nữ") || strstr(s, "Nữ") || strstr(s, "wanita") || strstr(s, "perempuan"))
        return kFemale;
    if (equalsIgnoreCase(s, "male") || equalsIgnoreCase(s, "m") || strstr(s, "ชาย") || strstr(s, "男") ||
        strstr(s, "nam") || strstr(s, "Nam") || strstr(s, "pria") || strstr(s, "laki"))
        return kMale;
    return kNeutral;
}

const char* genderId(Gender g) {
    switch (g) {
        case kFemale: return "female";
        case kMale: return "male";
        case kNoParticle: return "none";
        default: return "neutral";
    }
}

const char* genderNameTh(Gender g) {
    switch (g) {
        case kFemale: return "หญิง (ค่ะ)";
        case kMale: return "ชาย (ครับ)";
        case kNoParticle: return "ไม่พูดคำลงท้าย";
        default: return "กลาง";
    }
}

const char* genderName(Gender g, uilang::Lang l) {
    switch (g) {
        case kNoParticle: return uilang::pick(l, "ไม่พูดคำลงท้าย", "No particles", "不加语气词", "Không từ đệm", "Tanpa partikel");
        case kFemale: return uilang::pick(l, "หญิง (ค่ะ)", "Female", "女声", "Nữ", "Wanita");
        case kMale: return uilang::pick(l, "ชาย (ครับ)", "Male", "男声", "Nam", "Pria");
        default: return uilang::pick(l, "กลาง", "Neutral", "中性", "Trung tính", "Netral");
    }
}

const char* voiceStyle(const VoiceInfo& v, uilang::Lang l) {
    if (l == uilang::Lang::Th) return v.styleTh;
    if (l == uilang::Lang::En) return v.styleEn;
    // Map the 18 unique English style tags to zh / vi / id
    struct Map { const char* en; const char* zh; const char* vi; const char* id; };
    static const Map kStyles[] = {
        {"Bright", "明亮", "Tươi sáng", "Cerah"},
        {"Upbeat", "欢快", "Vui tươi", "Ceria"},
        {"Informative", "清晰详尽", "Rõ ràng", "Informatif"},
        {"Firm", "沉稳有力", "Mạnh mẽ", "Tegas"},
        {"Excitable", "充满活力", "Năng động", "Bersemangat"},
        {"Youthful", "年轻活泼", "Trẻ trung", "Muda"},
        {"Breezy", "轻松自然", "Thoải mái", "Santai"},
        {"Easy-going", "随和自然", "Dễ chịu", "Ramah"},
        {"Breathy", "柔和气声", "Nhẹ nhàng", "Lembut"},
        {"Clear", "清脆清晰", "Trong trẻo", "Jernih"},
        {"Smooth", "顺滑柔和", "Mượt mà", "Halus"},
        {"Gravelly", "低沉磁性", "Trầm ấm", "Berat"},
        {"Soft", "温柔轻柔", "Dịu nhẹ", "Lembut"},
        {"Even", "平稳均匀", "Điềm tĩnh", "Stabil"},
        {"Mature", "成熟稳重", "Chín chắn", "Dewasa"},
        {"Forward", "自信直率", "Tự tin", "Percaya diri"},
        {"Friendly", "友善亲切", "Thân thiện", "Akrab"},
        {"Casual", "日常随性", "Tự nhiên", "Kasual"},
        {"Gentle", "温和体贴", "Ôn hòa", "Ramah"},
        {"Lively", "生动活泼", "Sống động", "Hidup"},
        {"Knowledgeable", "博学专业", "Hiểu biết", "Berwawasan"},
        {"Warm", "温暖亲切", "Ấm áp", "Hangat"},
    };
    for (const Map& m : kStyles) {
        if (!strcmp(v.styleEn, m.en)) return l == uilang::Lang::Zh ? m.zh : (l == uilang::Lang::Vi ? m.vi : m.id);
    }
    return v.styleEn;
}

const char* personalityName(size_t index, uilang::Lang l) {
    const size_t i = index % kPersonalityCount;
    if (l == uilang::Lang::Th) return kPersonalities[i].nameTh;
    static const char* const kNames[7][4] = {
        {"Cheerful Friend", "开朗好友", "Bạn thân vui vẻ", "Teman Ceria"},
        {"Pro Secretary", "专业秘书", "Thư ký chuyên nghiệp", "Sekretaris Pro"},
        {"Caring Mentor", "贴心伙伴", "Người chăm sóc", "Pendamping Hangat"},
        {"Witty & Funny", "幽默风趣", "Hài hước vui tính", "Humoris & Seru"},
        {"Patient Tutor", "耐心导师", "Gia sư tận tâm", "Tutor Sabar"},
        {"Calm Sage", "沉稳智者", "Điềm tĩnh sâu sắc", "Bijaksana & Tenang"},
        {"Sweet & Cute", "甜美可爱", "Dễ thương ngọt ngào", "Manis & Ceria"},
    };
    return kNames[i][(size_t)l - 1];
}

const char* personalityPrompt(size_t index, uilang::Lang l) {
    const size_t i = index % kPersonalityCount;
    if (l == uilang::Lang::Th) return kPersonalities[i].prompt;
    static const char* const kPrompts[7][4] = {
        {"Warm, cheerful close friend; conversational with light humor.",
         "像开朗热情的好朋友，亲切自然，带有一点轻松幽默，善于接话。",
         "Như người bạn thân vui vẻ, ấm áp, thân thiện, hài hước nhẹ nhàng và dễ trò chuyện.",
         "Seperti sahabat dekat yang ceria, hangat, ramah, dengan sedikit humor ringan."},
        {"Professional secretary: polite, concise, to the point, great with schedules and reminders.",
         "专业秘书风格：礼貌、简洁、直击重点，擅长日程安排、工作和提醒。",
         "Phong cách thư ký chuyên nghiệp: lịch sự, súc tích, đúng trọng tâm, giỏi lịch hẹn và nhắc nhở.",
         "Gaya sekretaris profesional: sopan, ringkas, tepat sasaran, ahli jadwal dan pengingat."},
        {"Gentle, empathetic, encouraging; genuinely cares about the user's well-being.",
         "温柔体贴，关心用户情绪与健康，给予真诚的鼓励与关怀。",
         "Dịu dàng, quan tâm cảm xúc, luôn động viên và hỏi thăm sức khỏe chân thành.",
         "Lembut, penuh empati, memberi semangat, dan tulus peduli pada kesehatan pengguna."},
        {"Playful and witty through word choice while keeping your natural voice steady (never put on a silly voice); serious and helpful when needed.",
         "风趣幽默，通过用词展现俏皮感（保持本音自然稳定，不要刻意变声），需要帮忙时认真可靠。",
         "Hóm hỉnh vui vẻ qua cách dùng từ (giữ nguyên chất giọng tự nhiên, không giả giọng), nghiêm túc khi cần hỗ trợ.",
         "Jenaka lewat pilihan kata sambil menjaga warna suara alami tetap stabil (jangan mengubah suara); serius saat membantu."},
        {"Clear step-by-step explanations with examples; encourages thinking and checks understanding briefly.",
         "循序渐进地清晰讲解，善于举例说明，启发思考并简短确认理解。",
         "Giải thích từng bước dễ hiểu, đưa ví dụ cụ thể, gợi mở tư duy và kiểm tra ngắn gọn.",
         "Menjelaskan langkah demi langkah dengan contoh nyata, mengajak berpikir dan mengecek pemahaman secara singkat."},
        {"Calm, composed, principled; offers thoughtful, concise perspectives.",
         "冷静沉稳、条理清晰，提供深刻而精炼的见解。",
         "Điềm tĩnh, sâu sắc, nói chuyện có nguyên tắc và góc nhìn ngắn gọn.",
         "Tenang, bijaksana, berbicara terstruktur dengan sudut pandang mendalam namun ringkas."},
        {"Bright, sweet, and affectionate through warm wording while keeping your natural voice steady (never pitch-shift or squeeze your voice).",
         "活泼可爱、亲切甜美，通过温暖措辞表达亲近感（保持本音自然稳定，不要捏嗓或变声）。",
         "Tươi sáng, ngọt ngào, dễ thương qua lời nói thân mật (giữ chất giọng tự nhiên, không ép giọng).",
         "Ceria, manis, dan akrab melalui kata-kata hangat (jaga suara alami tetap stabil, jangan mengubah nada suara)."},
    };
    return kPrompts[i][(size_t)l - 1];
}

const char* profileSummary(size_t index, uilang::Lang l) {
    const size_t i = index % kProfileCount;
    if (l == uilang::Lang::Th) return kProfiles[i].summaryTh;
    static const char* const kSum[8][4] = {
        {"Cheerful friend • Breezy", "开朗好友 • 轻松自然", "Bạn vui vẻ • Thoải mái", "Teman ceria • Santai"},
        {"Upbeat male friend • Bright", "开朗男声 • 欢快", "Bạn nam vui vẻ • Tươi sáng", "Teman pria • Ceria"},
        {"Pro secretary • Firm", "专业秘书 • 沉稳", "Thư ký chuyên nghiệp • Rõ ràng", "Sekretaris pro • Tegas"},
        {"Calm assistant • Informative", "沉稳助手 • 清晰", "Trợ lý điềm tĩnh • Rõ ràng", "Asisten tenang • Jelas"},
        {"Sweet & cute • Youthful", "甜美可爱 • 年轻", "Dễ thương • Trẻ trung", "Manis & ceria • Muda"},
        {"Witty & funny • Energetic", "幽默风趣 • 有活力", "Hài hước • Năng động", "Humoris • Berenergi"},
        {"Caring mentor • Warm", "贴心伙伴 • 温暖", "Quan tâm • Ấm áp", "Pendamping • Hangat"},
        {"Knowledgeable tutor • Wise", "博学导师 • 专业", "Gia sư • Hiểu biết", "Tutor cerdas • Berwawasan"},
    };
    return kSum[i][(size_t)l - 1];
}

const char* eyeColorName(size_t index, uilang::Lang l) {
    const size_t i = index % kEyeColorCount;
    if (l == uilang::Lang::Th) return kEyeColors[i].nameTh;
    static const char* const kCol[8][4] = {
        {"Cyber Cyan", "赛博青", "Xanh lơ", "Sian Siber"},
        {"White", "纯白", "Trắng", "Putih"},
        {"Pink", "粉红", "Hồng", "Merah Muda"},
        {"Mint Green", "薄荷绿", "Xanh bạc hà", "Hijau Mint"},
        {"Amber Gold", "金黄色", "Vàng hổ phách", "Kuning Amber"},
        {"Purple", "亮紫色", "Tím", "Ungu"},
        {"Orange", "活力橙", "Cam", "Oranye"},
        {"Blue", "深海蓝", "Xanh dương", "Biru"},
    };
    return kCol[i][(size_t)l - 1];
}

const char* politeParticle(Gender g) {
    switch (g) {
        case kFemale: return "แทนตัวเองว่า \"ฉัน\" หรือชื่อตัวเอง และลงท้ายด้วย \"ค่ะ/คะ\"";
        case kMale: return "แทนตัวเองว่า \"ผม\" และลงท้ายด้วย \"ครับ\"";
        case kNoParticle: return "แทนตัวเองด้วยชื่อตัวเอง พูดสุภาพโดยไม่มีคำลงท้าย (ห้ามพูด ครับ/ค่ะ/คะ)";
        default: return "แทนตัวเองด้วยชื่อตัวเอง และใช้คำลงท้ายสุภาพแบบเป็นกลาง";
    }
}

const char* politeGuidance(Gender g, uilang::Lang l) {
    if (l == uilang::Lang::Th) return politeParticle(g);
    switch (l) {
        case uilang::Lang::Zh:
            return g == kFemale ? "保持温和自然的女性语调与礼貌用语，自称“我”或你的名字。"
                 : g == kMale   ? "保持沉稳自然的男性语调与礼貌用语，自称“我”或你的名字。"
                                : "保持礼貌自然的中性语调，自称“我”或你的名字。";
        case uilang::Lang::Vi:
            return g == kFemale ? "Giữ giọng nữ tự nhiên, lịch sự và thân thiện (xưng mình/em hoặc tên trợ lý, không dùng từ kết câu tiếng Thái)."
                 : g == kMale   ? "Giữ giọng nam tự nhiên, lịch sự và thân thiện (xưng mình/tôi hoặc tên trợ lý, không dùng từ kết câu tiếng Thái)."
                                : "Giữ giọng tự nhiên, lịch sự và thân thiện (xưng mình/tôi hoặc tên trợ lý).";
        case uilang::Lang::Id:
            return g == kFemale ? "Gunakan nada suara wanita yang alami, sopan, dan ramah (sapaan saya/aku sesuai kepribadian)."
                 : g == kMale   ? "Gunakan nada suara pria yang alami, sopan, dan ramah (sapaan saya/aku sesuai kepribadian)."
                                : "Gunakan bahasa Indonesia yang alami, sopan, dan ramah.";
        default:
            return g == kFemale ? "Keep a natural, polite female speaking tone consistent with your voice profile."
                 : g == kMale   ? "Keep a natural, polite male speaking tone consistent with your voice profile."
                                : "Keep a natural, polite, friendly speaking tone consistent with your voice profile.";
    }
}

}  // namespace persona
