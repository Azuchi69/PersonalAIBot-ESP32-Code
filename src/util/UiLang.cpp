/**
 * @file UiLang.cpp
 * @brief 5-language UI string table (th / en / zh / vi / id), date/weather helpers, language code conversions
 */

#include "UiLang.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace uilang {

namespace {

constexpr size_t kN = (size_t)Lang::Count;

bool eqNoCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == *b;
}

size_t langIdx(Lang l) {
    const size_t i = (size_t)l;
    return i < kN ? i : 0;
}

const char* const kIds[kN] = {"th", "en", "zh", "vi", "id"};
const char* const kNativeNames[kN] = {"ไทย (th)", "English (en)", "中文 (zh)", "Tiếng Việt (vi)", "Bahasa Indonesia (id)"};
const char* const kNativeShort[kN] = {"ไทย", "English", "中文", "Tiếng Việt", "Indonesia"};

// AI language table: indices 0=th, 1=en, 2=auto (legacy NVS compatible), 3=zh, 4=vi, 5=id
const char* const kAiIds[(size_t)AiLang::Count] = {"th", "en", "auto", "zh", "vi", "id", "lo"};
const char* const kAiBcp47[(size_t)AiLang::Count] = {"th-TH", "en-US", "", "zh-CN", "vi-VN", "id-ID", ""};
const uint8_t kAiOrder[(size_t)AiLang::Count] = {
    (uint8_t)AiLang::Thai,       (uint8_t)AiLang::English,    (uint8_t)AiLang::Chinese,
    (uint8_t)AiLang::Vietnamese, (uint8_t)AiLang::Indonesian, (uint8_t)AiLang::Lao,        (uint8_t)AiLang::Auto,
};

const char* const kAiLabels[(size_t)AiLang::Count][kN] = {
    // 0: Thai
    {"ไทย (ล็อก)", "Thai (locked)", "泰语 (锁定)", "Tiếng Thái (khóa)", "Thailand (kunci)"},
    // 1: English
    {"English (ล็อก)", "English (locked)", "英语 (锁定)", "English (khóa)", "English (kunci)"},
    // 2: Auto
    {"ตามภาษาที่ผู้ใช้พูด", "Auto (follow user)", "自动 (跟随用户)", "Tự động (theo người nói)", "Otomatis (ikuti suara)"},
    // 3: Chinese
    {"中文 จีน (ล็อก)", "Chinese 中文 (locked)", "中文 (锁定)", "Tiếng Trung 中文 (khóa)", "Mandarin 中文 (kunci)"},
    // 4: Vietnamese
    {"Tiếng Việt เวียดนาม (ล็อก)", "Vietnamese (locked)", "越南语 (锁定)", "Tiếng Việt (khóa)", "Vietnam (kunci)"},
    // 5: Indonesian
    {"Bahasa Indonesia อินโดฯ (ล็อก)", "Indonesian (locked)", "印尼语 (锁定)", "Tiếng Indonesia (khóa)", "Bahasa Indonesia (kunci)"},
    // 6: Lao
    {"ລາວ (ล็อก)", "Lao ລາວ (locked)", "老挝语 (锁定)", "Tiếng Lào (khóa)", "Lao (kunci)"},
};

const char* const kWdayFull[kN][7] = {
    {"อาทิตย์", "จันทร์", "อังคาร", "พุธ", "พฤหัสบดี", "ศุกร์", "เสาร์"},
    {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
    {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"},
    {"Chủ nhật", "Thứ hai", "Thứ ba", "Thứ tư", "Thứ năm", "Thứ sáu", "Thứ bảy"},
    {"Minggu", "Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu"},
};

const char* const kWdayShort[kN][7] = {
    {"อา.", "จ.", "อ.", "พ.", "พฤ.", "ศ.", "ส."},
    {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},
    {"周日", "周一", "周二", "周三", "周四", "周五", "周六"},
    {"CN", "T2", "T3", "T4", "T5", "T6", "T7"},
    {"Min", "Sen", "Sel", "Rab", "Kam", "Jum", "Sab"},
};

const char* const kMonthFull[kN][12] = {
    {"มกราคม", "กุมภาพันธ์", "มีนาคม", "เมษายน", "พฤษภาคม", "มิถุนายน",
     "กรกฎาคม", "สิงหาคม", "กันยายน", "ตุลาคม", "พฤศจิกายน", "ธันวาคม"},
    {"January", "February", "March", "April", "May", "June",
     "July", "August", "September", "October", "November", "December"},
    {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
    {"Tháng 1", "Tháng 2", "Tháng 3", "Tháng 4", "Tháng 5", "Tháng 6",
     "Tháng 7", "Tháng 8", "Tháng 9", "Tháng 10", "Tháng 11", "Tháng 12"},
    {"Januari", "Februari", "Maret", "April", "Mei", "Juni",
     "Juli", "Agustus", "September", "Oktober", "November", "Desember"},
};

const char* const kMonthShort[kN][12] = {
    {"ม.ค.", "ก.พ.", "มี.ค.", "เม.ย.", "พ.ค.", "มิ.ย.",
     "ก.ค.", "ส.ค.", "ก.ย.", "ต.ค.", "พ.ย.", "ธ.ค."},
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
    {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
    {"Th1", "Th2", "Th3", "Th4", "Th5", "Th6", "Th7", "Th8", "Th9", "Th10", "Th11", "Th12"},
    {"Jan", "Feb", "Mar", "Apr", "Mei", "Jun", "Jul", "Agu", "Sep", "Okt", "Nov", "Des"},
};

// Shared UI string table: order MUST match enum class S in UiLang.h
const char* const kStr[(size_t)S::Count][kN] = {
    // Common
    {"เปิด", "On", "开", "Bật", "Aktif"},                                                         // On
    {"ปิด", "Off", "关", "Tắt", "Mati"},                                                           // Off
    {"ยกเลิก", "Cancel", "取消", "Hủy", "Batal"},                                                 // Cancel
    {"ตกลง", "OK", "确定", "OK", "OK"},                                                            // Ok
    {"บันทึก", "Save", "保存", "Lưu", "Simpan"},                                                   // Save
    {"ลบ", "Delete", "删除", "Xóa", "Hapus"},                                                      // Delete
    {"ลบทั้งหมด", "Delete all", "全部删除", "Xóa hết", "Hapus semua"},                              // DeleteAll
    {"กลับ", "Back", "返回", "Quay lại", "Kembali"},                                                // Back
    {"ถัดไป", "Next", "下一个", "Tiếp", "Berikutnya"},                                             // Next
    {"เปลี่ยน", "Change", "更改", "Đổi", "Ubah"},                                                  // Change
    {"ปิด", "Close", "关闭", "Đóng", "Tutup"},                                                     // Close
    {"อัตโนมัติ", "Auto", "自动", "Tự động", "Otomatis"},                                          // Auto
    {"กำหนดเอง", "Custom", "自定义", "Tùy chỉnh", "Kustom"},                                       // Custom
    {"ยังไม่ตั้ง", "Not set", "未设置", "Chưa đặt", "Belum diatur"},                                // NotSet
    {"ไม่มี", "None", "无", "Không có", "Tidak ada"},                                              // None
    {"ไม่ทราบ", "Unknown", "未知", "Không rõ", "Tidak dikenal"},                                   // Unknown
    {"นาที", "min", "分钟", "phút", "menit"},                                                      // Minutes
    {"ชม.", "hr", "小时", "giờ", "jam"},                                                           // Hours
    {"วินาที", "sec", "秒", "giây", "detik"},                                                      // Seconds
    {"ครั้ง", "times", "次", "lần", "kali"},                                                       // Times
    {"รายการ", "items", "项", "mục", "item"},                                                       // Items
    {"ปกติ", "OK", "正常", "Ổn định", "Normal"},                                                    // Normal
    {"พร้อม", "Ready", "就绪", "Sẵn sàng", "Siap"},                                                // Ready
    {"ขัดข้อง", "Error", "错误", "Lỗi", "Error"},                                                  // Error
    {"ไม่สำเร็จ", "Failed", "失败", "Thất bại", "Gagal"},                                          // Failed
    {"หน้า %d/%d", "Page %d/%d", "第%d/%d页", "Trang %d/%d", "Hal %d/%d"},                         // PageOf

    // Face / Avatar states
    {"เริ่มระบบ", "Starting", "正在启动", "Khởi động", "Memulai"},                                  // StateBoot
    {"ตั้งค่า", "Setup", "设置", "Cài đặt", "Pengaturan"},                                         // StateSetup
    {"กำลังเชื่อมต่อ...", "Connecting...", "正在连接...", "Đang kết nối...", "Menghubungkan..."},   // StateConnecting
    {"กำลังฟัง...", "Listening...", "正在听...", "Đang nghe...", "Mendengarkan..."},              // StateListening
    {"กำลังคิด...", "Thinking...", "正在思考...", "Đang nghĩ...", "Berpikir..."},                   // StateThinking
    {"กำลังพูด", "Speaking", "正在说话", "Đang nói", "Berbicara"},                                 // StateSpeaking
    {"เชื่อมต่อไม่ได้", "Disconnected", "连接失败", "Mất kết nối", "Terputus"},                     // StateError
    {"พักเครื่อง", "Sleeping", "休眠中", "Đang ngủ", "Tidur"},                                      // StateSleep
    {"แตะเพื่อคุย", "Tap to talk", "点击对话", "Chạm để nói", "Ketuk bicara"},                     // StateTapToTalk
    {"ไมค์ปิด", "Mic muted", "麦克风关", "Tắt mic", "Mik mati"},                                   // StateMicMuted
    {"พร้อม", "Ready", "就绪", "Sẵn sàng", "Siap"},                                                // StateReady
    {"ตั้งค่า Wi-Fi/Key", "Set Wi-Fi/Key", "请设Wi-Fi/密钥", "Cài Wi-Fi/Key", "Atur Wi-Fi/Key"},    // OledSetupHint

    // Weather & Clock
    {"สภาพอากาศ %s • กำลังซิงค์...", "Weather %s • Syncing...", "天气 %s • 同步中...", "Thời tiết %s • Đang tải...", "Cuaca %s • Sinkron..."},
    {"ตำแหน่งปัจจุบัน", "Current location", "当前位置", "Vị trí hiện tại", "Lokasi saat ini"},
    {"ชื้น %d%%", "Hum %d%%", "湿度 %d%%", "Ẩm %d%%", "Lembap %d%%"},
    {"สภาพอากาศ", "Weather", "天气", "Thời tiết", "Cuaca"},
    {"ดิจิทัล + สภาพอากาศ", "Digital + Weather", "数字 + 天气", "Số + Thời tiết", "Digital + Cuaca"},
    {"สมาร์ทวอช วงแหวน", "Smartwatch Ring", "手表圆环", "Vòng đồng hồ", "Cincin Jam"},
    {"ฟลิปการ์ด ไซเบอร์", "Cyber Flip Cards", "翻页时钟", "Thẻ lật số", "Kartu Lipat"},
    {"คลาสสิก มินิมอล", "Classic Minimal", "经典简约", "Tối giản", "Klasik Minimal"},
    {"อนาล็อก เข็มนาฬิกา", "Analog Clock", "指针时钟", "Đồng hồ kim", "Jam Analog"},
    {"ตัวเลขใหญ่ ตั้งโต๊ะ", "Big Desk Digits", "大字桌面时钟", "Số lớn để bàn", "Angka Besar"},
    {"ดวงอาทิตย์ & ดวงจันทร์", "Sun & Moon", "日月天象", "Mặt trời & Trăng", "Matahari & Bulan"},
    {"เวลาใหญ่ + การ์ดสภาพอากาศ & PM2.5", "Big time + Weather & PM2.5", "大字时间 + 天气与PM2.5", "Giờ lớn + Thời tiết & PM2.5", "Jam besar + Cuaca & PM2.5"},
    {"หน้าปัดวงแหวน 60 วิ + วัน & อากาศ", "60s ring + Date & Weather", "60秒圆环 + 日期天气", "Vòng 60 giây + Ngày & Thời tiết", "Cincin 60d + Tanggal & Cuaca"},
    {"การ์ดตัวเลขพับคู่ + แถบสภาพอากาศ", "Flip digit cards + Weather bar", "双翻页数字 + 天气条", "Thẻ số lật + Thanh thời tiết", "Kartu lipat + Bar cuaca"},
    {"ตาหลับคลาสสิก + เวลาใหญ่ + สรุปอากาศ", "Sleeping eyes + Time & Weather", "休眠双眼 + 时间天气", "Mắt ngủ + Giờ & Thời tiết", "Mata tidur + Jam & Cuaca"},
    {"หน้าปัดเข็ม + วันที่ & อากาศด้านข้าง", "Analog dial + Date & Weather", "指针表盘 + 日期天气", "Kim đồng hồ + Ngày & Thời tiết", "Jarum jam + Tanggal & Cuaca"},
    {"เวลาตัวใหญ่สีฟ้าเต็มจอ + วันที่ วัน & อุณหภูมิ", "Full-screen digits + Date & Temp", "全屏大数字 + 日期温度", "Số lớn toàn màn + Ngày & Nhiệt", "Angka penuh + Tanggal & Suhu"},
    {"โค้งท้องฟ้า + อีกกี่ชั่วโมงตะวันขึ้น/ตก", "Sky arc + Sunrise/Sunset", "天空弧线 + 日出日落", "Vòng trời + Mặt trời mọc/lặn", "Busur langit + Terbit/Terbenam"},
    {"ฟ้านีออน", "Neon Cyan", "霓虹青", "Xanh lơ neon", "Sian Neon"},
    {"เขียวนีออน", "Neon Green", "霓虹绿", "Xanh lá neon", "Hijau Neon"},
    {"ชมพูนีออน", "Neon Pink", "霓虹粉", "Hồng neon", "Pink Neon"},
    {"ส้มนีออน", "Neon Orange", "霓虹橙", "Cam neon", "Oranye Neon"},
    {"เหลืองนีออน", "Neon Yellow", "霓虹黄", "Vàng neon", "Kuning Neon"},
    {"ม่วงนีออน", "Neon Purple", "霓虹紫", "Tím neon", "Ungu Neon"},
    {"แดงนีออน", "Neon Red", "霓虹红", "Đỏ neon", "Merah Neon"},
    {"ขาวนวล", "Warm White", "暖白", "Trắng ấm", "Putih Hangat"},
    {"ตามสีดวงตา", "Match Eye Color", "跟随眼睛颜色", "Theo màu mắt", "Ikuti Warna Mata"},
    {"สีเดียวกับดวงตา", "Same as eyes", "与眼睛同色", "Giống màu mắt", "Sama dengan mata"},
    {"อัตโนมัติ (USB / แบต)", "Auto (USB / Battery)", "自动 (USB/电池)", "Tự động (USB / Pin)", "Otomatis (USB / Baterai)"},
    {"แสดง % แบตเสมอ", "Always show %", "始终显示电量%", "Luôn hiện % pin", "Selalu tampilkan %"},
    {"แสดง USB เสมอ", "Always show USB", "始终显示USB", "Luôn hiện USB", "Selalu tampilkan USB"},
    {"แสดง USB เมื่อไม่ต่อแบต / % เมื่อมีแบต", "USB without battery, % with battery", "无电池显示USB，有电池显示%", "Hiện USB nếu không pin, % nếu có", "USB tanpa baterai, % jika ada"},
    {"แสดง % แบตจากวงจรชาร์จตลอด", "Always read battery %", "始终显示充电电路电量%", "Luôn đọc % pin", "Selalu baca % baterai"},
    {"แสดงสถานะไฟ USB ตลอด", "Always show USB power", "始终显示USB供电", "Luôn hiện nguồn USB", "Selalu tampilkan daya USB"},
    {"คลื่นเสียง", "Sound Wave", "声波圆环", "Sóng âm", "Gelombang Suara"},
    {"ดวงตา", "Eyes", "灵动双眼", "Đôi mắt", "Mata"},

    // Settings launcher & categories
    {"ตั้งค่า", "Settings", "设置", "Cài đặt", "Pengaturan"},
    {"Wi-Fi & เน็ต", "Wi-Fi & Net", "Wi-Fi与网络", "Wi-Fi & Mạng", "Wi-Fi & Jaringan"},
    {"Wi-Fi", "Wi-Fi", "Wi-Fi", "Wi-Fi", "Wi-Fi"},
    {"เครือข่าย รหัสผ่าน และสัญญาณ", "Networks, password & signal", "网络、密码与信号", "Mạng, mật khẩu & tín hiệu", "Jaringan, sandi & sinyal"},
    {"ผู้ช่วย & เสียงพูด", "Assistant & Voice", "助手与语音", "Trợ lý & Giọng", "Asisten & Suara"},
    {"ผู้ช่วย", "Assistant", "助手", "Trợ lý", "Asisten"},
    {"ชื่อ นิสัย และเสียงพูดของผู้ช่วย", "Name, personality & voice", "名称、性格与语音", "Tên, tính cách & giọng nói", "Nama, karakter & suara"},
    {"สมอง AI", "AI Brain", "AI大脑", "Trí tuệ AI", "Otak AI"},
    {"โมเดล การคิด และภาษา", "Model, thinking & language", "模型、思考与语言", "Mô hình, tư duy & ngôn ngữ", "Model, berpikir & bahasa"},
    {"เสียง & ไมค์", "Audio & Mic", "音频与麦克风", "Âm thanh & Mic", "Audio & Mik"},
    {"เสียง", "Audio", "音频", "Âm thanh", "Audio"},
    {"ความดัง ไมค์ และคำปลุก", "Volume, mic & wake word", "音量、麦克风与唤醒词", "Âm lượng, mic & từ đánh thức", "Volume, mik & kata bangun"},
    {"จอ & พักจอ", "Display", "显示与屏保", "Màn hình", "Layar & Tidur"},
    {"หน้าจอ", "Display", "显示", "Màn hình", "Layar"},
    {"ความสว่าง หมุนจอ นาฬิกาพักหน้าจอ", "Brightness, rotation & clock", "亮度、旋转与屏保时钟", "Độ sáng, xoay & đồng hồ chờ", "Kecerahan, rotasi & jam"},
    {"วิทยุ / เพลง", "Radio / MP3", "电台与音乐", "Radio / Nhạc", "Radio / MP3"},
    {"เพลง", "Music", "音乐", "Nhạc", "Musik"},
    {"เครื่องเล่นวิทยุ / MP3 และความดัง", "Radio / MP3 player & volume", "网络电台/MP3与音量", "Trình phát Radio / MP3", "Pemutar Radio / MP3"},
    {"ความจำ", "Memory", "记忆", "Bộ nhớ", "Memori"},
    {"จัดความจำ เริ่มบทสนทนาใหม่ ล้างประวัติ", "Consolidate, new chat & clear", "记忆整理、新对话与清除", "Tóm tắt, hội thoại mới & xóa", "Ringkas, obrolan baru & hapus"},
    {"ระบบ & อัปเดต", "System & OTA", "系统与更新", "Hệ thống & OTA", "Sistem & OTA"},
    {"ระบบ", "System", "系统", "Hệ thống", "Sistem"},
    {"ข้อมูลระบบ อัปเดตเฟิร์มแวร์ รีสตาร์ท", "Info, firmware update & reboot", "系统信息、固件更新与重启", "Thông tin, cập nhật & khởi động", "Info, update & restart"},
    {"โหมดภาษา", "Languages", "语言模式", "Chế độ ngôn ngữ", "Mode Bahasa"},
    {"ภาษา", "Language", "语言", "Ngôn ngữ", "Bahasa"},
    {"แปลภาษา สอนภาษา จดบันทึกประชุม", "Translate, lessons & meetings", "同声翻译、学外语与会议记录", "Phiên dịch, học ngoại ngữ & họp", "Terjemah, kursus & rapat"},
    {"แปล • สอน • ประชุม", "Translate • Learn • Meet", "翻译 • 学习 • 会议", "Dịch • Học • Họp", "Terjemah • Belajar • Rapat"},
    {"วิทยุ • MP3", "Radio • MP3", "电台 • MP3", "Radio • MP3", "Radio • MP3"},
    {"กำลังเล่นวิทยุ/เพลง", "Playing audio", "正在播放", "Đang phát nhạc", "Sedang memutar"},
    {"สรุปอัตโนมัติ: เปิด", "Auto summary: On", "自动整理: 开", "Tự tóm tắt: Bật", "Ringkas otomatis: Aktif"},
    {"สรุปอัตโนมัติ: ปิด", "Auto summary: Off", "自动整理: 关", "Tự tóm tắt: Tắt", "Ringkas otomatis: Mati"},

    // Language settings
    {"ภาษา UI / ระบบ", "UI / System Language", "界面语言", "Ngôn ngữ giao diện", "Bahasa UI / Sistem"},
    {"เปลี่ยนภาษาหน้าจอและภาษา AI พร้อมกัน", "Switches UI & AI language together", "同时切换界面与AI语言", "Đổi cả giao diện & giọng AI", "Ubah bahasa layar & AI sekaligus"},
    {"ภาษาที่ AI พูด", "AI Live Language", "AI对话语言", "Ngôn ngữ AI nói", "Bahasa AI Live"},
    {"ตั้งแยกเป็น Auto หรือภาษาอื่นได้", "Can override separately (e.g. Auto)", "可单独设为自动或其他语言", "Có thể đặt riêng (vd Tự động)", "Bisa diatur terpisah (mis. Auto)"},

    // Persona settings
    {"โปรไฟล์ผู้ช่วย", "Assistant Profile", "助手预设", "Hồ sơ trợ lý", "Profil Asisten"},
    {"ชื่อผู้ช่วย", "Assistant Name", "助手名称", "Tên trợ lý", "Nama Asisten"},
    {"ชื่อของคุณ", "Your Name", "您的称呼", "Tên của bạn", "Nama Anda"},
    {"เสียงพูด (30 เสียง)", "Voice (30 voices)", "语音 (30种)", "Giọng nói (30 giọng)", "Suara (30 pilihan)"},
    {"นิสัย", "Personality", "性格风格", "Tính cách", "Kepribadian"},
    {"เพศ / คำลงท้าย", "Gender / Tone", "性别与语气", "Giới tính / Xưng hô", "Gender / Gaya Bicara"},
    {"สีดวงตา", "Eye Color", "眼睛颜色", "Màu mắt", "Warna Mata"},
    {"หญิง • ", "Female • ", "女 • ", "Nữ • ", "Wanita • "},
    {"ชาย • ", "Male • ", "男 • ", "Nam • ", "Pria • "},
    {"กลาง • ", "Neutral • ", "中性 • ", "Trung tính • ", "Netral • "},

    // AI settings
    {"โมเดล AI (Live API)", "AI Model (Live API)", "AI模型 (Live API)", "Mô hình AI (Live API)", "Model AI (Live API)"},
    {"เร็ว เสถียร ใช้ tool แบบรอผล", "Fast, stable, blocking tools", "快速稳定，同步工具", "Nhanh, ổn định, công cụ đồng bộ", "Cepat, stabil, tool sinkron"},
    {"3.8 คิดลึก (tool เบื้องหลัง)", "3.8 deep thinking (async tools)", "3.8 深度思考 (后台工具)", "3.8 tư duy sâu (chạy nền)", "3.8 berpikir dalam (tool latar)"},
    {"รุ่นเก่า ไม่มี proactive audio", "Legacy, no proactive audio", "旧版，无主动音频", "Bản cũ, không chủ động", "Lama, tanpa audio proaktif"},
    {"ใหม่ล่าสุด เร็วมาก (>3x) แนะนำ", "Newest, >3x faster (Recommended)", "最新，快3倍以上 (推荐)", "Mới nhất, nhanh >3x (Khuyên dùng)", "Terbaru, >3x cepat (Disarankan)"},
    {"4 Live คิดลึก (tool เบื้องหลัง)", "4 Live deep thinking (async)", "4 Live 深度思考 (后台工具)", "4 Live tư duy sâu (chạy nền)", "4 Live berpikir dalam (latar)"},
    {"ระดับการคิด", "Thinking Level", "思考深度", "Mức độ tư duy", "Tingkat Berpikir"},
    {"ต่ำ (เร็วสุด)", "Low (fastest)", "低 (最快)", "Thấp (nhanh nhất)", "Rendah (tercepat)"},
    {"กลาง", "Medium", "中", "Trung bình", "Sedang"},
    {"สูง (ช้าแต่ลึก)", "High (deeper)", "高 (更深入)", "Cao (sâu hơn)", "Tinggi (mendalam)"},
    {"ค้นหาเว็บ (Google Search)", "Web Search (Google)", "网页搜索 (Google)", "Tìm web (Google)", "Pencarian Web (Google)"},
    {"เครื่องมือการเงิน / หุ้น", "Finance / Market Tools", "金融与行情工具", "Công cụ tài chính", "Alat Keuangan / Pasar"},
    {"เครื่องมือระดับน้ำ / ฝน", "Water / Rain Tools (TH)", "泰国水情/降雨工具", "Mực nước / Mưa (TH)", "Alat Air / Hujan (TH)"},
    {"ทดสอบ API Key", "Test API Key", "测试 API 密钥", "Kiểm tra API Key", "Uji API Key"},

    // Audio & Wake settings
    {"ความดังเสียง AI", "AI Voice Volume", "AI语音音量", "Âm lượng AI", "Volume Suara AI"},
    {"ความดังวิทยุ / เพลง", "Radio / Music Volume", "电台/音乐音量", "Âm lượng Radio/Nhạc", "Volume Radio / Musik"},
    {"ความไวไมค์ (แตะเพื่อเพิ่ม)", "Mic Gain (tap)", "麦克风增益 (点击)", "Độ nhạy mic (chạm)", "Sensitivitas Mik (ketuk)"},
    {"ระดับ %u/7", "Level %u/7", "级别 %u/7", "Mức %u/7", "Level %u/7"},
    {"ปลุกด้วยเสียง (แตะ)", "Voice Wake (tap)", "语音唤醒 (点击)", "Đánh thức giọng (chạm)", "Bangun Suara (ketuk)"},
    {"คำปลุก+เสียงดัง ทุกหน้า", "Wake word + loud (all)", "唤醒词+声音 (全屏)", "Từ khóa + Âm lớn (mọi màn)", "Kata + Suara (semua)"},
    {"คำปลุกอย่างเดียว", "Wake word only", "仅唤醒词", "Chỉ từ đánh thức", "Kata bangun saja"},
    {"คำปลุก+เสียงดัง", "Wake word + loud", "唤醒词+声音", "Từ khóa + Âm lớn", "Kata bangun + suara"},
    {"คำปลุก", "Wake Word", "唤醒词", "Từ đánh thức", "Kata Bangun"},
    {"ฝึกจากเสียงสังเคราะห์", "TTS trained", "合成语音训练", "Huấn luyện giọng TTS", "Dilatih suara TTS"},
    {"ฝึกจากเสียงคนจริง", "Human voice trained", "真人语音训练", "Huấn luyện giọng thật", "Dilatih suara asli"},
    {"ความไวคำปลุก (แตะ)", "Wake Sensitivity (tap)", "唤醒灵敏度 (点击)", "Độ nhạy từ khóa (chạm)", "Sensitivitas Bangun"},
    {"ตื่นง่ายที่สุด", "Highest", "最高", "Nhạy nhất", "Tertinggi"},
    {"ตื่นง่ายมาก", "Very high", "很高", "Rất nhạy", "Sangat tinggi"},
    {"ตื่นง่าย", "High", "高", "Nhạy", "Tinggi"},
    {"ค่อนข้างง่าย", "Med-high", "较高", "Khá nhạy", "Agak tinggi"},
    {"กลาง", "Medium", "中", "Trung bình", "Sedang"},
    {"ตื่นยาก", "Low", "低", "Thấp", "Rendah"},
    {"ตื่นยากสุด", "Lowest", "最低", "Thấp nhất", "Terendah"},

    // Display settings
    {"หน้าหลัก", "Home Face", "主界面样式", "Giao diện chính", "Tampilan Utama"},
    {"หมุนจอตามท่าวาง (IMU)", "Auto-Rotate (IMU)", "自动旋转 (IMU)", "Tự xoay màn hình (IMU)", "Rotasi Otomatis (IMU)"},
    {"ธีมพักหน้าจอ", "Screensaver Theme", "屏保时钟主题", "Chủ đề đồng hồ chờ", "Tema Jam Layar Tidur"},
    {"สีนาฬิกา (นีออน)", "Clock Color (Neon)", "时钟颜色 (霓虹)", "Màu đồng hồ (Neon)", "Warna Jam (Neon)"},
    {"เมืองสภาพอากาศ", "Weather City", "天气城市", "Thành phố thời tiết", "Kota Cuaca"},
    {"อัตโนมัติ (ตาม IP เน็ต)", "Auto (by IP)", "自动 (按IP定位)", "Tự động (theo IP)", "Otomatis (via IP)"},
    {"ค้นหาตำแหน่งจากอินเทอร์เน็ต", "Detect location from internet", "通过网络自动定位", "Tự tìm vị trí qua mạng", "Deteksi lokasi dari internet"},
    {"พิมพ์ชื่อเมืองเอง...", "Enter city name...", "手动输入城市...", "Tự nhập tên thành phố...", "Ketik nama kota..."},
    {"ชื่อเมือง / จังหวัด", "City / Province", "城市名称", "Tên thành phố", "Nama Kota"},
    {"ดูตัวอย่างพักหน้าจอ", "Preview Screensaver", "预览屏保时钟", "Xem trước đồng hồ chờ", "Pratinjau Jam Tidur"},
    {"แตะเพื่อแสดงตอนนี้", "Tap to preview now", "点击立即预览", "Chạm để xem ngay", "Ketuk untuk lihat"},
    {"โหมดนาฬิกา ประหยัดไฟ", "Clock Power Save", "时钟省电模式", "Đồng hồ tiết kiệm pin", "Mode Jam Hemat Daya"},
    {"โหมดนาฬิกา (หลังพัก)", "Clock Mode Delay", "时钟模式延迟", "Độ trễ đồng hồ chờ", "Jeda Mode Jam"},
    {"หลังพัก %u นาที", "After %u min", "休眠%u分钟后", "Sau khi ngủ %u phút", "Setelah tidur %u mnt"},
    {"ไม่ใช้", "Off", "关闭", "Tắt", "Mati"},
    {"นาฬิกา + หรี่จอ", "Clock + dim screen", "时钟 + 暗屏", "Đồng hồ + giảm sáng", "Jam + redup layar"},
    {"แสดงตาหลับตลอด", "Keep sleeping eyes", "保持休眠双眼", "Giữ mắt ngủ", "Tetap mata tidur"},
    {"พักเมื่อเงียบ", "Auto Sleep", "静音自动休眠", "Tự ngủ khi im lặng", "Tidur Otomatis"},
    {"ไม่พัก", "Never", "永不休眠", "Không ngủ", "Jangan tidur"},
    {"ประหยัดโทเคน", "Saves tokens", "节省Token", "Tiết kiệm token", "Hemat token"},
    {"ฟังตลอด", "Always listening", "持续收听", "Luôn lắng nghe", "Selalu mendengar"},
    {"ความสว่างจอ", "Screen Brightness", "屏幕亮度", "Độ sáng màn hình", "Kecerahan Layar"},
    {"แสงจอตอนพักหน้าจอ (แตะ)", "Dim Brightness (tap)", "屏保亮度 (点击)", "Độ sáng khi chờ (chạm)", "Kecerahan Tidur (ketuk)"},
    {"ปิดจอ (0%)", "Screen Off (0%)", "息屏 (0%)", "Tắt màn (0%)", "Layar Mati (0%)"},
    {"การแสดงแบตเตอรี่", "Battery Display", "电量显示模式", "Hiển thị pin", "Tampilan Baterai"},
    {"หมุนจอ 180°", "Rotate 180°", "旋转180°", "Xoay 180°", "Putar 180°"},
    {"สลับสีจอ (พื้นดำ/ขาว)", "Invert Display Colors", "反色显示", "Đảo màu màn hình", "Balik Warna Layar"},
    {"แบบ 1", "Mode 1", "模式1", "Kiểu 1", "Mode 1"},
    {"แบบ 2", "Mode 2", "模式2", "Kiểu 2", "Mode 2"},
    {"ปรับการแตะหน้าจอ", "Touch Calibration", "触摸校准", "Hiệu chỉnh cảm ứng", "Kalibrasi Sentuh"},
    {"ปรับแล้ว", "Calibrated", "已校准", "Đã hiệu chỉnh", "Terkalibrasi"},
    {"ยังไม่ปรับ", "Not calibrated", "未校准", "Chưa hiệu chỉnh", "Belum dikalibrasi"},
    {"แตะกลางวงกลม (%d/3)", "Tap target center (%d/3)", "点击圆心 (%d/3)", "Chạm tâm vòng (%d/3)", "Ketuk tengah (%d/3)"},
    {"ใช้ปลายนิ้วแตะให้ตรงที่สุด", "Tap accurately with fingertip", "请准确点击十字中心", "Chạm chính xác bằng đầu ngón", "Ketuk tepat dengan ujung jari"},
    {"จุดไม่สอดคล้องกัน ลองใหม่อีกครั้ง", "Points inconsistent, try again", "校准点异常，请重试", "Điểm không khớp, thử lại", "Titik tidak cocok, ulangi"},
    {"ปรับการแตะเรียบร้อย", "Calibration complete", "触摸校准完成", "Hiệu chỉnh hoàn tất", "Kalibrasi selesai"},

    // Wi-Fi settings & reasons
    {"ยังไม่ได้เชื่อมต่อ", "Not connected", "未连接", "Chưa kết nối", "Belum terhubung"},
    {"เชื่อมต่ออยู่: ", "Connected: ", "已连接: ", "Đã kết nối: ", "Terhubung: "},
    {"Wi-Fi หลัก", "Primary Wi-Fi", "主Wi-Fi", "Wi-Fi chính", "Wi-Fi Utama"},
    {"Wi-Fi ที่จำไว้", "Saved Wi-Fi", "已存Wi-Fi", "Wi-Fi đã lưu", "Wi-Fi Tersimpan"},
    {"Wi-Fi ที่จำไว้", "Saved Wi-Fi", "已保存的Wi-Fi", "Wi-Fi đã lưu", "Wi-Fi Tersimpan"},
    {"ต่อตัวที่สัญญาณแรงที่สุดเอง", "Auto-joins strongest saved Wi-Fi", "自动连接最强已存网络", "Tự nối mạng mạnh nhất", "Otomatis pilih sinyal terkuat"},
    {"หลักใช้ไม่ได้ / มีตัวที่แรงกว่าชัดเจน", "When primary fails or stronger found", "主网失败或发现更强信号时", "Khi mạng chính lỗi hoặc yếu", "Saat utama gagal/lebih kuat"},
    {"กำลังต่อ ", "Connecting to ", "正在连接 ", "Đang nối ", "Menghubungkan "},
    {"กำลังค้นหาเครือข่าย...", "Scanning networks...", "正在扫描网络...", "Đang quét mạng...", "Memindai jaringan..."},
    {"ค้นหาไม่สำเร็จ", "Scan failed", "扫描失败", "Quét thất bại", "Gagal memindai"},
    {"แตะเพื่อลองใหม่", "Tap to retry", "点击重试", "Chạm thử lại", "Ketuk untuk ulang"},
    {"แรง", "Strong", "强", "Mạnh", "Kuat"},
    {"ปานกลาง", "Medium", "中", "Vừa", "Sedang"},
    {"อ่อน", "Weak", "弱", "Yếu", "Lemah"},
    {" • เปิด", " • Open", " • 开放", " • Mở", " • Terbuka"},
    {" • เชื่อมต่ออยู่", " • Connected", " • 已连接", " • Đã nối", " • Terhubung"},
    {" • รหัสผ่านผิด แตะใส่ใหม่", " • Wrong password, tap", " • 密码错误，点击重输", " • Sai mật khẩu, chạm nhập lại", " • Sandi salah, ketuk"},
    {" • หลัก แตะเพื่อต่อ", " • Primary, tap to join", " • 主网，点击连接", " • Chính, chạm kết nối", " • Utama, ketuk hubung"},
    {" • จำไว้", " • Saved", " • 已存", " • Đã lưu", " • Tersimpan"},
    {"แตะเพื่อลืม", "Tap to forget", "点击忘记", "Chạm để quên", "Ketuk untuk lupakan"},
    {"ลืม Wi-Fi", "Forget Wi-Fi", "忘记Wi-Fi", "Quên Wi-Fi", "Lupakan Wi-Fi"},
    {"ลืม", "Forget", "忘记", "Quên", "Lupakan"},
    {"ลืม \"%s\" และรหัสผ่าน? ต่ออีกครั้งต้องใส่รหัสใหม่", "Forget \"%s\" and its password?", "忘记 \"%s\" 及其密码？", "Quên \"%s\" và mật khẩu?", "Lupakan \"%s\" dan sandinya?"},
    {"ค้นหาใหม่", "Scan again", "重新扫描", "Quét lại", "Pindai lagi"},
    {"%u เครือข่าย", "%u networks", "%u 个网络", "%u mạng", "%u jaringan"},
    {"ป้อนชื่อเครือข่ายเอง", "Enter SSID manually", "手动输入网络名", "Tự nhập tên mạng", "Input SSID manual"},
    {"ชื่อ Wi-Fi (SSID)", "Wi-Fi Name (SSID)", "Wi-Fi名称 (SSID)", "Tên Wi-Fi (SSID)", "Nama Wi-Fi (SSID)"},
    {"รหัส ", "Pass: ", "密码 ", "Mật khẩu ", "Sandi "},
    {"เราเตอร์ปฏิเสธการเชื่อมต่อ", "Router refused connection", "路由器拒绝连接", "Router từ chối kết nối", "Router menolak koneksi"},
    {"รหัสผ่านอาจไม่ถูกต้อง", "Incorrect password", "密码可能不正确", "Mật khẩu có thể sai", "Kata sandi mungkin salah"},
    {"ไม่พบเครือข่าย", "Network not found", "未找到网络", "Không tìm thấy mạng", "Jaringan tidak ditemukan"},
    {"สัญญาณอ่อน", "Weak signal", "信号太弱", "Tín hiệu yếu", "Sinyal lemah"},
    {"เราเตอร์รับเครื่องเพิ่มไม่ได้", "Router full (too many devices)", "路由器连接数已满", "Router đã đầy thiết bị", "Router penuh"},
    {"เราเตอร์ไม่ตอบ", "Router not responding", "路由器无响应", "Router không phản hồi", "Router tidak merespons"},
    {"เชื่อมต่อไม่สำเร็จ", "Connection failed", "连接失败", "Kết nối thất bại", "Koneksi gagal"},

    // Memory & System & OTA
    {"การแจ้งเตือน & ประวัติคาดการณ์", "Alerts & Anticipation", "提醒与行情预测", "Cảnh báo & Dự báo", "Peringatan & Prediksi"},
    {"เตือน • ราคา • คาดการณ์ล่วงหน้า", "Reminders • Price • Signals", "提醒 • 价格 • 预测", "Nhắc • Giá • Dự báo", "Pengingat • Harga • Sinyal"},
    {"จัดความจำอัตโนมัติ", "Auto Memory Summary", "自动整理记忆", "Tự tóm tắt bộ nhớ", "Ringkas Memori Otomatis"},
    {"เริ่มบทสนทนาใหม่", "New Conversation", "开始新对话", "Cuộc trò chuyện mới", "Percakapan Baru"},
    {"เคลียร์บริบทรอบนี้", "Clear current context", "清空本次上下文", "Xóa ngữ cảnh hiện tại", "Hapus konteks saat ini"},
    {"ล้างความจำระยะยาว", "Clear Long-Term Memory", "清除长期记忆", "Xóa bộ nhớ dài hạn", "Hapus Memori Jangka Panjang"},
    {"ลบทุกอย่างที่ผู้ช่วยจำเกี่ยวกับคุณ? ย้อนกลับไม่ได้", "Erase everything remembered about you? Cannot undo.", "删除助手记住的所有关于您的信息？无法撤销。", "Xóa mọi thứ trợ lý nhớ về bạn? Không thể hoàn tác.", "Hapus semua yang diingat asisten? Tidak bisa dibatalkan."},
    {"ล้างประวัติบทสนทนา", "Clear Chat History", "清除对话历史", "Xóa lịch sử trò chuyện", "Hapus Riwayat Obrolan"},
    {"ลบบันทึกบทสนทนาทั้งหมด? ย้อนกลับไม่ได้", "Delete all conversation logs? Cannot undo.", "删除全部对话记录？无法撤销。", "Xóa toàn bộ nhật ký trò chuyện? Không thể hoàn tác.", "Hapus semua riwayat obrolan? Tidak bisa dibatalkan."},
    {"ข้อมูลระบบ", "System Info", "系统信息", "Thông tin hệ thống", "Info Sistem"},
    {"สถานะฮาร์ดแวร์ & เครือข่าย", "Hardware & network status", "硬件与网络状态", "Phần cứng & mạng", "Status perangkat & jaringan"},
    {"อัปเดตเฟิร์มแวร์", "Firmware Update", "固件更新", "Cập nhật phần mềm", "Update Firmware"},
    {"อัปเดตเฟิร์มแวร์ (OTA)", "Firmware Update (OTA)", "固件更新 (OTA)", "Cập nhật (OTA)", "Update Firmware (OTA)"},
    {"เวอร์ชันปัจจุบัน", "Current Version", "当前版本", "Phiên bản hiện tại", "Versi Saat Ini"},
    {"กำลังตรวจสอบ...", "Checking...", "正在检查...", "Đang kiểm tra...", "Memeriksa..."},
    {"เป็นเวอร์ชันล่าสุดแล้ว", "Up to date", "已是最新版本", "Đã là bản mới nhất", "Sudah versi terbaru"},
    {"ล่าสุด v%s", "Latest v%s", "最新 v%s", "Mới nhất v%s", "Terbaru v%s"},
    {"ติดตั้ง v%s", "Install v%s", "安装 v%s", "Cài đặt v%s", "Pasang v%s"},
    {"ค่าที่ตั้งไว้และความจำอยู่ครบ", "Settings and memory kept", "保留所有设置和记忆", "Giữ nguyên cài đặt & bộ nhớ", "Pengaturan & memori tetap aman"},
    {"ดาวน์โหลดและติดตั้งตอนนี้? ใช้เวลา 1-3 นาที ห้ามปิดเครื่อง ถ้าเวอร์ชันใหม่มีปัญหาจะกลับเป็นเวอร์ชันเดิมเอง",
     "Download and install now? Takes 1-3 min. Do not power off. Auto-rollbacks on failure.",
     "立即下载并安装？约需1-3分钟，请勿断电。新版本异常将自动回滚。",
     "Tải và cài đặt ngay? Mất 1-3 phút, không tắt nguồn. Tự khôi phục nếu lỗi.",
     "Unduh dan pasang sekarang? 1-3 menit, jangan matikan. Otomatis kembali jika gagal."},
    {"ติดตั้ง", "Install", "安装", "Cài đặt", "Pasang"},
    {"กำลังดาวน์โหลด %d%%", "Downloading %d%%", "正在下载 %d%%", "Đang tải %d%%", "Mengunduh %d%%"},
    {"ห้ามปิดเครื่อง", "Do not power off", "请勿断电", "Không tắt nguồn", "Jangan matikan daya"},
    {"ติดตั้งแล้ว กำลังรีสตาร์ท...", "Installed, restarting...", "安装完成，正在重启...", "Đã cài, đang khởi động lại...", "Terpasang, memuat ulang..."},
    {"ตรวจหาเวอร์ชันใหม่", "Check for Updates", "检查更新", "Kiểm tra cập nhật", "Periksa Pembaruan"},
    {"จาก GitHub", "From GitHub", "来自 GitHub", "Từ GitHub", "Dari GitHub"},
    {"กำลังยืนยันเวอร์ชันใหม่", "Verifying new version", "正在验证新版本", "Đang xác minh bản mới", "Memverifikasi versi baru"},
    {"ใช้งานปกติ 1 นาที", "Normal use for 1 min", "正常运行1分钟", "Dùng bình thường 1 phút", "Pakai normal 1 menit"},
    {"มีอัปเดต v%s", "Update v%s", "有更新 v%s", "Có bản v%s", "Ada v%s"},
    {"รีสตาร์ทเครื่อง", "Restart Device", "重启设备", "Khởi động lại", "Mulai Ulang"},
    {"รีสตาร์ทเครื่องตอนนี้?", "Restart device now?", "立即重启设备？", "Khởi động lại thiết bị ngay?", "Mulai ulang perangkat sekarang?"},
    {"รีสตาร์ท", "Restart", "重启", "Khởi động lại", "Mulai Ulang"},

    // Radio & MP3
    {"วิทยุ", "Radio", "电台", "Radio", "Radio"},
    {"เพลง", "MP3", "音乐", "MP3", "MP3"},
    {"เครื่องเล่น วิทยุ / MP3", "Radio / MP3 Player", "电台 / MP3 播放器", "Trình phát Radio / MP3", "Pemutar Radio / MP3"},
    {"กำลังเล่น", "Playing", "播放中", "Đang phát", "Memutar"},
    {"เปิดเครื่องเล่น", "Open player", "打开播放器", "Mở trình phát", "Buka pemutar"},
    {"กำลังเชื่อมต่อ...", "Connecting...", "正在连接...", "Đang kết nối...", "Menghubungkan..."},
    {"กำลังเปิดเพลง...", "Opening track...", "正在打开歌曲...", "Đang mở bài hát...", "Membuka lagu..."},
    {"เปิดไม่ได้ (%s)", "Cannot play (%s)", "无法播放 (%s)", "Không phát được (%s)", "Gagal putar (%s)"},
    {"ใส่ไฟล์ .mp3 ไว้ในโฟลเดอร์ music", "Put .mp3 files in /music folder", "请将.mp3放入music文件夹", "Chép tệp .mp3 vào thư mục music", "Taruh file .mp3 di folder music"},
    {"ใส่ SD card ที่มีโฟลเดอร์ music", "Insert SD card with /music", "请插入含music目录的SD卡", "Lắp thẻ SD có thư mục music", "Pasang kartu SD dengan folder music"},
    {"วิทยุเล่นอยู่ - แตะเพลงเพื่อสลับมาฟังเพลง", "Radio active - tap track to switch", "电台播放中 - 点击歌曲切换", "Radio đang phát - chạm bài để đổi", "Radio aktif - ketuk lagu utk ganti"},
    {"เพลงจาก SD เล่นอยู่ - แตะสถานีเพื่อสลับ", "MP3 playing - tap station to switch", "音乐播放中 - 点击电台切换", "Nhạc SD đang phát - chạm đài để đổi", "MP3 aktif - ketuk stasiun utk ganti"},
    {"หยุดอยู่ - แตะปุ่มเล่นเพื่อฟัง", "Paused - tap Play to listen", "已暂停 - 点击播放", "Đang dừng - chạm Phát", "Dijeda - ketuk Putar"},
    {"หยุดอยู่ - แตะสถานีด้านล่างเพื่อฟัง", "Stopped - tap a station below", "已停止 - 点击下方电台", "Đang dừng - chạm đài bên dưới", "Berhenti - ketuk stasiun di bawah"},
    {"ยังไม่มีเพลงใน SD card", "No songs on SD card", "SD卡暂无歌曲", "Chưa có nhạc trên thẻ SD", "Belum ada lagu di SD card"},
    {"ไม่มี SD card", "No SD card", "无SD卡", "Không có thẻ SD", "Tidak ada kartu SD"},
    {"ยังไม่ได้เลือกสถานี", "No station selected", "未选择电台", "Chưa chọn đài", "Belum pilih stasiun"},
    {"เพลง %d/%d", "Track %d/%d", "第 %d/%d 首", "Bài %d/%d", "Lagu %d/%d"},
    {"ปิด", "Off", "关闭", "Tắt", "Mati"},
    {"แตะตรงนี้เพื่อสั่ง AI", "Tap here to talk to AI", "点击此处与AI对话", "Chạm đây để gọi AI", "Ketuk sini untuk bicara AI"},
    {"ปัดขึ้นดูรายการ", "Swipe up for list", "上滑查看列表", "Vuốt lên xem danh sách", "Geser atas untuk daftar"},

    // LangScreen
    {"โหมดภาษา", "Language Modes", "语言模式", "Chế độ ngôn ngữ", "Mode Bahasa"},
    {"แปลภาษา", "Live Translate", "同声翻译", "Phiên dịch", "Penerjemah"},
    {"แปล", "Translate", "翻译", "Dịch", "Terjemah"},
    {"สอนภาษา", "Language Tutor", "外语教学", "Học ngoại ngữ", "Kursus Bahasa"},
    {"สอน", "Learn", "学习", "Học", "Belajar"},
    {"จดประชุม", "Meeting Notes", "会议记录", "Ghi chép họp", "Catatan Rapat"},
    {"ประชุม", "Meeting", "会议", "Họp", "Rapat"},
    {"พูดแปลสองทางแบบสด", "Real-time 2-way translation", "实时双向语音翻译", "Dịch nói hai chiều trực tiếp", "Terjemahan suara 2 arah"},
    {"ฝึกคำศัพท์และออกเสียง", "Vocab & pronunciation drill", "词汇练习与发音评分", "Luyện từ vựng & phát âm", "Latihan kosakata & lafal"},
    {"ถอดเสียงและสรุปประชุม", "Transcribe & summarize", "实时转写与会议总结", "Ghi âm & tóm tắt cuộc họp", "Transkrip & ringkas rapat"},
    {"เริ่มแปล", "Start Translate", "开始翻译", "Bắt đầu dịch", "Mulai Terjemah"},
    {"หยุดแปล", "Stop Translate", "停止翻译", "Dừng dịch", "Hentikan"},
    {"สลับภาษา", "Swap", "切换方向", "Đảo chiều", "Tukar Arah"},
    {"กำลังฟัง...", "Listening...", "正在听...", "Đang nghe...", "Mendengarkan..."},
    {"กำลังแปล...", "Translating...", "正在翻译...", "Đang dịch...", "Menerjemahkan..."},
    {"แตะเพื่อสลับทิศ", "Tap to swap direction", "点击切换翻译方向", "Chạm để đảo chiều", "Ketuk tukar arah"},
    {"ภาษาของฉัน", "My Language", "我的语言", "Ngôn ngữ của tôi", "Bahasa Saya"},
    {"ภาษาปลายทาง", "Target Language", "目标语言", "Ngôn ngữ đích", "Bahasa Tujuan"},
    {"เริ่มเรียน", "Start Lesson", "开始上课", "Bắt đầu học", "Mulai Belajar"},
    {"ฝึกออกเสียง", "Pronunciation", "发音练习", "Luyện phát âm", "Latih Lafal"},
    {"ทบทวนคำศัพท์", "Review Words", "复习词汇", "Ôn từ vựng", "Ulas Kosakata"},
    {"จบการเรียน", "End Lesson", "结束课程", "Kết thúc", "Selesai"},
    {"ภาษาที่เรียน", "Learning", "学习语言", "Ngôn ngữ học", "Bahasa Dipelajari"},
    {"คำศัพท์ %d คำ", "%d words", "%d 个词", "%d từ", "%d kata"},
    {"รอทบทวน %d", "%d due", "待复习 %d", "Cần ôn %d", "%d perlu diulas"},
    {"ต่อเนื่อง %d วัน", "%d-day streak", "连续 %d 天", "Chuỗi %d ngày", "Seri %d hari"},
    {"เลือกภาษาแล้วแตะเริ่มเรียน", "Pick a language to start", "选择语言后开始学习", "Chọn ngôn ngữ để bắt đầu", "Pilih bahasa lalu mulai"},
    {"เริ่มจดประชุม", "Start Recording", "开始记录", "Bắt đầu ghi", "Mulai Rekam"},
    {"หยุดจด", "Stop Recording", "停止记录", "Dừng ghi", "Stop Rekam"},
    {"สรุปประชุม", "Summarize", "总结会议", "Tóm tắt", "Ringkas"},
    {"รายการที่บันทึก", "Saved Meetings", "已存记录", "Bản ghi đã lưu", "Rapat Tersimpan"},
    {"กำลังจดบันทึก...", "Recording...", "正在记录...", "Đang ghi chép...", "Merekam..."},
    {"ยังไม่มีบันทึกประชุม", "No saved meetings", "暂无会议记录", "Chưa có bản ghi họp", "Belum ada catatan rapat"},
    {"ลบบันทึกประชุมนี้?", "Delete this meeting note?", "删除这条会议记录？", "Xóa bản ghi cuộc họp này?", "Hapus catatan rapat ini?"},
    {"กำลังโหลด...", "Loading...", "正在加载...", "Đang tải...", "Memuat..."},
    {"พูด \"จบการประชุม\" หรือแตะหยุด", "Say \"stop recording\" or tap", "说“结束会议”或点击停止", "Nói \"dừng ghi âm\" hoặc chạm", "Ucap \"berhenti merekam\" / ketuk"},
    {"เลือกภาษา", "Pick Language", "选择语言", "Chọn ngôn ngữ", "Pilih Bahasa"},
    {"ส่งคำขอไม่สำเร็จ ลองใหม่", "Request failed, try again", "请求失败，请重试", "Gửi thất bại, thử lại", "Permintaan gagal, coba lagi"},

    // Alerts & Anticipation
    {"การแจ้งเตือน", "Alerts", "提醒中心", "Cảnh báo", "Peringatan"},
    {"คาดการณ์", "Forecasts", "预测记录", "Dự báo", "Prediksi"},
    {"เฝ้ากราฟ", "Watches", "盯盘监控", "Theo dõi", "Pantauan"},
    {"เตือนราคา", "Price Alerts", "价格提醒", "Cảnh báo giá", "Alarm Harga"},
    {"ตั้งเตือน", "Reminders", "日程提醒", "Nhắc nhở", "Pengingat"},
    {"ยังไม่มีประวัติ", "No history yet", "暂无记录", "Chưa có lịch sử", "Belum ada riwayat"},
    {"ไม่มีงานเฝ้า", "No active watches", "无监控任务", "Chưa theo dõi", "Tidak ada pantauan"},
    {"ไม่มีรายการ", "No items", "暂无项目", "Không có mục nào", "Tidak ada item"},
    {"%d รายการ • สถิติ", "%d items • Stats", "%d 条 • 统计", "%d mục • Thống kê", "%d item • Statistik"},
    {"%d สินทรัพย์เฝ้าอยู่", "%d active watches", "监控 %d 个品种", "Đang theo dõi %d", "%d aset dipantau"},
    {"%d รายการที่ตั้งไว้", "%d active", "已设 %d 项", "%d đang bật", "%d aktif"},
    {"แดชบอร์ดสถิติ", "Stats Dashboard", "统计面板", "Bảng thống kê", "Dasbor Statistik"},
    {"ช่วงเวลาสถิติ", "Stats Period", "统计周期", "Chu kỳ thống kê", "Periode Statistik"},
    {"วันนี้", "Today", "今天", "Hôm nay", "Hari ini"},
    {"7 วัน", "7d", "7天", "7 ngày", "7 hr"},
    {"30 วัน", "30d", "30天", "30 ngày", "30 hr"},
    {"ทั้งหมด", "All", "全部", "Tất cả", "Semua"},
    {"ทั้งหมด", "All", "全部", "Tất cả", "Semua"},
    {"แจ้ง", "Alert", "已报", "Báo", "Lapor"},
    {"ข้าม", "Skip", "跳过", "Bỏ qua", "Lewat"},
    {"ชนะ", "Win", "胜", "Thắng", "Menang"},
    {"แพ้", "Loss", "负", "Thua", "Kalah"},
    {"กำไร/ขาดทุน (P/L):", "Net P/L:", "净盈亏 (P/L):", "Lãi/Lỗ (P/L):", "Laba/Rugi (P/L):"},
    {"กำไร/ขาดทุน:", "P/L:", "盈亏:", "Lãi/Lỗ:", "P/L:"},
    {"แจ้งเตือน", "Alerted", "已提醒", "Đã báo", "Dilaporkan"},
    {"ข้าม (SKIP)", "Skipped", "已跳过", "Bỏ qua", "Dilewati"},
    {"รอผล", "Open", "待定", "Đang mở", "Terbuka"},
    {"หมดเวลาติดตาม", "Expired", "已超时", "Hết hạn", "Kedaluwarsa"},
    {"< ปัดซ้าย เพื่อดูรายการคาดการณ์ >", "< Swipe left for signals >", "< 左滑查看预测列表 >", "< Vuốt trái xem tín hiệu >", "< Geser kiri lihat sinyal >"},
    {"ล้างประวัติคาดการณ์", "Clear Forecast History", "清除预测历史", "Xóa lịch sử dự báo", "Hapus Riwayat Prediksi"},
    {"ลบประวัติที่แจ้งคาดการณ์ล่วงหน้าทั้งหมด? ย้อนกลับไม่ได้", "Delete all forecast history? Cannot undo.", "删除全部预测历史？无法撤销。", "Xóa toàn bộ lịch sử dự báo? Không hoàn tác được.", "Hapus semua riwayat prediksi? Tidak bisa dibatalkan."},
    {"การ์ด %d/%d", "Card %d/%d", "卡片 %d/%d", "Thẻ %d/%d", "Kartu %d/%d"},
    {"สัญญาณคาดการณ์", "Market Signal", "行情预警信号", "Tín hiệu dự báo", "Sinyal Pasar"},
    {"ค้างไว้", "Pinned", "已固定", "Đã ghim", "Disematkan"},
    {"ความมั่นใจ", "Confidence", "置信度", "Độ tin cậy", "Keyakinan"},
    {"เข้าที่", "Entry", "入场", "Vào lệnh", "Masuk"},
    {"เข้า", "In", "入", "Vào", "In"},
    {"รายการแจ้งเตือน", "Alerted Signals", "已提醒列表", "Danh sách đã báo", "Daftar Dilaporkan"},
    {"รายการที่ข้าม", "Skipped Signals", "已跳过列表", "Danh sách bỏ qua", "Daftar Dilewati"},
    {"ยังไม่มีรายการแจ้งเตือน", "No alerted signals yet", "暂无提醒记录", "Chưa có tín hiệu báo", "Belum ada sinyal"},
    {"ยังไม่มีรายการที่ข้าม", "No skipped signals yet", "暂无跳过记录", "Chưa có mục bỏ qua", "Belum ada dilewati"},
    {"รายละเอียดคาดการณ์", "Signal Details", "预测详情", "Chi tiết dự báo", "Detail Prediksi"},
    {"ไม่มีข้อมูล", "No data", "无数据", "Không có dữ liệu", "Tidak ada data"},
    {"เวลาประเมิน", "Evaluated At", "评估时间", "Thời gian", "Waktu Evaluasi"},
    {"การตัดสินใจ", "Decision", "判断结果", "Quyết định", "Keputusan"},
    {"มุมมอง & ราคา", "Bias & Price", "方向与价格", "Xu hướng & Giá", "Arah & Harga"},
    {"ผลลัพธ์จริง", "Outcome", "实际结果", "Kết quả", "Hasil Aktual"},
    {"เหตุผล: ", "Reason: ", "理由: ", "Lý do: ", "Alasan: "},
    {"ไม่แจ้ง", "Skip", "跳过", "Bỏ qua", "Lewat"},
    {"รอผล", "Open", "待定", "Chờ", "Tunggu"},
    {"กำลังติดตามผลบนกราฟ", "Tracking on chart", "正在跟踪走势", "Đang theo dõi biểu đồ", "Memantau grafik"},
    {"รอวัดผล 12 แท่ง", "Waiting 12 bars", "等待12根K线验证", "Chờ 12 nến", "Menunggu 12 bar"},
    {"เฝ้ากราฟคาดการณ์", "Active Chart Watches", "盯盘列表", "Theo dõi biểu đồ", "Pantauan Grafik"},
    {"ยังไม่มีการเฝ้ากราฟ", "No active chart watches", "暂无盯盘任务", "Chưa có biểu đồ theo dõi", "Belum ada pantauan"},
    {"สั่ง AI เช่น \"เฝ้าทองคำ M15\"", "Say: \"Watch gold M15\"", "说：“盯盘黄金M15”", "Nói: \"Theo dõi vàng M15\"", "Ucap: \"Pantau emas M15\""},
    {"เฝ้า: ", "Watch: ", "盯盘: ", "Theo dõi: ", "Pantau: "},
    {"หยุดเฝ้าสินทรัพย์นี้", "Stop watching", "停止监控此品种", "Ngừng theo dõi", "Hentikan pantauan"},
    {"หยุดเฝ้ากราฟ", "Stop Watch", "停止盯盘", "Ngừng theo dõi", "Stop Pantauan"},
    {"หยุดเฝ้าสินทรัพย์นี้?", "Stop watching this asset?", "停止监控该品种？", "Ngừng theo dõi tài sản này?", "Hentikan pantauan aset ini?"},
    {"หยุดเฝ้า", "Stop", "停止", "Ngừng", "Hentikan"},
    {"สินทรัพย์", "Asset", "品种", "Tài sản", "Aset"},
    {"สัญลักษณ์", "Symbol", "代码", "Mã", "Simbol"},
    {"สถานะ", "Status", "状态", "Trạng thái", "Status"},
    {"กำลังเฝ้ากราฟ (Active)", "Active", "监控中 (活跃)", "Đang theo dõi", "Aktif"},
    {"การตรวจจับ", "Detection", "检测方式", "Phát hiện", "Deteksi"},
    {"ประเมินล่าสุด", "Last Check", "上次评估", "Kiểm tra cuối", "Cek Terakhir"},
    {"รอแท่งปิดถัดไป", "Waiting next bar", "等待下根K线收盘", "Chờ nến đóng tiếp", "Tunggu bar berikut"},
    {"สัญญาณล่าสุด", "Last Signal", "最新信号", "Tín hiệu gần nhất", "Sinyal Terakhir"},
    {"ผลสัญญาณล่าสุด", "Last Outcome", "上次结果", "Kết quả gần nhất", "Hasil Terakhir"},
    {"แจ้งเตือนราคา & สัญญาณ", "Price & Signal Alerts", "价格与指标提醒", "Cảnh báo giá & tín hiệu", "Alarm Harga & Sinyal"},
    {"ขึ้นถึง ", "Above ", "涨至 ", "Vượt ", "Di atas "},
    {"ลงถึง ", "Below ", "跌至 ", "Dưới ", "Di bawah "},
    {"ยังไม่มีการแจ้งเตือนราคา", "No price alerts", "暂无价格提醒", "Chưa có cảnh báo giá", "Belum ada alarm harga"},
    {"สั่ง AI เช่น \"เตือนถ้าทองเกิน 2700\"", "Say: \"Alert if gold > 2700\"", "说：“黄金超2700提醒我”", "Nói: \"Báo khi vàng > 2700\"", "Ucap: \"Ingatkan emas > 2700\""},
    {"เงื่อนไข", "Condition", "条件", "Điều kiện", "Kondisi"},
    {"ระดับ RSI", "RSI Level", "RSI数值", "Mức RSI", "Level RSI"},
    {"ทุก 2 นาที เมื่อแท่งปิด", "Every 2 min on bar close", "每2分钟收盘检测", "Mỗi 2 phút khi đóng nến", "Tiap 2 menit tutup bar"},
    {"แจ้งเมื่อขึ้นถึง", "Alert above", "高于时提醒", "Báo khi vượt", "Alarm jika di atas"},
    {"แจ้งเมื่อลงถึง", "Alert below", "低于时提醒", "Báo khi dưới", "Alarm jika di bawah"},
    {"ราคาที่ตั้งเตือน", "Target Price", "目标价格", "Giá mục tiêu", "Harga Target"},
    {"ตรวจราคา", "Check Interval", "检测频率", "Kiểm tra giá", "Cek Harga"},
    {"ทุก 2 นาที", "Every 2 min", "每2分钟", "Mỗi 2 phút", "Tiap 2 menit"},
    {"เตือนความจำ & ตัวจับเวลา", "Reminders & Timers", "提醒与计时器", "Nhắc nhở & Hẹn giờ", "Pengingat & Timer"},
    {"ตัวจับเวลา", "Timer", "计时器", "Hẹn giờ", "Timer"},
    {"เตือนความจำ", "Reminder", "提醒", "Nhắc nhở", "Pengingat"},
    {"ยังไม่มีรายการเตือน", "No reminders", "暂无提醒", "Chưa có nhắc nhở", "Belum ada pengingat"},
    {"สั่ง AI เช่น \"เตือน 7 โมง\" หรือ \"จับเวลา 5 นาที\"", "Say: \"Remind at 7 AM\" or \"Timer 5 min\"", "说：“7点提醒我”或“倒计时5分钟”", "Nói: \"Nhắc 7 giờ\" hoặc \"Hẹn 5 phút\"", "Ucap: \"Ingatkan jam 7\" / \"Timer 5 mnt\""},
    {"รายการนี้ไม่มีแล้ว", "Item no longer exists", "该项目已不存在", "Mục này không còn", "Item sudah tidak ada"},
    {"ลบไปแล้ว / ครบเวลาแล้ว", "Deleted or finished", "已删除或已完成", "Đã xóa hoặc hết giờ", "Dihapus atau selesai"},
    {"ดังเมื่อ", "Rings at", "响铃时间", "Báo lúc", "Berbunyi pada"},
    {"เหลือเวลา", "Time left", "剩余时间", "Còn lại", "Sisa waktu"},
    {"ครบเวลาแล้ว", "Time's up", "时间到", "Hết giờ", "Waktu habis"},
    {"ข้อความ", "Message", "内容", "Nội dung", "Pesan"},
    {"ข้อความแจ้งเตือน", "Reminder text", "提醒内容", "Nội dung nhắc", "Teks pengingat"},
    {"วัน", "Day", "日期", "Ngày", "Hari"},
    {"เลือกวัน", "Pick Day", "选择日期", "Chọn ngày", "Pilih Hari"},
    {"เวลา", "Time", "时间", "Giờ", "Waktu"},
    {"ชั่วโมง", "Hour", "小时", "Giờ", "Jam"},
    {"นาที", "Minute", "分钟", "Phút", "Menit"},
    {"ทำซ้ำ", "Repeat", "重复", "Lặp lại", "Ulangi"},
    {"ครั้งเดียว", "Once", "仅一次", "Một lần", "Sekali"},
    {"ทุกวัน", "Daily", "每天", "Hàng ngày", "Setiap hari"},
    {"วันทำงาน (จ.–ศ.)", "Weekdays (Mon-Fri)", "工作日 (周一至五)", "Ngày làm việc (T2-T6)", "Hari kerja (Sen-Jum)"},
    {"ทุกสัปดาห์", "Weekly", "每周", "Hàng tuần", "Mingguan"},
    {"วันนี้", "Today", "今天", "Hôm nay", "Hari ini"},
    {"พรุ่งนี้", "Tomorrow", "明天", "Ngày mai", "Besok"},
    {"ไม่ทราบเวลา", "Unknown time", "未知时间", "Không rõ giờ", "Waktu tidak diketahui"},
    {"อีก %ld วินาที", "in %ld sec", "%ld秒后", "còn %ld giây", "%ld dtk lagi"},
    {"อีก %ld นาที", "in %ld min", "%ld分钟后", "còn %ld phút", "%ld mnt lagi"},
    {"อีก %ld ชม. %ld นาที", "in %ldh %ldm", "%ld小时%ld分后", "còn %ldg %ldp", "%ldj %ldm lagi"},

    // Navigation screen
    {"นำทาง", "Navigation", "导航", "Dẫn đường", "Navigasi"},
    {"มือถือไม่ได้เชื่อม", "Phone offline", "手机未连接", "Chưa nối điện thoại", "HP terputus"},
    {"มือถือ • Wi-Fi", "Phone • Wi-Fi", "手机 • Wi-Fi", "ĐT • Wi-Fi", "HP • Wi-Fi"},
    {"มือถือ • USB", "Phone • USB", "手机 • USB", "ĐT • USB", "HP • USB"},
    {"ยังไม่ได้นำทาง", "Not navigating", "未开始导航", "Chưa dẫn đường", "Belum navigasi"},
    {"พูดว่า \"นำทางไป ...\"", "Say \"Navigate to ...\"", "说“导航到...”", "Nói \"Dẫn đường đến...\"", "Ucap \"Navigasi ke...\""},
    {"หรือเริ่มใน Google Maps บนมือถือ", "Or start Google Maps on phone", "或在手机打开Google地图", "Hoặc mở Google Maps trên ĐT", "Atau buka Google Maps di HP"},
    {"ถึง ", "ETA ", "预计 ", "Đến ", "Tiba "},
    {"อีก %.1f กม.", "%.1f km left", "剩余 %.1f 公里", "còn %.1f km", "sisa %.1f km"},
    {"แม่นยำ", "Good", "精准", "Chính xác", "Akurat"},
    {"สัญญาณอ่อน", "Weak", "信号弱", "Tín hiệu yếu", "Sinyal lemah"},

    // Keyboard & KeySettings
    {"เว้นวรรค", "Space", "空格", "Cách", "Spasi"},
    {"เว้น", "Spc", "空格", "Cách", "Spc"},
    {"ตกลง", "OK", "确定", "OK", "OK"},
    {"ตั้งค่า  %d/%d", "Settings  %d/%d", "设置  %d/%d", "Cài đặt  %d/%d", "Atur  %d/%d"},
    {"กด 1 = ถัดไป", "1x = Next", "单击 = 下一项", "Bấm 1 = Tiếp", "1x = Lanjut"},
    {"กด 1 = ถัดไป  •  กด 2 = %s", "1x = Next  •  2x = %s", "单击=下一项 • 双击=%s", "1x = Tiếp • 2x = %s", "1x = Lanjut • 2x = %s"},
    {"กดค้าง = ออก  •  สั่งด้วยเสียงก็ได้", "Hold = Exit  •  Voice works too", "长按 = 退出 • 也支持语音", "Giữ = Thoát • Có thể nói", "Tahan = Keluar • Bisa suara"},
    {"VOL+ = ถัดไป", "VOL+ = Next", "VOL+ = 下一项", "VOL+ = Tiếp", "VOL+ = Lanjut"},
    {"VOL+ = ถัดไป  •  VOL- = %s", "VOL+ = Next  •  VOL- = %s", "VOL+=下一项 • VOL-=%s", "VOL+=Tiếp • VOL-=%s", "VOL+=Lanjut • VOL-=%s"},
    {"BOOT = ออก  •  สั่งด้วยเสียงก็ได้", "BOOT = Exit  •  Voice works too", "BOOT = 退出 • 也支持语音", "BOOT = Thoát • Có thể nói", "BOOT = Keluar • Bisa suara"},

    // System info
    {"เวอร์ชัน %s • %s%s\n", "Ver %s • %s%s\n", "版本 %s • %s%s\n", "Bản %s • %s%s\n", "Versi %s • %s%s\n"},
    {" (สำรอง)", " (fallback)", " (备用)", " (dự phòng)", " (cadangan)"},
    {"เซสชัน: %s • โทเคน/นาที %lu (ลิมิต 65k)\n", "Session: %s • %lu tok/min (65k)\n", "会话: %s • %lu 令牌/分 (限65k)\n", "Phiên: %s • %lu tok/phút (65k)\n", "Sesi: %s • %lu tok/mnt (65k)\n"},
    {"พัก", "sleep", "休眠", "ngủ", "tidur"},
    {"พร้อม", "ready", "就绪", "sẵn sàng", "siap"},
    {"กำลังเชื่อมต่อ", "connecting", "连接中", "đang nối", "menghubung"},
    {"ปิด", "off", "关闭", "tắt", "mati"},
    {"ความจำ %u • กราฟ %u • งาน %u • แจ้งเตือน %u\n", "Mem %u • Graph %u • Tasks %u • Alerts %u\n", "记忆 %u • 图谱 %u • 任务 %u • 提醒 %u\n", "Nhớ %u • Đồ thị %u • Việc %u • Nhắc %u\n", "Memori %u • Graf %u • Tugas %u • Alarm %u\n"},
    {"แบตเตอรี่ %d%% • เปิดมา %lu นาที", "Battery %d%% • Up %lu min", "电量 %d%% • 运行 %lu 分钟", "Pin %d%% • Bật %lu phút", "Baterai %d%% • Aktif %lu mnt"},
    {"ไฟจาก USB • เปิดมา %lu นาที", "USB Power • Up %lu min", "USB供电 • 运行 %lu 分钟", "Nguồn USB • Bật %lu phút", "Daya USB • Aktif %lu mnt"},
};

}  // namespace

const char* id(Lang l) { return kIds[langIdx(l)]; }
const char* nativeName(Lang l) { return kNativeNames[langIdx(l)]; }
const char* nativeShort(Lang l) { return kNativeShort[langIdx(l)]; }

int parseUiLang(const char* s) {
    if (!s || !*s) return -1;
    if (s[0] >= '0' && s[0] <= '4' && s[1] == '\0') return s[0] - '0';
    // Match prefix before '-' or '_' (e.g. "zh-CN", "vi-VN", "en_US")
    char base[16];
    size_t n = 0;
    while (s[n] && s[n] != '-' && s[n] != '_' && s[n] != ' ' && n + 1 < sizeof(base)) {
        base[n] = (char)tolower((unsigned char)s[n]);
        n++;
    }
    base[n] = '\0';
    for (size_t i = 0; i < kN; i++) {
        if (!strcmp(base, kIds[i])) return (int)i;
    }
    if (eqNoCase(base, "cn") || eqNoCase(base, "cmn") || eqNoCase(s, "chinese") || eqNoCase(s, "mandarin") ||
        strstr(s, "中文") || strstr(s, "จีน"))
        return (int)Lang::Zh;
    if (eqNoCase(base, "thai") || strstr(s, "ไทย")) return (int)Lang::Th;
    if (eqNoCase(base, "english") || strstr(s, "อังกฤษ")) return (int)Lang::En;
    if (eqNoCase(base, "vietnamese") || eqNoCase(base, "vn") || strstr(s, "Tiếng Việt") || strstr(s, "tiếng việt") ||
        strstr(s, "เวียดนาม"))
        return (int)Lang::Vi;
    if (eqNoCase(base, "indonesian") || eqNoCase(base, "indo") || eqNoCase(base, "bahasa") ||
        strstr(s, "Indonesia") || strstr(s, "indonesia") || strstr(s, "อินโด"))
        return (int)Lang::Id;
    return -1;
}

const char* aiId(uint8_t aiLang) {
    return kAiIds[aiLang < (uint8_t)AiLang::Count ? aiLang : 0];
}

const char* aiLabel(uint8_t aiLang, Lang ui) {
    return kAiLabels[aiLang < (uint8_t)AiLang::Count ? aiLang : 0][langIdx(ui)];
}

const char* aiBcp47(uint8_t aiLang) {
    return kAiBcp47[aiLang < (uint8_t)AiLang::Count ? aiLang : 0];
}

const uint8_t* aiDisplayOrder(size_t& count) {
    count = (size_t)AiLang::Count;
    return kAiOrder;
}

int parseAiLang(const char* s) {
    if (!s || !*s) return -1;
    if (s[0] >= '0' && s[0] <= '6' && s[1] == '\0') return s[0] - '0';
    if (eqNoCase(s, "lo") || eqNoCase(s, "lao") || strstr(s, "ລາວ")) return (int)AiLang::Lao;
    if (eqNoCase(s, "auto") || strstr(s, "อัตโนมัติ") || strstr(s, "自动") || strstr(s, "Tự động") ||
        strstr(s, "tự động") || strstr(s, "Otomatis") || strstr(s, "otomatis"))
        return (int)AiLang::Auto;
    const int u = parseUiLang(s);
    if (u >= 0) return (int)uiToAiLang((Lang)u);
    return -1;
}

uint8_t uiToAiLang(Lang l) {
    switch (l) {
        case Lang::En: return (uint8_t)AiLang::English;
        case Lang::Zh: return (uint8_t)AiLang::Chinese;
        case Lang::Vi: return (uint8_t)AiLang::Vietnamese;
        case Lang::Id: return (uint8_t)AiLang::Indonesian;
        default: return (uint8_t)AiLang::Thai;
    }
}

Lang aiToUiLang(uint8_t aiLang, Lang fallback) {
    switch ((AiLang)aiLang) {
        case AiLang::Thai: return Lang::Th;
        case AiLang::English: return Lang::En;
        case AiLang::Chinese: return Lang::Zh;
        case AiLang::Vietnamese: return Lang::Vi;
        case AiLang::Indonesian: return Lang::Id;
        default: return fallback;
    }
}

const char* weekdayName(int wday, bool shortForm, Lang l) {
    const int w = ((wday % 7) + 7) % 7;
    return shortForm ? kWdayShort[langIdx(l)][w] : kWdayFull[langIdx(l)][w];
}

const char* monthName(int mon0, bool shortForm, Lang l) {
    const int m = ((mon0 % 12) + 12) % 12;
    return shortForm ? kMonthShort[langIdx(l)][m] : kMonthFull[langIdx(l)][m];
}

void formatDateLong(char* out, size_t cap, int wday, int day, int mon0, int year, Lang l) {
    const int m = ((mon0 % 12) + 12) % 12;
    switch (l) {
        case Lang::Zh:
            snprintf(out, cap, "%d年%d月%d日 %s", year, m + 1, day, weekdayName(wday, false, l));
            break;
        case Lang::En:
            snprintf(out, cap, "%s, %d %s %d", weekdayName(wday, true, l), day, monthName(m, true, l), year);
            break;
        case Lang::Vi:
            snprintf(out, cap, "%s, %d/%d/%d", weekdayName(wday, false, l), day, m + 1, year);
            break;
        case Lang::Id:
            snprintf(out, cap, "%s, %d %s %d", weekdayName(wday, false, l), day, monthName(m, true, l), year);
            break;
        default:
            snprintf(out, cap, "วัน%sที่ %d %s %d", weekdayName(wday, false, l), day, monthName(m, false, l),
                     year + 543);
            break;
    }
}

void formatDateShort(char* out, size_t cap, int wday, int day, int mon0, Lang l) {
    const int m = ((mon0 % 12) + 12) % 12;
    switch (l) {
        case Lang::Zh:
            snprintf(out, cap, "%d月%d日 %s", m + 1, day, weekdayName(wday, true, l));
            break;
        case Lang::Vi:
            snprintf(out, cap, "%s %d/%d", weekdayName(wday, true, l), day, m + 1);
            break;
        default:
            snprintf(out, cap, "%s %d %s", weekdayName(wday, true, l), day, monthName(m, true, l));
            break;
    }
}

void formatDayMonthTime(char* out, size_t cap, int day, int mon0, int hh, int mm, Lang l) {
    const int m = ((mon0 % 12) + 12) % 12;
    if (l == Lang::Zh) snprintf(out, cap, "%d月%d日 %02d:%02d", m + 1, day, hh, mm);
    else if (l == Lang::Vi) snprintf(out, cap, "%d/%d %02d:%02d", day, m + 1, hh, mm);
    else snprintf(out, cap, "%d %s %02d:%02d", day, monthName(m, true, l), hh, mm);
}

void formatClockHM(char* out, size_t cap, int hh, int mm, Lang l) {
    if (l == Lang::Th) snprintf(out, cap, "%02d:%02d น.", hh, mm);
    else snprintf(out, cap, "%02d:%02d", hh, mm);
}

const char* wxDescribe(int code, Lang l) {
    switch (code) {
        case 0: return pick(l, "ท้องฟ้าแจ่มใส", "Clear sky", "晴朗", "Trời quang", "Cerah");
        case 1: return pick(l, "ส่วนใหญ่แจ่มใส", "Mainly clear", "大部晴朗", "Ít mây", "Sebagian cerah");
        case 2: return pick(l, "มีเมฆบางส่วน", "Partly cloudy", "多云", "Có mây", "Berawan sebagian");
        case 3: return pick(l, "เมฆมาก", "Overcast", "阴天", "Nhiều mây", "Mendung");
        case 45:
        case 48: return pick(l, "มีหมอก", "Foggy", "有雾", "Có sương mù", "Berkabut");
        case 51:
        case 53:
        case 55: return pick(l, "ฝนปรอยๆ", "Drizzle", "毛毛雨", "Mưa phùn", "Gerimis");
        case 56:
        case 57: return pick(l, "ฝนปรอยเยือกแข็ง", "Freezing drizzle", "冻毛毛雨", "Mưa phùn băng", "Gerimis beku");
        case 61: return pick(l, "ฝนตกเล็กน้อย", "Light rain", "小雨", "Mưa nhỏ", "Hujan ringan");
        case 63: return pick(l, "ฝนตกปานกลาง", "Moderate rain", "中雨", "Mưa vừa", "Hujan sedang");
        case 65: return pick(l, "ฝนตกหนัก", "Heavy rain", "大雨", "Mưa to", "Hujan lebat");
        case 66:
        case 67: return pick(l, "ฝนเยือกแข็ง", "Freezing rain", "冻雨", "Mưa đá lạnh", "Hujan beku");
        case 71:
        case 73:
        case 75:
        case 77: return pick(l, "หิมะตก", "Snow", "下雪", "Có tuyết", "Bersalju");
        case 80: return pick(l, "ฝนตกเป็นช่วงๆ", "Light showers", "阵雨", "Mưa rào nhẹ", "Hujan rintik");
        case 81: return pick(l, "ฝนตกเป็นช่วงปานกลาง", "Moderate showers", "中阵雨", "Mưa rào vừa", "Hujan lokal");
        case 82: return pick(l, "ฝนตกหนักเป็นช่วง", "Heavy showers", "大阵雨", "Mưa rào to", "Hujan deras");
        case 85:
        case 86: return pick(l, "หิมะเป็นช่วงๆ", "Snow showers", "阵雪", "Tuyết rào", "Salju lokal");
        case 95: return pick(l, "พายุฝนฟ้าคะนอง", "Thunderstorm", "雷暴", "Giông bão", "Badai petir");
        case 96:
        case 99: return pick(l, "พายุฝนฟ้าคะนอง ลูกเห็บ", "Thunderstorm & hail", "雷暴冰雹", "Giông có mưa đá", "Badai & hujan es");
        default: return pick(l, "ไม่ทราบสภาพอากาศ", "Unknown weather", "未知天气", "Không rõ thời tiết", "Cuaca tak dikenal");
    }
}

const char* tr(S id, Lang l) {
    const size_t idx = (size_t)id;
    if (idx >= (size_t)S::Count) return "";
    return kStr[idx][langIdx(l)];
}

const char* wifiReason(uint8_t r, Lang l) {
    // Numeric values match ESP-IDF wifi_err_reason_t (portable for host_tests)
    switch (r) {
        case 2:    // WIFI_REASON_AUTH_EXPIRE
            return tr(S::WifiErrRefused, l);
        case 202:  // WIFI_REASON_AUTH_FAIL
        case 15:   // WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
        case 204:  // WIFI_REASON_HANDSHAKE_TIMEOUT
            return tr(S::WifiErrAuth, l);
        case 201:  // WIFI_REASON_NO_AP_FOUND
            return tr(S::WifiErrNotFound, l);
        case 200:  // WIFI_REASON_BEACON_TIMEOUT
            return tr(S::WifiErrWeak, l);
        case 5:    // WIFI_REASON_ASSOC_TOOMANY
            return tr(S::WifiErrFull, l);
        case 39:   // WIFI_REASON_TIMEOUT
        case 205:  // WIFI_REASON_CONNECTION_FAIL
            return tr(S::WifiErrNoReply, l);
        default:
            return tr(S::WifiErrGeneric, l);
    }
}

}  // namespace uilang
