/**
 * @file SettingsScreens.cpp
 * @brief Settings menu and pickers built on ListScreen / KeyboardScreen
 */

#include "SettingsScreens.h"

#include <WiFi.h>
#include <math.h>

#include <algorithm>
#include <vector>

#include "../agent/Personas.h"
#include "../agent/WebTools.h"
#include "../agent/WifiLink.h"
#include "../app/AppConfig.h"
#include "../app/Settings.h"
#include "../audio/WakeWordCatalog.h"
#include "../system/OtaUpdater.h"
#include "../util/TextWrap.h"
#include "KeyboardScreen.h"
#include "LangScreen.h"
#include "ListScreen.h"
#include "RadioScreen.h"
#include "../audio/RadioPlayer.h"
#include "../util/PsramAlloc.h"
#include "../util/AnticStats.h"
#include "../util/UiLang.h"
#include "../util/PayQr.h"

namespace {

using uilang::S;

ListScreen gMenu;
ListScreen gPicker;
ListScreen gSubPicker;
ListScreen gWifi;
ListScreen gWifiKnown;
ListScreen gMemory;
ListScreen gUpdate;
ConfirmScreen gConfirm;
InfoScreen gInfo;
CalibrationScreen gCalibration;

// Target positions (screen coordinates): top-left, top-right, bottom-left
const int16_t kTargets[3][2] = {{40, 44}, {280, 44}, {40, 200}};

uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

String maskKey(const char* key) {
    const size_t n = strlen(key);
    if (n == 0) return uilang::tr(S::NotSet);
    if (n < 10) return "****";
    return String(key).substring(0, 4) + "..." + String(key).substring(n - 4);
}

const char* sleepLabel(uint8_t m) {
    static char buf[32];
    if (m == 0) return uilang::tr(S::SleepNever);
    snprintf(buf, sizeof(buf), "%u %s", (unsigned)m, uilang::tr(S::Minutes));
    return buf;
}

void markCustom(SettingsData& d) { strncpy(d.profile, "custom", sizeof(d.profile)); }

// ------------------------------------------------------------
// Pickers
// ------------------------------------------------------------

void openProfiles() {
    gPicker.setup(uilang::tr(S::ProfileTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (size_t i = 0; i < persona::kProfileCount; i++) {
            const persona::Profile& p = persona::kProfiles[i];
            ListScreen::Item& it = l.add(p.agentName, persona::profileSummary(i), [id = p.id]() {
                gSettings.update([&](SettingsData& d) { Settings::applyProfile(d, id); });
                gUi.pop();
            });
            it.checked = !strcmp(s.profile, p.id);
            const persona::EyeColor& c = persona::kEyeColors[p.eyeColor];
            it.hasSwatch = true;
            it.swatch = rgb565(c.r, c.g, c.b);
        }
    });
    gUi.push(&gPicker);
}

void openVoices() {
    gPicker.setup(uilang::tr(S::VoicesTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        int sel = 0;
        for (size_t i = 0; i < persona::kVoiceCount; i++) {
            const persona::VoiceInfo& v = persona::kVoices[i];
            const char* gStr = v.gender == persona::kFemale ? uilang::tr(S::GenderFemaleShort)
                                                            : uilang::tr(S::GenderMaleShort);
            String value = String(gStr) + " • " + persona::voiceStyle(v);
            ListScreen::Item& it = l.add(v.name, value, [name = v.name]() {
                gSettings.update([&](SettingsData& d) {
                    strncpy(d.voice, name, sizeof(d.voice) - 1);
                    markCustom(d);
                });
                gUi.pop();
            });
            if (!strcasecmp(s.voice, v.name)) {
                it.checked = true;
                sel = (int)i;
            }
        }
        l.reveal(sel);
    });
    gUi.push(&gPicker);
}

void openPersonalities() {
    gPicker.setup(uilang::tr(S::PersonalityTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (size_t i = 0; i < persona::kPersonalityCount; i++) {
            ListScreen::Item& it = l.add(persona::personalityName(i), "", [i]() {
                gSettings.update([&](SettingsData& d) {
                    d.personality = (uint8_t)i;
                    markCustom(d);
                });
                gUi.pop();
            });
            it.checked = s.personality == i;
        }
    });
    gUi.push(&gPicker);
}

static const char* const kAddressNames[4] = {"ไม่เลือก", "เค้า / ตัวเอง", "เธอ / ฉัน", "พี่ / น้อง"};
static const char* const kUserGenderNames[3] = {"ไม่ระบุ", "ชาย", "หญิง"};

void openAddress() {
    gPicker.setup("คำเรียก", [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (uint8_t i = 0; i < 4; i++) {
            ListScreen::Item& it = l.add(kAddressNames[i], "", [i]() {
                gSettings.update([&](SettingsData& d) { d.address = i; });
                gUi.pop();
            });
            it.checked = s.address == i;
        }
    });
    gUi.push(&gPicker);
}

void openUserGender() {
    gPicker.setup("เพศผู้ใช้งาน", [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (uint8_t i = 0; i < 3; i++) {
            ListScreen::Item& it = l.add(kUserGenderNames[i], "", [i]() {
                gSettings.update([&](SettingsData& d) { d.userGender = i; });
                gUi.pop();
            });
            it.checked = s.userGender == i;
        }
    });
    gUi.push(&gPicker);
}

void openGender() {
    gPicker.setup(uilang::tr(S::GenderTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (uint8_t g = 0; g < persona::kGenderCount; g++) {
            ListScreen::Item& it = l.add(persona::genderName((persona::Gender)g), "", [g]() {
                gSettings.update([&](SettingsData& d) {
                    d.gender = g;
                    markCustom(d);
                });
                gUi.pop();
            });
            it.checked = s.gender == g;
        }
    });
    gUi.push(&gPicker);
}

void openEyeColors() {
    gPicker.setup(uilang::tr(S::EyeColorTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (size_t i = 0; i < persona::kEyeColorCount; i++) {
            const persona::EyeColor& c = persona::kEyeColors[i];
            ListScreen::Item& it = l.add(persona::eyeColorName(i), "", [i]() {
                gSettings.update([&](SettingsData& d) { d.eyeColor = (uint8_t)i; });
                gUi.pop();
            });
            it.checked = s.eyeColor == i;
            it.hasSwatch = true;
            it.swatch = rgb565(c.r, c.g, c.b);
        }
    });
    gUi.push(&gPicker);
}

void openModels() {
    gPicker.setup(uilang::tr(S::AiModelTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const S kNotes[] = {S::ModelNote0, S::ModelNote1, S::ModelNote2, S::ModelNote3, S::ModelNote4};
        static_assert(sizeof(kNotes) / sizeof(kNotes[0]) == (size_t)LiveModel::Count, "notes size mismatch");
        for (uint8_t m = 0; m < (uint8_t)LiveModel::Count; m++) {
            ListScreen::Item& it = l.add(liveModelLabel(m), uilang::tr(kNotes[m]), [m]() {
                gSettings.update([&](SettingsData& d) { d.model = m; });
                gUi.pop();
            });
            it.checked = s.model == m;
        }
    });
    gUi.push(&gPicker);
}

void openNumberPicker(const char* title, int from, int to, int step, int current, const char* suffix,
                      std::function<void(int)> apply) {
    gPicker.setup(title, [=](ListScreen& l) {
        int sel = 0, idx = 0;
        for (int v = from; v <= to; v += step, idx++) {
            ListScreen::Item& it = l.add(String(v) + suffix, "", [=]() {
                apply(v);
                gUi.pop();
            });
            if (v == current) {
                it.checked = true;
                sel = idx;
            }
        }
        l.reveal(sel);
    });
    gUi.push(&gPicker);
}

void openSleep() {
    gPicker.setup(uilang::tr(S::SleepTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const uint8_t opts[] = {1, 3, 5, 10, 30, 0};
        for (uint8_t m : opts) {
            ListScreen::Item& it =
                l.add(sleepLabel(m), m ? uilang::tr(S::SleepSaveTokens) : uilang::tr(S::SleepAlwaysOn), [m]() {
                    gSettings.update([&](SettingsData& d) { d.sleepMinutes = m; });
                    gUi.pop();
                });
            it.checked = s.sleepMinutes == m;
        }
    });
    gUi.push(&gPicker);
}

void openClockMode() {
    gPicker.setup(uilang::tr(S::ClockModeTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const uint8_t opts[] = {1, 3, 5, 10, 30, 0};
        static char label[6][40];
        for (int i = 0; i < 6; i++) {
            const uint8_t m = opts[i];
            if (m) snprintf(label[i], sizeof(label[i]), uilang::tr(S::ClockModeAfterFmt), (unsigned)m);
            else snprintf(label[i], sizeof(label[i]), "%s", uilang::tr(S::ClockModeOff));
            ListScreen::Item& it =
                l.add(label[i], m ? uilang::tr(S::ClockModeOnHint) : uilang::tr(S::ClockModeOffHint), [m]() {
                    gSettings.update([&](SettingsData& d) { d.clockMinutes = m; });
                    gUi.pop();
                });
            it.checked = s.clockMinutes == m;
        }
    });
    gUi.push(&gPicker);
}

void openUiLanguage() {
    gPicker.setup(uilang::tr(S::UiLanguageTitle), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::UiLanguageTitle));
        const SettingsData s = gSettings.get();
        for (uint8_t i = 0; i < (uint8_t)uilang::Lang::Count; i++) {
            ListScreen::Item& it = l.add(uiLanguageLabel(i), uilang::tr(S::UiLanguageHint), [i]() {
                gSettings.update([&](SettingsData& d) { Settings::setUiLanguage(d, i); });
                gUi.pop();
            });
            it.checked = s.uiLanguage == i;
        }
    });
    gUi.push(&gPicker);
}

// T116: the language the assistant speaks (5 languages + Auto)
void openLanguage() {
    gPicker.setup(uilang::tr(S::AiLanguageTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        size_t n = 0;
        const uint8_t* ord = uilang::aiDisplayOrder(n);
        for (size_t k = 0; k < n; k++) {
            const uint8_t i = ord[k];
            ListScreen::Item& it = l.add(aiLanguageLabel(i), aiLanguageId(i), [i]() {
                gSettings.update([&](SettingsData& d) { d.language = i; });
                gUi.pop();
            });
            it.checked = s.language == i;
        }
    });
    gUi.push(&gPicker);
}

void openThinking() {
    gPicker.setup(uilang::tr(S::ThinkingTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const S kLbl[] = {S::ThinkLow, S::ThinkMed, S::ThinkHigh};
        for (uint8_t t = 0; t < 3; t++) {
            ListScreen::Item& it = l.add(uilang::tr(kLbl[t]), thinkingLevelId(t), [t]() {
                gSettings.update([&](SettingsData& d) { d.thinking = t; });
                gUi.pop();
            });
            it.checked = s.thinking == t;
        }
    });
    gUi.push(&gPicker);
}

void editText(const char* title, const char* current, size_t maxBytes, bool password, bool ascii,
              std::function<void(SettingsData&, const String&)> store) {
    KeyboardScreen::Options o;
    o.title = title;
    o.initial = current;
    o.maxBytes = maxBytes;
    o.password = password;
    o.asciiOnly = ascii;
    gKeyboard.open(o, [store](const String& text) { gSettings.update([&](SettingsData& d) { store(d, text); }); });
}

// ------------------------------------------------------------
// Wi-Fi
// ------------------------------------------------------------

struct Net {
    String ssid;
    int rssi;
    bool open;
};
std::vector<Net> gNets;
bool gScanning = false;
bool gScanFailed = false;

void startScan() {
    if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
    WiFi.scanDelete();
    gScanFailed = WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED;
    gScanning = !gScanFailed;
}

void askWifiPassword(const String& ssid) {
    KeyboardScreen::Options o;
    static String title;
    title = String(uilang::tr(S::WifiPassPromptPrefix)) + ssid;
    o.title = title.c_str();
    o.maxBytes = 64;
    o.password = true;
    gKeyboard.open(o, [ssid](const String& pass) {
        gSettings.update([&](SettingsData& d) {
            strncpy(d.wifiSsid, ssid.c_str(), sizeof(d.wifiSsid) - 1);
            d.wifiSsid[sizeof(d.wifiSsid) - 1] = '\0';
            strncpy(d.wifiPass, pass.c_str(), sizeof(d.wifiPass) - 1);
            d.wifiPass[sizeof(d.wifiPass) - 1] = '\0';
        });
        gUi.pop();  // back from the network list to the menu
    });
}

/** The network really joined ("" = none): a remembered one while the configured one is away (T099/T102). */
String joinedSsid() {
    return WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
}

/** A list showing the connection rebuilds itself when the board joins / leaves / switches network (T102). */
bool joinedChanged(uint32_t now) {
    static uint32_t lastCheck = 0;
    static String last;
    if (now - lastCheck < 1000) return false;
    lastCheck = now;
    const String j = joinedSsid();
    if (j == last) return false;
    last = j;
    return true;
}

/**
 * Networks the board joined before (T099): it switches to the strongest of them in range by itself when the
 * configured one cannot be reached. Tap = forget (the password goes with it).
 */
void openKnownWifi() {
    gWifiKnown.setup(uilang::tr(S::WifiRememberedTitle), [](ListScreen& l) {
        const wifiknown::List known = gSettings.knownWifi();
        const SettingsData s = gSettings.get();
        const String joined = joinedSsid();
        l.add(uilang::tr(S::WifiRememberedHint), uilang::tr(S::WifiRememberedSub), nullptr);  // T099 / T103
        for (size_t i = 0; i < known.size(); i++) {
            const String ssid = known.at(i).ssid;
            const bool primary = ssid == s.wifiSsid;
            const bool on = ssid == joined;
            String value = on ? String(uilang::tr(S::WifiConnectedTag)) + " • " : "";
            value += primary ? String(uilang::tr(S::WifiPrimary)) + " • " + uilang::tr(S::WifiTapForget)
                             : String(uilang::tr(S::WifiTapForget));
            ListScreen::Item& it = l.add(ssid, value, [ssid]() {
                static char text[192];
                snprintf(text, sizeof(text), uilang::tr(S::WifiForgetConfirmFmt), ssid.c_str());
                gConfirm.ask(uilang::tr(S::WifiForgetTitle), text, uilang::tr(S::WifiForgetBtn), [ssid]() {
                    gSettings.forgetWifi(ssid.c_str());
                    gWifiKnown.rebuild();
                });
            });
            it.checked = on;
        }
    });
    gUi.push(&gWifiKnown);
}

void openWifi() {
    gWifi.setup("Wi-Fi", [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        // what is really joined - it is not always the configured network (T102: the menu used to tick that one)
        const String joined = joinedSsid();
        const uint8_t primaryReason = gWifiPrimaryReason.load();
        if (joined.length()) {
            l.add(String(uilang::tr(S::WifiConnectedTo)) + joined,
                  joined == s.wifiSsid
                      ? String(uilang::tr(S::WifiPrimary))
                      : String(uilang::tr(S::WifiRemembered)) + " • " + uilang::tr(S::WifiPrimary) + " \"" +
                            String(s.wifiSsid) + "\"",
                  nullptr);
        } else if (s.wifiSsid[0]) {
            l.add(uilang::tr(S::WifiNotConnected),
                  String(uilang::tr(S::WifiConnectingTo)) + "\"" + String(s.wifiSsid) + "\"" +
                      (primaryReason ? String(" • ") + uilang::wifiReason(primaryReason) : String("")),
                  nullptr);
        }
        if (gScanning) {
            l.add(uilang::tr(S::WifiScanning), "", nullptr);
        } else if (gScanFailed) {
            l.add(uilang::tr(S::WifiScanFailed), uilang::tr(S::WifiTapRetry), []() {
                startScan();
                gWifi.rebuild();
            });
        }
        for (const Net& n : gNets) {
            const char* q = n.rssi > -60 ? uilang::tr(S::WifiSigStrong)
                                         : (n.rssi > -72 ? uilang::tr(S::WifiSigMed) : uilang::tr(S::WifiSigWeak));
            const bool remembered = gSettings.isKnownWifi(n.ssid.c_str());
            const bool primary = n.ssid == s.wifiSsid;
            const bool on = n.ssid == joined;
            const bool wrongPass = primary && !on && !n.open && wifiReasonIsAuth(primaryReason);
            String value = String(q) + (n.open ? String(" • ") + uilang::tr(S::WifiOpen) : "");
            if (on) value += String(" • ") + uilang::tr(S::WifiConnectedTag);
            else if (wrongPass) value += String(" • ") + uilang::tr(S::WifiWrongPassTag);
            else if (primary) value += String(" • ") + uilang::tr(S::WifiPrimaryTapTag);
            else if (remembered) value += String(" • ") + uilang::tr(S::WifiSavedTag);
            ListScreen::Item& it = l.add(n.ssid, value, [n, primary, on, wrongPass]() {
                if (primary && !wrongPass && (!on || n.open)) {
                    if (!on) gWifiJoinPrimaryNow = true;
                    gUi.pop();
                    return;
                }
                if (primary) {
                    askWifiPassword(n.ssid);
                    return;
                }
                const wifiknown::List saved = gSettings.knownWifi();
                const int i = saved.find(n.ssid.c_str());
                if (i >= 0) {
                    gSettings.update([&](SettingsData& d) {
                        strncpy(d.wifiSsid, saved.at((size_t)i).ssid, sizeof(d.wifiSsid) - 1);
                        d.wifiSsid[sizeof(d.wifiSsid) - 1] = '\0';
                        strncpy(d.wifiPass, saved.at((size_t)i).pass, sizeof(d.wifiPass) - 1);
                        d.wifiPass[sizeof(d.wifiPass) - 1] = '\0';
                    });
                    gUi.pop();
                } else if (n.open) {
                    gSettings.update([&](SettingsData& d) {
                        strncpy(d.wifiSsid, n.ssid.c_str(), sizeof(d.wifiSsid) - 1);
                        d.wifiPass[0] = '\0';
                    });
                    gUi.pop();
                } else {
                    askWifiPassword(n.ssid);
                }
            });
            it.checked = on;
        }
        l.add(uilang::tr(S::WifiRescan), "", []() {
            startScan();
            gWifi.rebuild();
        });
        const size_t known = gSettings.knownWifiCount();
        if (known) {
            char nb[40];
            snprintf(nb, sizeof(nb), uilang::tr(S::WifiNetworksCountFmt), (unsigned)known);
            l.addSubmenu(uilang::tr(S::WifiRememberedTitle), nb, openKnownWifi);
        }
        l.add(uilang::tr(S::WifiManualSsid), "", []() {
            KeyboardScreen::Options o;
            o.title = uilang::tr(S::WifiSsidPrompt);
            o.maxBytes = 32;
            gKeyboard.open(o, [](const String& ssid) {
                if (ssid.length()) askWifiPassword(ssid);
            });
        });
    });
    gWifi.onTick = [](ListScreen& l, uint32_t now) {
        if (joinedChanged(now)) l.rebuild();
        if (!gScanning) return;
        const int16_t n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) return;
        gScanning = false;
        gNets.clear();
        if (n == WIFI_SCAN_FAILED) {
            gScanFailed = true;
        } else {
            for (int i = 0; i < n; i++) {
                const String ssid = WiFi.SSID(i);
                if (!ssid.length()) continue;
                bool dup = false;
                for (const Net& e : gNets) dup |= e.ssid == ssid;
                if (!dup) gNets.push_back(Net{ssid, WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN});
            }
            std::sort(gNets.begin(), gNets.end(), [](const Net& a, const Net& b) { return a.rssi > b.rssi; });
            WiFi.scanDelete();
        }
        l.rebuild();
    };
    startScan();
    gUi.push(&gWifi);
}

// ------------------------------------------------------------
// Memory
// ------------------------------------------------------------

// Firmware update from GitHub Releases (system/OtaUpdater): settings, memory and the SD card stay
void openUpdate() {
    gUpdate.setup(uilang::tr(S::OtaTitle), [](ListScreen& l) {
        l.add(uilang::tr(S::OtaCurrentVer), FIRMWARE_VERSION, nullptr);
        const OtaUpdater::State st = gOta.state();
        const String latest = gOta.latest();
        char buf[64];
        switch (st) {
            case OtaUpdater::State::Checking:
                l.add(uilang::tr(S::OtaChecking), "", nullptr);
                break;
            case OtaUpdater::State::UpToDate:
                if (latest.length()) snprintf(buf, sizeof(buf), uilang::tr(S::OtaLatestFmt), latest.c_str());
                else buf[0] = '\0';
                l.add(uilang::tr(S::OtaUpToDate), buf, nullptr);
                break;
            case OtaUpdater::State::Available:
                snprintf(buf, sizeof(buf), uilang::tr(S::OtaInstallFmt), latest.c_str());
                l.add(buf, uilang::tr(S::OtaInstallHint), []() {
                    gConfirm.ask(uilang::tr(S::OtaTitle), uilang::tr(S::OtaInstallConfirm),
                                 uilang::tr(S::OtaInstallBtn), []() { gOta.requestInstall(); });
                }).valueColor = ui::OK;
                break;
            case OtaUpdater::State::Downloading:
                snprintf(buf, sizeof(buf), uilang::tr(S::OtaDownloadingFmt), (int)gOta.progress());
                l.add(buf, uilang::tr(S::OtaDoNotPowerOff), nullptr);
                break;
            case OtaUpdater::State::Ready:
                l.add(uilang::tr(S::OtaInstalledRestart), "", nullptr);
                break;
            case OtaUpdater::State::Error:
                l.add(uilang::tr(S::Failed), gOta.error(), nullptr).valueColor = ui::WARN;
                break;
            default:
                break;
        }
        if (!gOta.busy() && st != OtaUpdater::State::Available) {
            l.add(uilang::tr(S::OtaCheckNow), uilang::tr(S::OtaFromGithub), []() {
                gOta.requestCheck();
                gUpdate.rebuild();
            });
        }
        if (gOta.pendingVerify()) l.add(uilang::tr(S::OtaVerifying), uilang::tr(S::OtaVerifyingHint), nullptr);
    });
    // follow the updater (state / download percentage) while the page is open
    gUpdate.onTick = [](ListScreen& l, uint32_t now) {
        static uint32_t last = 0;
        static uint8_t seenState = 255, seenPct = 255;
        if (now - last < 300) return;
        last = now;
        const uint8_t s = (uint8_t)gOta.state(), p = gOta.progress();
        if (s != seenState || p != seenPct) {
            seenState = s;
            seenPct = p;
            l.rebuild();
        }
    };
    gUi.push(&gUpdate);
}

void openMemory() {
    gMemory.setup(uilang::tr(S::CatMemory), [](ListScreen& l) {
        l.add(uilang::tr(S::ClearMemoryTitle), "facts + graph", []() {
            gConfirm.ask(uilang::tr(S::ClearMemoryTitle), uilang::tr(S::ClearMemoryConfirm),
                         uilang::tr(S::DeleteAll), []() {
                             if (gUi.host()) gUi.host()->uiClearMemory();
                         });
        }).valueColor = ui::ERR;
        l.add(uilang::tr(S::ClearHistoryTitle), "episodes", []() {
            gConfirm.ask(uilang::tr(S::ClearHistoryTitle), uilang::tr(S::ClearHistoryConfirm),
                         uilang::tr(S::DeleteAll), []() {
                             if (gUi.host()) gUi.host()->uiClearHistory();
                         });
        }).valueColor = ui::ERR;
    });
    gUi.push(&gMemory);
}

// ------------------------------------------------------------
// Screensaver Clock Themes, Weather City & Battery Mode Pickers
// ------------------------------------------------------------

void openClockThemes() {
    gPicker.setup(uilang::tr(S::ClockThemeTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const S kHints[] = {S::ClockHint0, S::ClockHint1, S::ClockHint2, S::ClockHint3,
                                   S::ClockHint4, S::ClockHint5, S::ClockHint6};
        static_assert(sizeof(kHints) / sizeof(kHints[0]) == kClockThemeCount, "one hint per clock theme");
        for (uint8_t i = 0; i < kClockThemeCount; i++) {
            ListScreen::Item& it = l.add(clockThemeLabel(i), uilang::tr(kHints[i]), [i]() {
                gSettings.update([&](SettingsData& d) { d.clockTheme = i; });
                gUi.pop();
            });
            it.checked = (s.clockTheme % kClockThemeCount) == i;
        }
    });
    gUi.push(&gPicker);
}

// T145: the wake word, one at a time - the agent swaps it at once (no reboot).
static void openWakeWords() {
    gPicker.setup(uilang::tr(S::WakeWordTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (uint8_t i = 0; i < wakewords::count(); i++) {
            const wakewords::Word* w = wakewords::at(i);
            if (gUi.host() && !gUi.host()->uiHasWakeWord(w->model)) continue;
            ListScreen::Item& it =
                l.add(w->label, w->tts ? uilang::tr(S::WakeWordTts) : uilang::tr(S::WakeWordReal), [i]() {
                    gSettings.update([&](SettingsData& d) { d.wakeWord = i; });
                    gUi.pop();
                });
            it.checked = s.wakeWord == i;
        }
    });
    gUi.push(&gPicker);
}

void openClockColors() {  // T136
    gPicker.setup(uilang::tr(S::ClockColorTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (uint8_t i = 0; i < kClockColorCount; i++) {
            ListScreen::Item& it =
                l.add(clockColorLabel(i), clockColorRgb565(i) ? "" : uilang::tr(S::ClockColorSameEye), [i]() {
                    gSettings.update([&](SettingsData& d) { d.clockColor = i; });
                    gUi.pop();
                });
            it.checked = s.clockColor == i;
            it.hasSwatch = clockColorRgb565(i) != 0;
            it.swatch = clockColorRgb565(i);
        }
    });
    gUi.push(&gPicker);
}

void openBatteryModes() {
    gPicker.setup(uilang::tr(S::BatteryModeTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        static const S kHints[] = {S::BatHint0, S::BatHint1, S::BatHint2};
        for (uint8_t i = 0; i < kBatteryModeCount; i++) {
            ListScreen::Item& it = l.add(batteryModeLabel(i), uilang::tr(kHints[i]), [i]() {
                gSettings.update([&](SettingsData& d) { d.batteryMode = i; });
                gUi.pop();
            });
            it.checked = (s.batteryMode % kBatteryModeCount) == i;
        }
    });
    gUi.push(&gPicker);
}

void openRegionProvinces(const char* regionTitle, const char* const* list, size_t count) {
    gSubPicker.setup(regionTitle, [=](ListScreen& l) {
        const SettingsData s = gSettings.get();
        for (size_t i = 0; i < count; i++) {
            const char* city = list[i];
            ListScreen::Item& it = l.add(city, "", [city]() {
                gSettings.update([&](SettingsData& d) {
                    strncpy(d.weatherCity, city, sizeof(d.weatherCity) - 1);
                    d.weatherCity[sizeof(d.weatherCity) - 1] = '\0';
                });
                webtools::requestClockWeatherRefresh();
                gUi.pop();  // close region list
                gUi.pop();  // close city picker
            });
            it.checked = !strcmp(s.weatherCity, city);
        }
    });
    gUi.push(&gSubPicker);
}

void openWeatherCity() {
    gPicker.setup(uilang::tr(S::WeatherCityTitle), [](ListScreen& l) {
        const SettingsData s = gSettings.get();
        ListScreen::Item& autoIt = l.add(uilang::tr(S::WeatherCityAuto), uilang::tr(S::WeatherCityAutoHint), []() {
            gSettings.update([](SettingsData& d) { d.weatherCity[0] = '\0'; });
            webtools::requestClockWeatherRefresh();
            gUi.pop();
        });
        autoIt.checked = s.weatherCity[0] == '\0';

        static const char* const kWorld[] = {"Bangkok", "Chiang Mai", "Phuket", "Beijing", "Shanghai", "Shenzhen",
                                             "Taipei", "Hong Kong", "Hanoi", "Ho Chi Minh City", "Da Nang", "Jakarta",
                                             "Surabaya", "Bali", "Singapore", "Tokyo", "Seoul", "London", "New York"};
        if (uilang::current() != uilang::Lang::Th) {
            const char* wTitle = uilang::pick("เมืองยอดนิยม", "Major Cities", "热门城市", "Thành phố lớn", "Kota Utama");
            l.addSubmenu(wTitle, "Bangkok, Beijing, Hanoi, Jakarta...", [wTitle]() {
                openRegionProvinces(wTitle, kWorld, sizeof(kWorld) / sizeof(kWorld[0]));
            });
        }

        static const char* const kSouth[] = {"ปัตตานี", "สงขลา", "ภูเก็ต", "สุราษฎร์ธานี", "นครศรีธรรมราช", "ยะลา",
                                             "นราธิวาส", "กระบี่", "พังงา", "ตรัง", "พัทลุง", "สตูล", "ชุมพร", "ระนอง"};
        static const char* const kCentral[] = {"กรุงเทพมหานคร", "นนทบุรี", "ปทุมธานี", "สมุทรปราการ", "พระนครศรีอยุธยา",
                                               "นครปฐม", "สมุทรสาคร", "สมุทรสงคราม", "สระบุรี", "ลพบุรี", "สิงห์บุรี",
                                               "อ่างทอง", "ชัยนาท", "สุพรรณบุรี", "อุทัยธานี", "นครสวรรค์", "นครนายก"};
        static const char* const kNorth[] = {"เชียงใหม่", "เชียงราย", "ลำปาง", "ลำพูน", "แม่ฮ่องสอน", "น่าน", "พะเยา",
                                             "แพร่", "อุตรดิตถ์", "สุโขทัย", "พิษณุโลก", "พิจิตร", "กำแพงเพชร", "เพชรบูรณ์"};
        static const char* const kIsan[] = {"ขอนแก่น", "นครราชสีมา", "อุดรธานี", "อุบลราชธานี", "บุรีรัมย์", "สุรินทร์",
                                            "ศรีสะเกษ", "ร้อยเอ็ด", "มหาสารคาม", "กาฬสินธุ์", "สกลนคร", "นครพนม",
                                            "มุกดาหาร", "เลย", "หนองคาย", "หนองบัวลำภู", "บึงกาฬ", "ชัยภูมิ", "อำนาจเจริญ",
                                            "ยโสธร"};
        static const char* const kEastWest[] = {"ชลบุรี", "ระยอง", "จันทบุรี", "ตราด", "ฉะเชิงเทรา", "ปราจีนบุรี",
                                                "สระแก้ว", "กาญจนบุรี", "ราชบุรี", "เพชรบุรี", "ประจวบคีรีขันธ์", "ตาก"};

        if (uilang::current() == uilang::Lang::Th) {
            l.addSubmenu("ภาคใต้", "ปัตตานี สงขลา ภูเก็ต...", []() {
                openRegionProvinces("ภาคใต้", kSouth, sizeof(kSouth) / sizeof(kSouth[0]));
            });
            l.addSubmenu("กรุงเทพฯ & ภาคกลาง", "กทม. นนทบุรี ปทุมธานี...", []() {
                openRegionProvinces("กรุงเทพฯ & ภาคกลาง", kCentral, sizeof(kCentral) / sizeof(kCentral[0]));
            });
            l.addSubmenu("ภาคเหนือ", "เชียงใหม่ เชียงราย พิษณุโลก...", []() {
                openRegionProvinces("ภาคเหนือ", kNorth, sizeof(kNorth) / sizeof(kNorth[0]));
            });
            l.addSubmenu("ภาคอีสาน", "ขอนแก่น โคราช อุดร อุบล...", []() {
                openRegionProvinces("ภาคอีสาน", kIsan, sizeof(kIsan) / sizeof(kIsan[0]));
            });
            l.addSubmenu("ภาคตะวันออก & ตะวันตก", "ชลบุรี ระยอง หัวหิน...", []() {
                openRegionProvinces("ตะวันออก & ตะวันตก", kEastWest, sizeof(kEastWest) / sizeof(kEastWest[0]));
            });
        }
        l.add(uilang::tr(S::WeatherCityCustom), s.weatherCity[0] ? s.weatherCity : "", []() {
            const SettingsData d = gSettings.get();
            KeyboardScreen::Options o;
            o.title = uilang::tr(S::WeatherCityPrompt);
            o.initial = d.weatherCity;
            o.maxBytes = 45;
            gKeyboard.open(o, [](const String& t) {
                gSettings.update([&](SettingsData& x) {
                    strncpy(x.weatherCity, t.c_str(), sizeof(x.weatherCity) - 1);
                    x.weatherCity[sizeof(x.weatherCity) - 1] = '\0';
                });
                webtools::requestClockWeatherRefresh();
                gUi.pop();
            });
        });
    });
    gUi.push(&gPicker);
}

// ------------------------------------------------------------
// Smartwatch Category Submenus
// ------------------------------------------------------------

void openCatPersona() {
    gMenu.setup(uilang::tr(S::CatPersona), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatPersona));
        const SettingsData s = gSettings.get();
        const persona::Profile* prof = persona::findProfile(s.profile);
        const persona::VoiceInfo* voice = persona::findVoice(s.voice);

        l.addSubmenu(uilang::tr(S::ProfileTitle), prof ? prof->agentName : uilang::tr(S::Custom), openProfiles);
        l.addSubmenu(uilang::tr(S::AgentNameTitle), s.agentName, []() {
            const SettingsData d = gSettings.get();
            editText(uilang::tr(S::AgentNameTitle), d.agentName, 45, false, false, [](SettingsData& x, const String& t) {
                if (t.length()) strncpy(x.agentName, t.c_str(), sizeof(x.agentName) - 1);
            });
        });
        l.addSubmenu(uilang::tr(S::UserNameTitle), s.userName[0] ? s.userName : uilang::tr(S::NotSet), []() {
            const SettingsData d = gSettings.get();
            editText(uilang::tr(S::UserNameTitle), d.userName, 45, false, false, [](SettingsData& x, const String& t) {
                strncpy(x.userName, t.c_str(), sizeof(x.userName) - 1);
                x.userName[sizeof(x.userName) - 1] = '\0';
            });
        });
        l.addSubmenu(uilang::tr(S::VoicesTitle),
                     voice ? String(voice->name) + " • " + persona::voiceStyle(*voice) : String(s.voice), openVoices);
        l.addSubmenu(uilang::tr(S::PersonalityTitle), persona::personalityName(s.personality), openPersonalities);
        l.addSubmenu(uilang::tr(S::GenderTitle), persona::genderName((persona::Gender)s.gender), openGender);
        l.addSubmenu("คำเรียก", kAddressNames[s.address < 4 ? s.address : 0], openAddress);
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

void openCatAi() {
    gMenu.setup(uilang::tr(S::CatAi), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatAi));
        const SettingsData s = gSettings.get();
        l.addSubmenu(uilang::tr(S::UiLanguageTitle), uiLanguageLabel(s.uiLanguage), openUiLanguage);
        l.addSubmenu(uilang::tr(S::AiLanguageTitle), aiLanguageLabel(s.language), openLanguage);
        l.addSubmenu("เพศผู้ใช้งาน", kUserGenderNames[s.userGender < 3 ? s.userGender : 0], openUserGender);
        l.addSubmenu(uilang::tr(S::AiModelTitle), liveModelLabel(s.model), openModels);
        if (isThinkingLiveModel(s.model)) {
            l.addSubmenu(uilang::tr(S::ThinkingTitle), thinkingLevelId(s.thinking), openThinking);
        }
        l.add(uilang::tr(S::GoogleSearchTitle), s.googleSearch ? uilang::tr(S::On) : uilang::tr(S::Off), []() {
            gSettings.update([](SettingsData& d) { d.googleSearch = !d.googleSearch; });
            gMenu.rebuild();
        }).valueColor = s.googleSearch ? ui::OK : ui::DIM;
        l.add(uilang::tr(S::FinanceToolsTitle), s.financeTools ? uilang::tr(S::On) : uilang::tr(S::Off), []() {
            gSettings.update([](SettingsData& d) { d.financeTools = !d.financeTools; });
            gMenu.rebuild();
        }).valueColor = s.financeTools ? ui::OK : ui::DIM;
        l.addSubmenu("API Key", maskKey(s.apiKey), []() {
            const SettingsData d = gSettings.get();
            editText("Gemini API Key", d.apiKey, 120, true, true, [](SettingsData& x, const String& t) {
                strncpy(x.apiKey, t.c_str(), sizeof(x.apiKey) - 1);
                x.apiKey[sizeof(x.apiKey) - 1] = '\0';
            });
        }).valueColor = strlen(s.apiKey) > 20 ? ui::DIM : ui::WARN;
        l.add(uilang::tr(S::ApiKeyTest), "", []() {
            if (gUi.host()) gUi.host()->uiApiTest();
            gUi.popToRoot();
        });
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

void openCatAudio() {
    gMenu.setup(uilang::tr(S::CatAudio), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatAudio));
        const SettingsData s = gSettings.get();
        l.addSubmenu(uilang::tr(S::AiVolumeTitle), String(s.aiVolume) + "%", []() {
            openNumberPicker(uilang::tr(S::AiVolumeTitle), 10, 100, 10, gSettings.get().aiVolume / 10 * 10, "%",
                             [](int v) { gSettings.update([&](SettingsData& d) { d.aiVolume = (uint8_t)v; }); });
        });
        l.addSubmenu(uilang::tr(S::RadioVolumeTitle), String(s.volume) + "%", []() {
            openNumberPicker(uilang::tr(S::RadioVolumeTitle), 0, 100, 10, gSettings.get().volume / 10 * 10, "%",
                             [](int v) { gSettings.update([&](SettingsData& d) { d.volume = (uint8_t)v; }); });
        });
        static char micLabel[32];
        snprintf(micLabel, sizeof(micLabel), uilang::tr(S::MicGainLevelFmt), (unsigned)s.micGain);
        l.add(uilang::tr(S::MicGainTitle), micLabel, []() {
            gSettings.update([](SettingsData& d) { d.micGain = d.micGain >= 7 ? 2 : d.micGain + 1; });
            gMenu.rebuild();
        });
        static const S kWake[] = {S::WakeMode0, S::WakeMode1, S::WakeMode2};
        l.add(uilang::tr(S::WakeModeTitle), uilang::tr(kWake[s.wakeMode > 2 ? 2 : s.wakeMode]), []() {
            gSettings.update([](SettingsData& d) { d.wakeMode = (uint8_t)((d.wakeMode + 1) % 3); });
            gMenu.rebuild();
        });
        const wakewords::Word* ww = wakewords::at(s.wakeWord);
        l.addSubmenu(uilang::tr(S::WakeWordTitle), ww ? ww->label : "-", openWakeWords);
        static char thrLabel[40];
        snprintf(thrLabel, sizeof(thrLabel), "%s (%.2f)", wakewords::sensitivityLabel(s.wakeThreshold),
                 s.wakeThreshold / 100.0f);
        l.add(uilang::tr(S::WakeSensTitle), thrLabel, []() {
            gSettings.update([](SettingsData& d) { d.wakeThreshold = wakewords::nextThreshold(d.wakeThreshold); });
            gMenu.rebuild();
        });
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

void openCatDisplay() {
    gMenu.setup(uilang::tr(S::CatDisplay), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatDisplay));
        const SettingsData s = gSettings.get();
#if defined(LCD_SQUARE_PANEL)
        l.add(uilang::tr(S::HomeFaceTitle), faceThemeLabel(s.faceTheme), []() {
            gSettings.update([](SettingsData& d) { d.faceTheme = (uint8_t)((d.faceTheme + 1) % kFaceThemeCount); });
            gMenu.rebuild();
        });
#endif
#if defined(BOARD_WS154)
        l.add(uilang::tr(S::AutoRotateTitle), s.autoRotate ? uilang::tr(S::On) : uilang::tr(S::Off), []() {
            gSettings.update([](SettingsData& d) { d.autoRotate = !d.autoRotate; });
            if (!gSettings.get().autoRotate) gUi.setRotation(gSettings.get().rotation);
            gMenu.rebuild();
        });
#endif
        l.addSubmenu(uilang::tr(S::ClockThemeTitle), clockThemeLabel(s.clockTheme), openClockThemes);
        ListScreen::Item& col = l.addSubmenu(uilang::tr(S::ClockColorTitle), clockColorLabel(s.clockColor), openClockColors);
        if (clockColorRgb565(s.clockColor)) col.valueColor = clockColorRgb565(s.clockColor);
        l.addSubmenu(uilang::tr(S::WeatherCityTitle), s.weatherCity[0] ? s.weatherCity : uilang::tr(S::WeatherCityAuto),
                     openWeatherCity);
        l.add(uilang::tr(S::ClockPreviewTitle), uilang::tr(S::ClockPreviewHint), []() {
            gUi.popToRoot();
            if (gUi.host()) gUi.host()->uiPowerSave();
        }).valueColor = ui::ACCENT;
        static char clockLabel[40];
        if (s.clockMinutes) snprintf(clockLabel, sizeof(clockLabel), uilang::tr(S::ClockModeAfterFmt), (unsigned)s.clockMinutes);
        else snprintf(clockLabel, sizeof(clockLabel), "%s", uilang::tr(S::ClockModeOff));
        l.addSubmenu(uilang::tr(S::ClockModeTitle), clockLabel, openClockMode);
        l.addSubmenu(uilang::tr(S::SleepTitle), sleepLabel(s.sleepMinutes), openSleep);
        l.addSubmenu(uilang::tr(S::BrightnessTitle), String(s.brightness) + "%", []() {
            openNumberPicker(uilang::tr(S::BrightnessTitle), 10, 100, 10, gSettings.get().brightness / 10 * 10, "%", [](int v) {
                gSettings.update([&](SettingsData& d) { d.brightness = (uint8_t)v; });
                gUi.setBrightness((uint8_t)v);
            });
        });
        static char dimLabel[32];
        if (s.dimBrightness == 0) snprintf(dimLabel, sizeof(dimLabel), "%s", uilang::tr(S::DimScreenOff));
        else snprintf(dimLabel, sizeof(dimLabel), "%u%%", (unsigned)s.dimBrightness);
        l.add(uilang::tr(S::DimLevelTitle), dimLabel, []() {
            gSettings.update([](SettingsData& d) {
                d.dimBrightness = d.dimBrightness == 0 ? 4 : d.dimBrightness < 8 ? 8 : d.dimBrightness < 15 ? 15 :
                                  d.dimBrightness < 25 ? 25 : 0;
            });
            gMenu.rebuild();
        });
        l.addSubmenu(uilang::tr(S::BatteryModeTitle), batteryModeLabel(s.batteryMode), openBatteryModes);
        l.add(uilang::tr(S::Rotate180Title), s.rotation == 3 ? uilang::tr(S::On) : uilang::tr(S::Off), []() {
            uint8_t rot = 1;
            gSettings.update([&](SettingsData& d) {
                d.rotation = d.rotation == 3 ? 1 : 3;
                rot = d.rotation;
            });
            gUi.setRotation(rot);
            gMenu.rebuild();
        });
        l.add(uilang::tr(S::InvertColorsTitle),
              s.lcdInvert ? uilang::tr(S::InvertStyle1) : uilang::tr(S::InvertStyle2), []() {
                  bool inv = true;
                  gSettings.update([&](SettingsData& d) {
                      d.lcdInvert = !d.lcdInvert;
                      inv = d.lcdInvert;
                  });
                  gUi.setInvert(inv);
                  gMenu.rebuild();
              });
        l.addSubmenu(uilang::tr(S::TouchCalTitle),
                     s.touchCal ? uilang::tr(S::TouchCalDone) : uilang::tr(S::TouchCalNotDone),
                     []() { gUi.push(&gCalibration); });
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

// ---- payment QR: type the amount on a keypad (320x240) ----
class PayQrPad : public Screen {
public:
    void onEnter() override {
        _amount = 0;
        _missing = !payqr::valid(payqr::saved());
    }
    void onTouch(const TouchEvent& e) override {
        if (e.type != TouchEvent::Tap) return;
        if (UiManager::hitBack(e.x, e.y)) {
            gUi.pop();
            return;
        }
        if (e.y >= kTop && e.x < 3 * kKeyW) {
            const int k = (e.y - kTop) / kKeyH * 3 + e.x / kKeyW;  // 1..9, then 000, 0, <
            if (k < 0 || k > 11) return;
            uint64_t v = _amount;
            if (k < 9) v = v * 10 + k + 1;
            else if (k == 9) v *= 1000;
            else if (k == 10) v *= 10;
            else v /= 10;
            if (v <= 1000000000ULL) _amount = (uint32_t)v;
        } else if (e.y >= kTop && e.x >= 3 * kKeyW) {
            if (payqr::show(_amount)) gUi.popToRoot();  // the face screen draws the QR
            else _missing = true;
        }
    }
    void draw(LGFX_Sprite& c) override {
        c.fillScreen(ui::BG);
        gUi.drawTitle(c, "QR", true);
        char t[32];
        if (_missing) snprintf(t, sizeof(t), "No QR saved");
        else snprintf(t, sizeof(t), "%s LAK", payqr::commas(_amount).c_str());
        gUi.drawFitted(c, t, ui::W - 10, 62, ui::W - 20, gUi.thai26(), ui::TEXT, textdatum_t::middle_right);
        static const char* const kKeys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "000", "0", "<"};
        for (int i = 0; i < 12; i++) {
            gUi.drawButton(c, (i % 3) * kKeyW + 2, kTop + (i / 3) * kKeyH + 2, kKeyW - 4, kKeyH - 4, kKeys[i], ui::PANEL_HI);
        }
        gUi.drawButton(c, 3 * kKeyW + 2, kTop + 2, ui::W - 3 * kKeyW - 4, 4 * kKeyH - 4, "QR", ui::ACCENT, ui::BG);
    }

private:
    static constexpr int kTop = 80, kKeyW = 76, kKeyH = 40;
    uint32_t _amount = 0;  // 0 = the payer types it
    bool _missing = false;
};
PayQrPad gPayQrPad;

void openCatMedia() {
    gMenu.setup(uilang::tr(S::CatMedia), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatMedia));
        const SettingsData s = gSettings.get();
        l.addSubmenu("MP3",
                     gRadio.active() ? uilang::tr(S::RadioPlaying) : uilang::tr(S::RadioOpenPlayer),
                     []() { gUi.push(&gRadioUi); });
        l.addSubmenu(uilang::tr(S::RadioVolumeTitle), String(s.volume) + "%", []() {
            openNumberPicker(uilang::tr(S::RadioVolumeTitle), 0, 100, 10, gSettings.get().volume / 10 * 10, "%",
                             [](int v) { gSettings.update([&](SettingsData& d) { d.volume = (uint8_t)v; }); });
        });
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

void openCatMemory() {
    gMenu.setup(uilang::tr(S::CatMemory), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatMemory));
        const SettingsData s = gSettings.get();
        l.addSubmenu(uilang::tr(S::AlertsMenuTitle), uilang::tr(S::AlertsMenuSub), []() { settingsui::openAlerts(); });
        l.add(uilang::tr(S::AutoConsolidateTitle), s.consolidate ? uilang::tr(S::On) : uilang::tr(S::Off), []() {
            gSettings.update([](SettingsData& d) { d.consolidate = !d.consolidate; });
            gMenu.rebuild();
        }).valueColor = s.consolidate ? ui::OK : ui::DIM;
        l.add(uilang::tr(S::NewSessionTitle), uilang::tr(S::NewSessionHint), []() {
            if (gUi.host()) gUi.host()->uiNewSession();
            gUi.popToRoot();
        });
        l.add(uilang::tr(S::ClearMemoryTitle), "facts + graph", []() {
            gConfirm.ask(uilang::tr(S::ClearMemoryTitle), uilang::tr(S::ClearMemoryConfirm),
                         uilang::tr(S::DeleteAll), []() {
                             if (gUi.host()) gUi.host()->uiClearMemory();
                         });
        }).valueColor = ui::ERR;
        l.add(uilang::tr(S::ClearHistoryTitle), "episodes", []() {
            gConfirm.ask(uilang::tr(S::ClearHistoryTitle), uilang::tr(S::ClearHistoryConfirm),
                         uilang::tr(S::DeleteAll), []() {
                             if (gUi.host()) gUi.host()->uiClearHistory();
                         });
        }).valueColor = ui::ERR;
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

void openCatSystem() {
    gMenu.setup(uilang::tr(S::CatSystem), [](ListScreen& l) {
        l.setTitle(uilang::tr(S::CatSystem));
        const SettingsData s = gSettings.get();
        l.addSubmenu(uilang::tr(S::UiLanguageTitle), uiLanguageLabel(s.uiLanguage), openUiLanguage);
        l.addSubmenu(uilang::tr(S::SystemInfoTitle), uilang::tr(S::SystemInfoSub), []() { gUi.push(&gInfo); });
        {
            const OtaUpdater::State os = gOta.state();
            String v = "v" FIRMWARE_VERSION;
            if (os == OtaUpdater::State::Available) {
                char buf[40];
                snprintf(buf, sizeof(buf), uilang::tr(S::OtaHasUpdateFmt), gOta.latest().c_str());
                v = buf;
            }
            ListScreen::Item& up = l.addSubmenu(uilang::tr(S::OtaSubTitle), v, openUpdate);
            if (os == OtaUpdater::State::Available) up.valueColor = ui::OK;
        }
        l.add(uilang::tr(S::ApiKeyTest), "", []() {
            if (gUi.host()) gUi.host()->uiApiTest();
            gUi.popToRoot();
        });
        l.add(uilang::tr(S::RestartTitle), "", []() {
            gConfirm.ask(uilang::tr(S::RestartBtn), uilang::tr(S::RestartConfirm), uilang::tr(S::RestartBtn), []() {
                if (gUi.host()) gUi.host()->uiRestart();
                else ESP.restart();
            });
        }).valueColor = ui::WARN;
    });
    gMenu.onTick = nullptr;
    gUi.push(&gMenu);
}

// T238: the language modes' screen (interpreter, lessons, meeting notes); page 0 = whatever is on now
void openLanguageScreen(int page) {
    static const LangScreen::Page kPages[] = {LangScreen::Page::Home, LangScreen::Page::Interpreter,
                                              LangScreen::Page::Lesson, LangScreen::Page::Meeting};
    gLangUi.openAt(kPages[page >= 0 && page < 4 ? page : 0]);
    gLangUi.autoOpened = false;
    if (gUi.top() == &gLangUi) gUi.pop();
    gUi.push(&gLangUi);
}

// ============================================================
// Smartwatch-Style Grouped Settings Launcher
// ============================================================

class SmartwatchMenuScreen : public Screen {
public:
    static constexpr int kCatCount = 9;  // T238: + the language modes, + the payment QR (page 3)
    static constexpr int kPerPage = 4;
    static constexpr int kPages = (kCatCount + kPerPage - 1) / kPerPage;
    static constexpr int kCardW = 146, kCardH = 84;

    void setPage(int p) {
        _page = constrain(p, 0, kPages - 1);
        _scrollX = (float)(_page * ui::W);
    }

    void onEnter() override {
        _pressed = -1;
        _dragging = false;
        _fingerDown = false;
    }

    void onTouch(const TouchEvent& e) override {
        switch (e.type) {
            case TouchEvent::Down:
                _startX = _lastX = e.x;
                _startY = _lastY = e.y;
                _dragging = false;
                _fingerDown = true;
                _pressed = cardAt(e.x, e.y);
                break;
            case TouchEvent::Move: {
                const int dx = e.x - _startX;
                const int dy = e.y - _startY;
                if (!_dragging && (abs(dx) > 10 || abs(dy) > 10)) {
                    _dragging = true;
                    _pressed = -1;
                }
                if (_dragging) {
                    const int step = abs(dx) >= abs(dy) ? (e.x - _lastX) : (e.y - _lastY);
                    _scrollX -= step;
                    const float maxS = (kPages - 1) * (float)ui::W;
                    if (_scrollX < -30) _scrollX = -30;
                    if (_scrollX > maxS + 30) _scrollX = maxS + 30;
                }
                _lastX = e.x;
                _lastY = e.y;
                break;
            }
            case TouchEvent::Up:
                _fingerDown = false;
                _pressed = -1;
                if (_dragging) {
                    const int dx = e.x - _startX;
                    const int dy = e.y - _startY;
                    const int delta = abs(dx) >= abs(dy) ? dx : dy;
                    if (delta < -35 && _page < kPages - 1) _page++;
                    else if (delta > 35 && _page > 0) _page--;
                    else _page = constrain((int)((_scrollX + ui::W / 2) / ui::W), 0, kPages - 1);
                }
                break;
            case TouchEvent::Tap: {
                if (UiManager::hitBack(e.x, e.y)) {
                    gUi.pop();
                    return;
                }
                // Top-right page pill or bottom navigation bar toggles / steps page
#if defined(LCD_SQUARE_PANEL)
                if (e.y >= kGridBottom) {  // the page dots
#else
                if ((e.y < ui::kTitleH && e.x >= 220) || e.y >= 216) {
#endif
                    if (e.x < 120 && _page > 0) _page--;
                    else if (e.x > 200 && _page < kPages - 1) _page++;
                    else _page = (_page + 1) % kPages;
                    return;
                }
                const int idx = cardAt(e.x, e.y);
                if (idx >= 0 && idx < kCatCount) openCategory(idx);
                break;
            }
            default:
                break;
        }
    }

    void tick(uint32_t now, float dt) override {
        (void)now;
        (void)dt;
        if (!_fingerDown) {
            const float target = (float)(_page * ui::W);
            const float diff = target - _scrollX;
            if (fabsf(diff) < 1.5f) _scrollX = target;
            else _scrollX += diff * 0.35f;
        }
    }

    void draw(LGFX_Sprite& c) override {
        c.fillScreen(ui::BG);
        const SettingsData s = gSettings.get();
        const String joined = joinedSsid();

#if defined(LCD_SQUARE_PANEL)
        // T230: a smartwatch app grid - 2 x 2 big round icons with their names, a swipe between the pages
        c.setClipRect(0, ui::kTitleH, ui::W, kGridBottom - ui::kTitleH);
        for (int p = 0; p < kPages; p++) {
            const int baseX = p * ui::W - (int)_scrollX;
            if (baseX <= -ui::W || baseX >= ui::W) continue;
            for (int slot = 0; slot < kPerPage; slot++) {
                const int idx = p * kPerPage + slot;
                if (idx >= kCatCount) break;
                drawTile(c, idx, baseX + (slot % 2) * kTileW, ui::kTitleH + (slot / 2) * kTileH);
            }
        }
        c.clearClipRect();
        for (int p = 0; p < kPages; p++) {  // page dots
            const int dx = ui::W / 2 - (kPages - 1) * 9 + p * 18;
            if (p == _page) c.fillSmoothRoundRect(dx - 9, ui::H - 13, 18, 8, 4, ui::ACCENT);
            else c.fillSmoothCircle(dx, ui::H - 9, 4, 0x4208);
        }
        gUi.drawTitle(c, uilang::tr(S::SettingsTitle), true);
        (void)s;
        (void)joined;
        return;
#endif
        c.setClipRect(0, ui::kTitleH, ui::W, 218 - ui::kTitleH);
        for (int p = 0; p < kPages; p++) {
            const int baseX = p * ui::W - (int)_scrollX;
            if (baseX <= -ui::W || baseX >= ui::W) continue;
            for (int slot = 0; slot < kPerPage; slot++) {
                const int idx = p * kPerPage + slot;
                if (idx >= kCatCount) break;
                const int col = slot % 2;
                const int row = slot / 2;
                const int x = baseX + 10 + col * (kCardW + 8);
                const int y = 40 + row * (kCardH + 6);
                drawCard(c, idx, x, y, s, joined);
            }
        }
        c.clearClipRect();

        // Bottom swipe / page indicator bar
        c.setFont(&fonts::Font2);
        c.setTextDatum(textdatum_t::middle_center);
        c.setTextColor(_page > 0 ? ui::ACCENT : 0x39E7);
        c.drawString("<", 112, 229);
        for (int p = 0; p < kPages; p++) {
            const int dx = 160 - (kPages - 1) * 10 + p * 20;
            if (p == _page) c.fillSmoothRoundRect(dx - 8, 225, 16, 8, 4, ui::ACCENT);
            else c.fillSmoothCircle(dx, 229, 4, 0x4208);
        }
        c.setTextColor(_page < kPages - 1 ? ui::ACCENT : 0x39E7);
        c.drawString(">", 208, 229);

        // Title bar + page badge
        gUi.drawTitle(c, uilang::tr(S::SettingsTitle), true);
        char pageBadge[32];
        snprintf(pageBadge, sizeof(pageBadge), uilang::tr(S::PageOf), _page + 1, kPages);
        gUi.drawFitted(c, pageBadge, ui::W - 12, ui::kTitleH / 2, 110, gUi.thai20(), ui::ACCENT,
                       textdatum_t::middle_right);
    }

private:
    int _page = 0;
    float _scrollX = 0.0f;
    int _pressed = -1;
    int16_t _startX = 0, _startY = 0, _lastX = 0, _lastY = 0;
    bool _dragging = false;
    bool _fingerDown = false;

#if defined(LCD_SQUARE_PANEL)
    static constexpr int kTileW = 120, kTileH = 92, kGridBottom = 34 + 2 * 92;
#endif
    int cardAt(int16_t x, int16_t y) const {
#if defined(LCD_SQUARE_PANEL)
        if (y < ui::kTitleH || y >= kGridBottom) return -1;
        return _page * kPerPage + ((y - ui::kTitleH) / kTileH) * 2 + (x >= ui::W / 2 ? 1 : 0);
#endif
        if (y < 40 || y >= 40 + 2 * kCardH + 6) return -1;
        const int col = (x >= 160) ? 1 : 0;
        const int row = (y >= 40 + kCardH + 3) ? 1 : 0;
        return _page * kPerPage + row * 2 + col;
    }

    void openCategory(int idx) {
        switch (idx) {
            case 0: openWifi(); break;
            case 1: openCatPersona(); break;
            case 2: openCatAi(); break;
            case 3: openCatAudio(); break;
            case 4: openCatDisplay(); break;
            case 5: gUi.push(&gPayQrPad); break;  // was radio / MP3
            case 6: openCatMemory(); break;
            case 7: openCatSystem(); break;
            case 8: openLanguageScreen(0); break;  // T238
            default: break;
        }
    }

    void drawIcon(LGFX_Sprite& c, int idx, int cx, int cy, uint16_t badgeCol) {
        c.fillSmoothCircle(cx, cy, 18, badgeCol);
        switch (idx) {
            case 0:  // Wi-Fi arcs
                c.fillCircle(cx, cy + 7, 2, ui::TEXT);
                c.drawArc(cx, cy + 7, 7, 5, 225, 315, ui::TEXT);
                c.drawArc(cx, cy + 7, 12, 10, 225, 315, ui::TEXT);
                c.drawArc(cx, cy + 7, 17, 15, 225, 315, ui::TEXT);
                break;
            case 1:  // Persona / Avatar face
                c.fillSmoothRoundRect(cx - 11, cy - 9, 22, 18, 6, ui::TEXT);
                c.fillSmoothRoundRect(cx - 7, cy - 4, 5, 6, 2, badgeCol);
                c.fillSmoothRoundRect(cx + 2, cy - 4, 5, 6, 2, badgeCol);
                c.drawArc(cx, cy + 2, 5, 4, 30, 150, badgeCol);
                break;
            case 2:  // AI Brain / Sparkle
                c.fillTriangle(cx, cy - 12, cx - 4, cy, cx + 4, cy, ui::TEXT);
                c.fillTriangle(cx, cy + 12, cx - 4, cy, cx + 4, cy, ui::TEXT);
                c.fillTriangle(cx - 12, cy, cx, cy - 4, cx, cy + 4, ui::TEXT);
                c.fillTriangle(cx + 12, cy, cx, cy - 4, cx, cy + 4, ui::TEXT);
                c.fillCircle(cx + 8, cy - 8, 2, 0xFFE0);
                c.fillCircle(cx - 8, cy + 8, 2, 0xFFE0);
                break;
            case 3:  // Audio & Mic
                c.fillSmoothRoundRect(cx - 4, cy - 10, 9, 13, 4, ui::TEXT);
                c.fillArc(cx, cy - 2, 6, 8, 0, 180, ui::TEXT);
                c.fillRect(cx - 1, cy + 6, 3, 3, ui::TEXT);
                c.fillRect(cx - 4, cy + 9, 9, 2, ui::TEXT);
                break;
            case 4:  // Display & Clock / Sun
                c.fillCircle(cx, cy, 7, 0xFFE0);
                for (int i = 0; i < 8; i++) {
                    const float a = i * 0.7854f;
                    c.drawWideLine(cx + cosf(a) * 9, cy + sinf(a) * 9, cx + cosf(a) * 13, cy + sinf(a) * 13, 2.0f,
                                   ui::TEXT);
                }
                break;
            case 5:  // payment QR: a coin over an open hand
                c.fillSmoothCircle(cx, cy - 6, 8, ui::TEXT);
                c.fillSmoothCircle(cx, cy - 6, 6, badgeCol);
                c.setFont(&fonts::Font2);
                c.setTextDatum(textdatum_t::middle_center);
                c.setTextColor(ui::TEXT);
                c.drawString("$", cx, cy - 6);
                c.setTextDatum(textdatum_t::top_left);
                c.fillSmoothRoundRect(cx - 14, cy + 4, 5, 11, 1, ui::TEXT);             // cuff
                c.fillSmoothRoundRect(cx - 8, cy + 6, 16, 7, 3, ui::TEXT);              // palm
                c.drawWideLine(cx + 5, cy + 10, cx + 13, cy + 4, 2.5f, ui::TEXT);       // fingers
                break;
            case 6:  // Memory chip
                c.drawRoundRect(cx - 8, cy - 8, 16, 16, 3, ui::TEXT);
                c.fillRect(cx - 4, cy - 4, 8, 8, ui::TEXT);
                for (int d = -5; d <= 5; d += 5) {
                    c.drawFastHLine(cx - 12, cy + d, 4, ui::TEXT);
                    c.drawFastHLine(cx + 8, cy + d, 4, ui::TEXT);
                    c.drawFastVLine(cx + d, cy - 12, 4, ui::TEXT);
                    c.drawFastVLine(cx + d, cy + 8, 4, ui::TEXT);
                }
                break;
            case 7:  // System & OTA Gear
                for (int i = 0; i < 8; i++) {
                    const float a = i * 0.7854f;
                    c.fillCircle(cx + (int)(cosf(a) * 9.5f), cy + (int)(sinf(a) * 9.5f), 2, ui::TEXT);
                }
                c.fillCircle(cx, cy, 8, ui::TEXT);
                c.fillCircle(cx, cy, 3, badgeCol);
                break;
            case 8:  // T238: language modes - two speech bubbles
                c.fillSmoothRoundRect(cx - 12, cy - 10, 16, 11, 3, ui::TEXT);
                c.fillTriangle(cx - 9, cy, cx - 4, cy, cx - 10, cy + 5, ui::TEXT);
                c.fillSmoothRoundRect(cx - 2, cy - 3, 15, 11, 3, 0xC63F);
                c.fillTriangle(cx + 9, cy + 7, cx + 4, cy + 7, cx + 10, cy + 12, 0xC63F);
                break;
        }
    }

#if defined(LCD_SQUARE_PANEL)
    /** T230: one app of the grid - a big coloured disc with the icon, its name under it. */
    void drawTile(LGFX_Sprite& c, int idx, int x, int y) {
        static const uint16_t kTileColors[kCatCount] = {0x0548, 0x14BF, 0x699F, 0xE2E4, 0xD460,
                                                        0x0576, 0xB133, 0x337D, 0x2B9F};
        static const S kNames[kCatCount] = {S::CatWifiShort,   S::CatPersonaShort, S::CatAi,
                                            S::CatAudioShort,  S::CatDisplayShort, S::CatMediaShort,
                                            S::CatMemory,      S::CatSystemShort,  S::CatLangShort};
        const int cx = x + kTileW / 2, cy = y + 36;
        if (_pressed == idx) c.fillSmoothCircle(cx, cy, 33, 0x2945);
        c.fillSmoothCircle(cx, cy, 28, kTileColors[idx]);
        drawIcon(c, idx, cx, cy, kTileColors[idx]);
        gUi.drawFitted(c, idx == 5 ? "QR รับเงิน" : uilang::tr(kNames[idx]), cx, y + 78, kTileW - 8, gUi.thai20(), ui::TEXT,
                       textdatum_t::middle_center);
    }
#endif

    void drawCard(LGFX_Sprite& c, int idx, int x, int y, const SettingsData& s, const String& joined) {
        static const uint16_t kBadgeColors[kCatCount] = {
            0x0548, 0x14BF, 0x699F, 0xE2E4, 0xD460, 0x0576, 0xB133, 0x337D, 0x2B9F
        };
        static const S kTitles[kCatCount] = {S::CatWifi,   S::CatPersonaShort, S::CatAi,
                                             S::CatAudio,  S::CatDisplay,      S::CatMedia,
                                             S::CatMemory, S::CatSystemShort,  S::CatLang};

        const bool pressed = (_pressed == idx);
        const uint16_t badgeCol = kBadgeColors[idx];
        c.fillSmoothRoundRect(x, y, kCardW, kCardH, 14, pressed ? 0x1926 : 0x10A3);
        c.drawRoundRect(x, y, kCardW, kCardH, 14, pressed ? badgeCol : 0x2945);

        drawIcon(c, idx, x + 26, y + 28, badgeCol);
        gUi.drawFitted(c, idx == 5 ? "QR รับเงิน" : uilang::tr(kTitles[idx]), x + 50, y + 28, kCardW - 56, gUi.thai20(), ui::TEXT,
                       textdatum_t::middle_left);

        String sub;
        uint16_t subCol = 0xAD55;
        switch (idx) {
            case 0:
                if (joined.length()) {
                    sub = joined;
                    subCol = ui::OK;
                } else {
                    sub = s.wifiSsid[0] ? uilang::tr(S::WifiNotConnected) : uilang::tr(S::NotSet);
                    subCol = ui::WARN;
                }
                break;
            case 1:
                sub = String(s.agentName) + " • " + s.voice;
                subCol = ui::ACCENT;
                break;
            case 2: {
                static const char* const kShort[] = {"3.8 Live", "3.8 Thinking", "3.1 Flash", "4 Live", "4 Thinking"};
                static_assert(sizeof(kShort) / sizeof(kShort[0]) == (size_t)LiveModel::Count, "kShort size mismatch");
                sub = kShort[s.model < (uint8_t)LiveModel::Count ? s.model : (uint8_t)LiveModel::Live4];
                sub += String(" • ") + uiLanguageId(s.uiLanguage) + "/" + aiLanguageId(s.language);
                break;
            }
            case 3:
                sub = "AI " + String(s.aiVolume) + "% • " + uilang::pick("ไมค์ ", "Mic ", "麦 ", "Mic ", "Mik ") +
                      String(s.micGain);
                break;
            case 4:
                sub = String(clockThemeLabel(s.clockTheme));
                subCol = ui::ACCENT;
                break;
            case 5:
                sub = "LAO QR";
                subCol = ui::OK;
                break;
            case 6:
                sub = s.consolidate ? uilang::tr(S::CatMemAutoOn) : uilang::tr(S::CatMemAutoOff);
                break;
            case 7:
                if (gOta.state() == OtaUpdater::State::Available) {
                    char buf[40];
                    snprintf(buf, sizeof(buf), uilang::tr(S::OtaHasUpdateFmt), gOta.latest().c_str());
                    sub = buf;
                    subCol = ui::OK;
                } else {
                    sub = String("v") + FIRMWARE_VERSION + " • " + uilang::tr(S::Normal);
                }
                break;
            case 8:
                sub = uilang::tr(S::CatLangSub);
                subCol = ui::ACCENT;
                break;
        }
        gUi.drawFitted(c, sub.c_str(), x + 10, y + 65, kCardW - 20, gUi.thai20(), subCol, textdatum_t::middle_left);
    }
};

SmartwatchMenuScreen gLauncher;

}  // namespace

// ============================================================
// ConfirmScreen
// ============================================================

void ConfirmScreen::ask(const char* title, const char* message, const char* okLabel, std::function<void()> onYes) {
    _title = title;
    _message = message;
    _ok = okLabel;
    _onYes = onYes;
    gUi.push(this);
}

void ConfirmScreen::onTouch(const TouchEvent& e) {
    if (e.type != TouchEvent::Tap) return;
    if (UiManager::hitBack(e.x, e.y) || (e.y > 180 && e.x < 160)) {
        gUi.pop();
    } else if (e.y > 180 && e.x >= 160) {
        auto yes = _onYes;
        gUi.pop();
        if (yes) yes();
    }
}

void ConfirmScreen::draw(LGFX_Sprite& c) {
    c.fillScreen(ui::BG);
    gUi.drawTitle(c, _title.c_str(), true);
    c.setFont(gUi.thai26());
    const auto lines = textwrap::wrap(_message.c_str(), _message.length(), ui::W - 40, [&](uint32_t cp) {
        char b[5] = {};
        utf8::encode(cp, b);
        return (int)c.textWidth(b);
    });
    c.setTextColor(ui::TEXT);
    c.setTextDatum(textdatum_t::top_center);
    int y = 60;
    for (const auto& ln : lines) {
        String part = _message.substring(ln.start, ln.start + ln.len);
        c.drawString(part.c_str(), ui::W / 2, y);
        y += 32;
    }
    gUi.drawButton(c, 12, 186, 142, 44, uilang::tr(S::Cancel), ui::PANEL_HI);
    gUi.drawButton(c, 166, 186, 142, 44, _ok.c_str(), 0x9800);
}

// ============================================================
// InfoScreen
// ============================================================

void InfoScreen::onEnter() { _next = millis(); }  // due now (0 read as weeks ahead after 24.8 days up)

void InfoScreen::onTouch(const TouchEvent& e) {
    if (e.type == TouchEvent::Tap && UiManager::hitBack(e.x, e.y)) gUi.pop();
}

void InfoScreen::tick(uint32_t now, float dt) {
    (void)dt;
    if ((int32_t)(now - _next) < 0) return;
    _next = now + 1000;
    if (gUi.host()) gUi.host()->uiSystemInfo(_text);
}

void InfoScreen::draw(LGFX_Sprite& c) {
    c.fillScreen(ui::BG);
    gUi.drawTitle(c, uilang::tr(S::SystemInfoTitle), true);
    c.setFont(gUi.thai20());
    c.setTextColor(ui::TEXT);
    c.setTextDatum(textdatum_t::top_left);
    int y = ui::kTitleH + 6, start = 0;
    while (start < (int)_text.length() && y < ui::H - 18) {
        int end = _text.indexOf('\n', start);
        if (end < 0) end = _text.length();
        String line = _text.substring(start, end);
        gUi.drawFitted(c, line.c_str(), 10, y + 10, ui::W - 20, gUi.thai20(), ui::TEXT);
        y += 23;
        start = end + 1;
    }
}

// ============================================================
// CalibrationScreen
// ============================================================

void CalibrationScreen::onEnter() {
    _index = 0;
    _haveCandidate = false;
    _doneAt = 0;
    _failed = false;
}

void CalibrationScreen::onTouch(const TouchEvent& e) {
    if (_doneAt) return;
    if (e.type == TouchEvent::Down) {
        _candidate[0] = e.rawX;
        _candidate[1] = e.rawY;
        _haveCandidate = true;
    } else if (e.type == TouchEvent::Up && _haveCandidate) {
        _haveCandidate = false;
        _raw[_index][0] = _candidate[0];
        _raw[_index][1] = _candidate[1];
        Serial.printf("[Calibrate] point %d raw %d,%d\n", _index, _candidate[0], _candidate[1]);
        if (++_index == kPoints) finish();
    }
}

void CalibrationScreen::finish() {
    // top-left -> top-right: screen X grows; top-left -> bottom-left: screen Y grows
    const int dxx = _raw[1][0] - _raw[0][0], dxy = _raw[1][1] - _raw[0][1];
    const int dyx = _raw[2][0] - _raw[0][0], dyy = _raw[2][1] - _raw[0][1];
    TouchCalibration c;
    c.xAxis = abs(dxy) > abs(dxx) ? 1 : 0;
    c.yAxis = abs(dyy) > abs(dyx) ? 1 : 0;
    const int dRawX = c.xAxis ? dxy : dxx;
    const int dRawY = c.yAxis ? dyy : dyx;
    if (c.xAxis == c.yAxis || abs(dRawX) < 60 || abs(dRawY) < 40) {
        Serial.println("[Calibrate] inconsistent points, retrying");
        _failed = true;
        _index = 0;
        return;
    }
    c.xScale = (float)(kTargets[1][0] - kTargets[0][0]) / dRawX;
    c.xOffset = kTargets[0][0] - _raw[0][c.xAxis] * c.xScale;
    c.yScale = (float)(kTargets[2][1] - kTargets[0][1]) / dRawY;
    c.yOffset = kTargets[0][1] - _raw[0][c.yAxis] * c.yScale;
    c.rotation = gSettings.get().rotation;
    c.valid = true;
    gUi.setCalibration(c);
    gSettings.update([&](SettingsData& d) {
        d.touchCal = true;
        d.calXAxis = c.xAxis;
        d.calYAxis = c.yAxis;
        d.calXs = c.xScale;
        d.calXo = c.xOffset;
        d.calYs = c.yScale;
        d.calYo = c.yOffset;
        d.calRot = c.rotation;
    });
    Serial.printf("[Calibrate] x = raw%c*%.3f%+.1f, y = raw%c*%.3f%+.1f\n", c.xAxis ? 'y' : 'x', c.xScale, c.xOffset,
                  c.yAxis ? 'y' : 'x', c.yScale, c.yOffset);
    _doneAt = millis();
}

void CalibrationScreen::tick(uint32_t now, float dt) {
    (void)dt;
    if (_doneAt && now - _doneAt > 1500) gUi.pop();
}

void CalibrationScreen::draw(LGFX_Sprite& c) {
    c.fillScreen(ui::BG);
    c.setFont(gUi.thai26());
    c.setTextColor(ui::TEXT);
    c.setTextDatum(textdatum_t::middle_center);
    if (_doneAt) {
        c.drawString(uilang::tr(S::TouchCalFinished), ui::W / 2, ui::H / 2);
        return;
    }
    char buf[64];
    snprintf(buf, sizeof(buf), uilang::tr(S::TouchCalPromptFmt), _index + 1);
    c.drawString(buf, ui::W / 2, ui::H / 2 - 8);
    c.setFont(gUi.thai20());
    c.setTextColor(_failed ? ui::WARN : ui::DIM);
    c.drawString(_failed ? uilang::tr(S::TouchCalHintBad) : uilang::tr(S::TouchCalHintOk), ui::W / 2, ui::H / 2 + 26);
    const int tx = kTargets[_index][0], ty = kTargets[_index][1];
    const bool pulse = (millis() / 400) % 2;
    c.drawCircle(tx, ty, 16, ui::ACCENT);
    c.drawCircle(tx, ty, pulse ? 10 : 8, ui::ACCENT);
    c.drawFastHLine(tx - 22, ty, 44, ui::TEXT);
    c.drawFastVLine(tx, ty - 22, 44, ui::TEXT);
}

// ============================================================
// Public entry points
// ============================================================

// ------------------------------------------------------------
// T141: alerts - reminders, timers, price alerts (the bell next to Wi-Fi on the face)
// ------------------------------------------------------------

ListScreen gAlerts;
ListScreen gAlertDetail;
ListScreen gAnticHist;
ListScreen gAnticDetail;
ListScreen gAnticDash;
ListScreen gAnticList;

namespace {
std::vector<UiAlert> gAlertList;  // the agent's copy, as last fetched (UI task)
std::vector<UiAnticView> gAnticViews;
uint32_t gAlertVer = 0;
uint8_t gAnticPeriod = anticstats::Today;
uint32_t gAnticRev = 0;     // T218: the views' revision gAnticViews was read at
bool gAnticFetched = false;

void fetchAlerts() {
    if (gUi.host()) gAlertVer = gUi.host()->uiAlerts(gAlertList);
}

void fetchAnticViews() {
    if (!gUi.host()) return;
    gAnticRev = gUi.host()->uiAnticViewsRev();  // (before the read: a save during it is read again next time)
    gUi.host()->uiAnticViews(gAnticViews);
    gAnticFetched = true;
}

// T218: the views are read again only when antic_views.json was saved since - the read is the SD card + a JSON
// parse, and the history's first card did it every frame (laggy touch; the reasons filled internal RAM until TLS
// could not get memory: "esp-aes: Failed to allocate memory" and the price stream dropped). True = read again.
bool refreshAnticViews() {
    if (gAnticFetched && gUi.host() && gUi.host()->uiAnticViewsRev() == gAnticRev) return false;
    fetchAnticViews();
    return true;
}

const UiAlert* findAlert(UiAlert::Kind kind, uint32_t id) {
    for (const UiAlert& a : gAlertList) {
        if (a.kind == kind && a.id == id) return &a;
    }
    return nullptr;
}

void sendAlertEdit(const UiAlertEdit& e) {
    if (gUi.host()) gUi.host()->uiAlertEdit(e);
}

const char* repeatTh(uint8_t r) {
    static const S kRep[] = {S::RepeatOnce, S::RepeatDaily, S::RepeatWeekdays, S::RepeatWeekly};
    return uilang::tr(kRep[r < 4 ? r : 0]);
}

String dayTh(time_t t) {
    const time_t now = time(nullptr);
    struct tm a{}, b{};
    localtime_r(&t, &a);
    localtime_r(&now, &b);
    const long days = (long)((t - a.tm_hour * 3600 - a.tm_min * 60 - a.tm_sec) -
                             (now - b.tm_hour * 3600 - b.tm_min * 60 - b.tm_sec) + 43200) / 86400;
    if (days == 0) return uilang::tr(S::Today);
    if (days == 1) return uilang::tr(S::Tomorrow);
    char buf[40];
    uilang::formatDateShort(buf, sizeof(buf), a.tm_wday, a.tm_mday, a.tm_mon);
    return buf;
}

String clockTh(time_t t) {
    struct tm a{};
    localtime_r(&t, &a);
    char buf[16];
    uilang::formatClockHM(buf, sizeof(buf), a.tm_hour, a.tm_min);
    return buf;
}

String leftTh(uint32_t due) {
    const long s = (long)due - (long)time(nullptr);
    if (s <= 0) return uilang::tr(S::TimeUp);
    char buf[48];
    if (s < 60) snprintf(buf, sizeof(buf), uilang::tr(S::InSecFmt), (int)s);
    else if (s < 3600) snprintf(buf, sizeof(buf), uilang::tr(S::InMinFmt), (int)((s + 59) / 60));
    else snprintf(buf, sizeof(buf), uilang::tr(S::InHrMinFmt), (int)(s / 3600), (int)((s % 3600) / 60));
    return buf;
}

// 80,847.12 / 2,400 / 1.0845 - grouped like a price board
String priceTh(double v) {
    char raw[32];
    if (v >= 100) snprintf(raw, sizeof(raw), "%.2f", v);
    else snprintf(raw, sizeof(raw), "%.5g", v);
    String s = raw;
    if (s.indexOf('.') > 0 && v >= 100) {
        while (s.endsWith("0")) s.remove(s.length() - 1);
        if (s.endsWith(".")) s.remove(s.length() - 1);
    }
    int dot = s.indexOf('.');
    if (dot < 0) dot = s.length();
    for (int i = dot - 3; i > 0; i -= 3) s = s.substring(0, i) + "," + s.substring(i);
    return s;
}

// the same local time on another day, or another time on the same day (the next day if that is past)
uint32_t withDayAndTime(uint32_t due, int addDaysFromToday, int hour, int minute) {
    const time_t base = addDaysFromToday >= 0 ? time(nullptr) : (time_t)due;
    struct tm a{}, d{};
    localtime_r(&base, &a);
    const time_t dt = (time_t)due;
    localtime_r(&dt, &d);
    a.tm_hour = hour >= 0 ? hour : d.tm_hour;
    a.tm_min = minute >= 0 ? minute : d.tm_min;
    a.tm_sec = 0;
    if (addDaysFromToday > 0) a.tm_mday += addDaysFromToday;
    time_t t = mktime(&a);
    if (addDaysFromToday < 0 && t <= time(nullptr)) t += 86400;  // a time already gone today: tomorrow
    return (uint32_t)t;
}

String pastDayClockTh(uint32_t epoch) {
    if (!epoch) return uilang::tr(S::UnknownTime);
    const time_t t = (time_t)epoch;
    struct tm a{};
    localtime_r(&t, &a);
    char buf[40];
    uilang::formatDayMonthTime(buf, sizeof(buf), a.tm_mday, a.tm_mon, a.tm_hour, a.tm_min);
    return buf;
}

const char* anticBiasTh(int8_t bias) {
    return bias > 0 ? "BUY" : (bias < 0 ? "SELL" : "NEUTRAL");
}

String anticShortName(const char* name, const char* symbol) {
    String s = (name && name[0]) ? String(name) : String(symbol ? symbol : "");
    int cut = s.indexOf(" / ");
    if (cut > 0) s = s.substring(0, cut);
    cut = s.indexOf(" (");
    if (cut > 0) s = s.substring(0, cut);
    s.trim();
    return s;
}

const char* anticShortSymbol(const char* sym) {
    if (!sym) return "";
    const char* colon = strchr(sym, ':');
    return colon ? colon + 1 : sym;
}

// wake::ViewStatus: 0 Open, 1 TP, 2 SL, 3 Expired (48 bars, neither level), 4 Closed (no SL/TP to follow - a SKIP or a
// NOTIFY without a side - measured 12 bars later in ATR, kept in `move`; `resultR` stays 0 for it)
String anticStatusShort(const UiAnticView& v, uint16_t& col) {
    char b[48];
    if (v.status == 4) {
        col = ui::DIM;
        snprintf(b, sizeof(b), "%+.1f ATR", v.move);
        return b;
    }
    if (!v.notify) {
        col = ui::DIM;
        return uilang::tr(S::AnticStatusSkip);
    }
    if (v.status == 1) {
        col = ui::OK;
        snprintf(b, sizeof(b), "TP %+.1fR", v.resultR);
        return b;
    }
    if (v.status == 2) {
        col = ui::ERR;
        return "SL -1R";
    }
    if (v.status == 3) {
        col = ui::DIM;
        snprintf(b, sizeof(b), "%d%s %+.1fR", v.bars, uilang::pick(" แท่ง", "b", "根", " nến", " bar"), v.resultR);
        return b;
    }
    col = ui::WARN;
    return uilang::tr(S::AnticStatusWaiting);
}

String anticStatusLong(const UiAnticView& v, uint16_t& col) {
    char b[96];
    const char* barU = uilang::pick("แท่ง", "bars", "根K线", "nến", "bar");
    if (v.status == 4) {
        col = ui::DIM;
        snprintf(b, sizeof(b), "%d %s • %+.2f ATR", v.bars, barU, v.move);
        return b;
    }
    if (!v.notify) {
        col = ui::DIM;
        return uilang::tr(S::AnticStatusWait12);
    }
    if (v.status == 1) {
        col = ui::OK;
        snprintf(b, sizeof(b), "TP (%+.2fR / %d %s)", v.resultR, v.bars, barU);
        return b;
    }
    if (v.status == 2) {
        col = ui::ERR;
        snprintf(b, sizeof(b), "SL (-1R / %d %s)", v.bars, barU);
        return b;
    }
    if (v.status == 3) {
        col = ui::DIM;
        snprintf(b, sizeof(b), "%d %s (%+.2fR)", v.bars, barU, v.resultR);
        return b;
    }
    col = ui::WARN;
    return uilang::tr(S::AnticStatusTracking);
}

void openAlertDetail(UiAlert::Kind kind, uint32_t id);
void openAnticHistory();
void openAnticDashboard();
void openAnticList(bool notifyOnly);
void openAnticPeriodPicker();
void openAnticViewDetail(size_t idx);
void openAlerts();
void openAnticWatchList();
void openPriceAlertsList();
void openRemindersList();

void drawWrappedText(LGFX_Sprite& c, const char* text, int x, int y, int maxW, int maxLines, const lgfx::IFont* font, uint16_t col, int lineH) {
    if (!text || !text[0]) return;
    const auto lines = textwrap::wrap(text, strlen(text), maxW, [&](uint32_t cp) -> int {
        if (!font || cp > 0xFFFF) return 10;
        lgfx::FontMetrics m;
        font->updateFontMetric(&m, (uint16_t)cp);
        return m.x_advance;
    });
    c.setFont(font);
    c.setTextDatum(textdatum_t::top_left);
    c.setTextColor(col);
    char buf[160];
    for (size_t k = 0; k < lines.size() && (int)k < maxLines; k++) {
        size_t len = lines[k].len < sizeof(buf) - 4 ? lines[k].len : sizeof(buf) - 4;
        memcpy(buf, text + lines[k].start, len);
        buf[len] = '\0';
        if ((int)k == maxLines - 1 && lines.size() > (size_t)maxLines) strcat(buf, "...");
        c.drawString(buf, x, y + (int)k * lineH);
    }
}

// the version moved on (the agent applied an edit, the AI set or removed one): show what is there now
void rebuildOnChange(ListScreen& l, uint32_t now) {
    static uint32_t last = 0;
    bool timer = false;  // a timer's "อีก 4 นาที" counts down
    for (const UiAlert& a : gAlertList) timer |= a.kind == UiAlert::Timer;
    if ((gUi.host() && gUi.host()->uiAlertsVersion() != gAlertVer) || (timer && now - last >= 1000)) {
        last = now;
        l.rebuild();
    }
}

void openAnticViewDetail(size_t idx) {
    gAnticDetail.setup(uilang::tr(S::AnticDetailTitle), [idx](ListScreen& l) {
        if (idx >= gAnticViews.size()) {
            l.add(uilang::tr(S::AnticNoData), "", nullptr);
            return;
        }
        const UiAnticView& v = gAnticViews[idx];
        l.add(anticShortName(v.name, v.symbol), String(anticShortSymbol(v.symbol)) + " • TF " + v.timeframe, nullptr).valueColor = ui::ACCENT;
        l.add(uilang::tr(S::AnticEvalTime), pastDayClockTh(v.epoch), nullptr);
        ListScreen::Item& dec =
            l.add(uilang::tr(S::AnticDecision),
                  v.notify ? (String(uilang::tr(S::AnticNotify)) + " • " + String((unsigned)v.confidence) + "%")
                           : (String(uilang::tr(S::AnticSkip)) + " • " + String((unsigned)v.confidence) + "%"),
                  nullptr);
        dec.valueColor = v.notify ? ui::OK : ui::DIM;
        ListScreen::Item& bias = l.add(uilang::tr(S::AnticBiasPrice), String(anticBiasTh(v.bias)) + " @ " + priceTh(v.price), nullptr);
        bias.valueColor = v.bias > 0 ? ui::OK : (v.bias < 0 ? ui::ERR : ui::DIM);
        if (v.sl > 0) l.add("SL", priceTh(v.sl), nullptr).valueColor = ui::ERR;
        if (v.tp > 0) l.add("TP", priceTh(v.tp), nullptr).valueColor = ui::OK;
        uint16_t resCol = ui::DIM;
        const String resTxt = anticStatusLong(v, resCol);
        l.add(uilang::tr(S::AnticActualResult), resTxt, nullptr).valueColor = resCol;
        if (v.reason[0]) {
            const String full = String(uilang::tr(S::AnticReasonPrefix)) + v.reason;
            const lgfx::IFont* font = gUi.thai26();
            const auto lines = textwrap::wrap(full.c_str(), full.length(), ui::W - 40, [&](uint32_t cp) -> int {
                if (cp > 0xFFFF) return 12;
                lgfx::FontMetrics m;
                font->updateFontMetric(&m, (uint16_t)cp);
                return m.x_advance;
            });
            for (size_t i = 0; i < lines.size(); i++) {
                String part = full.substring(lines[i].start, lines[i].start + lines[i].len);
                l.add(part, "", nullptr);
            }
        }
    });
    gAnticDetail.onTick = nullptr;
    gUi.push(&gAnticDetail);
}

void openAnticPeriodPicker() {
    gSubPicker.setup(uilang::tr(S::AnticPeriodTitle), [](ListScreen& l) {
        for (uint8_t p = 0; p < anticstats::kPeriodCount; p++) {
            ListScreen::Item& it = l.add(anticstats::periodLabel(p), "", [p]() {
                gAnticPeriod = p;
                gUi.pop();
                gAnticDash.rebuild();
            });
            if (p == gAnticPeriod) it.checked = true;
        }
    });
    gUi.push(&gSubPicker);
}

void openAnticDashboard() {
    gAnticDash.setup(uilang::tr(S::AnticDashTitle), [](ListScreen& l) {
        refreshAnticViews();
        const uint32_t now = (uint32_t)time(nullptr);
        const uint32_t start = now > 1700000000u ? anticstats::periodStart(gAnticPeriod, now, TIME_UTC_OFFSET_SEC) : 0;
        anticstats::Tally t;
        for (const UiAnticView& v : gAnticViews) {
            if (start && v.epoch < start) continue;
            const bool isTrade = anticstats::tradable(v.notify, v.bias, v.price, v.sl, v.tp);
            anticstats::add(t, v.notify, isTrade, v.status, v.resultR);
        }

        l.addSubmenu(uilang::tr(S::AnticPeriodTitle), anticstats::periodLabel(gAnticPeriod), openAnticPeriodPicker).valueColor = ui::ACCENT;

        ListScreen::Item& notifIt = l.addSubmenu(uilang::tr(S::AnticNotify), String(t.notify) + " " + uilang::tr(S::Times), [t]() {
            if (t.notify > 0) openAnticList(true);
        });
        notifIt.valueColor = t.notify > 0 ? ui::OK : ui::DIM;

        ListScreen::Item& skipIt = l.addSubmenu(uilang::tr(S::AnticSkip), String(t.skip) + " " + uilang::tr(S::Times), [t]() {
            if (t.skip > 0) openAnticList(false);
        });
        skipIt.valueColor = ui::DIM;

        String winStr = String(t.win);
        if (t.winRatePct() >= 0) winStr += " (" + String(t.winRatePct()) + "%)";
        l.add(String(uilang::tr(S::AnticWin)) + " (TP)", winStr, nullptr).valueColor = t.win > 0 ? ui::OK : ui::DIM;

        l.add(String(uilang::tr(S::AnticLoss)) + " (SL)", String(t.sl) + " " + uilang::tr(S::Times), nullptr).valueColor = t.sl > 0 ? ui::ERR : ui::DIM;

        char plBuf[24];
        snprintf(plBuf, sizeof(plBuf), "%+.2f R", t.sumR);
        l.add(uilang::tr(S::AnticPL), plBuf, nullptr).valueColor = t.sumR > 0.001 ? ui::OK : (t.sumR < -0.001 ? ui::ERR : ui::DIM);

        l.add(uilang::tr(S::AnticOpen), String(t.open), nullptr).valueColor = t.open > 0 ? ui::WARN : ui::DIM;

        if (t.expired > 0) {
            l.add(uilang::tr(S::AnticExpired), String(t.expired), nullptr).valueColor = ui::DIM;
        }
    });
    gAnticDash.onTick = nullptr;
    gUi.push(&gAnticDash);
}

void openAnticList(bool notifyOnly) {
    const char* title = notifyOnly ? uilang::tr(S::AnticNotifyListTitle) : uilang::tr(S::AnticSkipListTitle);
    gAnticList.setup(title, [notifyOnly](ListScreen& l) {
        refreshAnticViews();
        int count = 0;
        for (size_t i = 0; i < gAnticViews.size(); i++) {
            const UiAnticView& v = gAnticViews[i];
            if (v.notify != notifyOnly) continue;
            count++;
            if (count > 80) break;
            const String tag = "[" + String(v.notify ? uilang::tr(S::AnticTabNotify) : uilang::tr(S::AnticTabSkip)) + "] ";
            const String rowTitle = tag + anticShortName(v.name, v.symbol) + " " + v.timeframe +
                                    (v.bias ? (String(" ") + anticBiasTh(v.bias)) : String(""));
            uint16_t col = ui::DIM;
            const String st = anticStatusShort(v, col);
            const String val = pastDayClockTh(v.epoch) + " • " + st;
            ListScreen::Item& it = l.addSubmenu(rowTitle, val, [i]() { openAnticViewDetail(i); });
            it.valueColor = col;
        }
        if (count == 0) {
            l.add(notifyOnly ? uilang::tr(S::AnticNoNotify) : uilang::tr(S::AnticNoSkip), "", nullptr);
        }
    });
    gAnticList.onTick = nullptr;
    gUi.push(&gAnticList);
}

// ------------------------------------------------------------
// T193: Alerts Hub Screen (Big Icon Touch Cards for 🔔)
// ------------------------------------------------------------
class AlertsHubScreen : public Screen {
public:
    static constexpr int kCardW = 146, kCardH = 88;

    void open() {
        fetchAlerts();
        fetchAnticViews();  // (once on the way in: the file may have been changed outside the board)
        _pressed = -1;
        gUi.push(this);
    }

    void onEnter() override {
        fetchAlerts();
        refreshAnticViews();
        _pressed = -1;
    }

    void onTouch(const TouchEvent& e) override {
        switch (e.type) {
            case TouchEvent::Down:
                _pressed = cardAt(e.x, e.y);
                break;
            case TouchEvent::Up:
                break;
            case TouchEvent::Tap: {
                if (UiManager::hitBack(e.x, e.y)) {
                    _pressed = -1;
                    gUi.pop();
                    return;
                }
                int idx = _pressed;
                if (idx < 0) idx = cardAt(e.x, e.y);
                _pressed = -1;
                if (idx >= 0) openCard(idx);
                break;
            }
            default:
                break;
        }
    }

    void draw(LGFX_Sprite& c) override {
        c.fillScreen(ui::BG);
        gUi.drawTitle(c, uilang::tr(S::AlertsHubTitle), true);

        const int anticCount = (int)gAnticViews.size();
        int watchCount = 0;
        int priceCount = 0;
        int remCount = 0;
        for (const UiAlert& a : gAlertList) {
            if (a.kind == UiAlert::AnticWatch) watchCount++;
            else if (a.kind == UiAlert::Price) priceCount++;
            else remCount++;
        }

#if defined(LCD_SQUARE_PANEL)
        // T230: the smartwatch grid of the launcher - a big disc, the name, a count badge on the disc
        static const uint16_t kCol[4] = {0x799F, 0x0548, 0xD460, 0x0576};
        static const S kName[4] = {S::AlertAnticTitle, S::AlertWatchTitle, S::AlertPriceTitle, S::AlertRemTitle};
        const int counts[4] = {anticCount, watchCount, priceCount, remCount};
        for (int i = 0; i < 4; i++) {
            const int x = (i % 2) * (ui::W / 2), y = ui::kTitleH + (i / 2) * kTileH;
            const int cx = x + ui::W / 4, cy = y + 38;
            if (_pressed == i) c.fillSmoothCircle(cx, cy, 33, 0x2945);
            c.fillSmoothCircle(cx, cy, 28, kCol[i]);
            drawHubIcon(c, i, cx, cy, kCol[i]);
            gUi.drawFitted(c, uilang::tr(kName[i]), cx, y + 82, ui::W / 2 - 8, gUi.thai20(), ui::TEXT,
                           textdatum_t::middle_center);
            if (counts[i] > 0) {  // the count, a badge on the disc's corner
                char n[8];
                snprintf(n, sizeof(n), "%d", counts[i] > 999 ? 999 : counts[i]);
                c.setFont(&fonts::Font2);
                const int bw = c.textWidth(n) + 12;
                c.fillSmoothRoundRect(cx + 12, cy - 30, bw, 20, 10, ui::ERR);
                c.setTextColor(ui::TEXT);
                c.setTextDatum(textdatum_t::middle_center);
                c.drawString(n, cx + 12 + bw / 2, cy - 20);
            }
        }
        return;
#endif
        for (int i = 0; i < 4; i++) {
            const int col = i % 2;
            const int row = i / 2;
            const int x = 10 + col * (kCardW + 8);
            const int y = 42 + row * (kCardH + 8);
            drawHubCard(c, i, x, y, anticCount, watchCount, priceCount, remCount);
        }
    }

private:
    int _pressed = -1;

    static constexpr int kTileH = 103;  // T230 (240x240): two rows under the title
    int cardAt(int16_t x, int16_t y) const {
#if defined(LCD_SQUARE_PANEL)
        if (y < ui::kTitleH) return -1;
        return ((y - ui::kTitleH) / kTileH > 0 ? 2 : 0) + (x >= ui::W / 2 ? 1 : 0);
#endif
        if (y < 36 || y >= 236) return -1;
        const int col = (x >= 160) ? 1 : 0;
        const int row = (y >= 136) ? 1 : 0;
        return row * 2 + col;
    }

    void openCard(int idx);
    void drawHubCard(LGFX_Sprite& c, int idx, int x, int y, int anticCount, int watchCount, int priceCount, int remCount);
    void drawHubIcon(LGFX_Sprite& c, int idx, int cx, int cy, uint16_t badgeCol);
};

// ------------------------------------------------------------
// T193: Full-Screen Swipeable Anticipation Card Viewer
// ------------------------------------------------------------
class AnticCardViewerScreen : public Screen {
public:
    enum FilterMode : uint8_t {
        FilterAll = 0,
        FilterNotify = 1,
        FilterSkip = 2
    };

    void open(FilterMode filter = FilterAll) {
        _filter = filter;
        refreshAnticViews();
        rebuildIndices();
        _cardIdx = 0;
        _scrollX = 0.0f;
        _fingerDown = false;
        _dragging = false;
        gUi.push(this);
    }

    void onEnter() override {
        refreshAnticViews();
        rebuildIndices();
        if (_cardIdx >= totalCards()) _cardIdx = totalCards() > 0 ? totalCards() - 1 : 0;
        _scrollX = (float)(_cardIdx * ui::W);
        _fingerDown = false;
        _dragging = false;
    }

    void onTouch(const TouchEvent& e) override {
        switch (e.type) {
            case TouchEvent::Down:
                _startX = _lastX = e.x;
                _startY = _lastY = e.y;
                _fingerDown = true;
                _dragging = false;
                break;
            case TouchEvent::Move: {
                const int dx = e.x - _startX;
                const int dy = e.y - _startY;
                if (!_dragging && (abs(dx) > 10 || abs(dy) > 10)) {
                    _dragging = true;
                }
                if (_dragging) {
                    const int step = e.x - _lastX;
                    _scrollX -= step;
                    const float maxS = (totalCards() > 0 ? totalCards() - 1 : 0) * (float)ui::W;
                    if (_scrollX < -30.0f) _scrollX = -30.0f;
                    if (_scrollX > maxS + 30.0f) _scrollX = maxS + 30.0f;
                }
                _lastX = e.x;
                _lastY = e.y;
                break;
            }
            case TouchEvent::Up:
                _fingerDown = false;
                if (_dragging) {
                    const int dx = e.x - _startX;
                    if (dx < -35 && _cardIdx < totalCards() - 1) {
                        _cardIdx++;
                    } else if (dx > 35 && _cardIdx > 0) {
                        _cardIdx--;
                    } else {
                        _cardIdx = constrain((int)roundf(_scrollX / (float)ui::W), 0, totalCards() - 1);
                    }
                }
                break;
            case TouchEvent::Tap: {
                if (UiManager::hitBack(e.x, e.y)) {
                    gUi.pop();
                    return;
                }
                if (e.x >= ui::W - 36 && e.y < ui::kTitleH) {
                    gConfirm.ask(uilang::tr(S::AnticClearTitle), uilang::tr(S::AnticClearConfirm),
                                 uilang::tr(S::DeleteAll), [this]() {
                                     if (gUi.host()) gUi.host()->uiClearAnticViews();
                                     fetchAnticViews();
                                     rebuildIndices();
                                     _cardIdx = 0;
                                     _scrollX = 0;
                                 });
                    return;
                }
                if (e.y < ui::kTitleH) {
                    int f = hitFilterTab(e.x, e.y);
                    if (f >= 0 && f != _filter) {
                        _filter = (FilterMode)f;
                        rebuildIndices();
                        _cardIdx = 0;
                        _scrollX = 0;
                        return;
                    }
                }
                if (e.y >= ui::H - 24) {
                    if (e.x < 50 && _cardIdx > 0) {
                        _cardIdx--;
                        return;
                    }
                    if (e.x > ui::W - 50 && _cardIdx < totalCards() - 1) {
                        _cardIdx++;
                        return;
                    }
                }
                if (_cardIdx == 0 && e.y >= 38 && e.y <= 66) {
                    int p = hitPeriod(e.x);
                    if (p >= 0 && p < anticstats::kPeriodCount) {
                        gAnticPeriod = (uint8_t)p;
                        return;
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    void tick(uint32_t now, float dt) override {
        (void)dt;
        if (!_fingerDown && now - _lastPoll >= 1000) {  // T218: a new / finished view while open (cheap: a counter)
            _lastPoll = now;
            reloadIfChanged();
        }
        if (!_fingerDown) {
            const float target = (float)(_cardIdx * ui::W);
            const float diff = target - _scrollX;
            if (fabsf(diff) < 1.0f) _scrollX = target;
            else _scrollX += diff * 0.35f;
        }
    }

    void draw(LGFX_Sprite& c) override {
        c.fillScreen(ui::BG);
        drawTopBar(c);

        c.setClipRect(0, ui::kTitleH, ui::W, ui::H - ui::kTitleH - 22);
        for (int i = 0; i < totalCards(); i++) {
            const int baseX = i * ui::W - (int)_scrollX;
            if (baseX <= -ui::W || baseX >= ui::W) continue;
            if (i == 0) drawDashboardCard(c, baseX);
            else drawEventCard(c, baseX, _indices[i - 1]);
        }
        c.clearClipRect();

        drawBottomBar(c);
    }

private:
    FilterMode _filter = FilterAll;
    int _cardIdx = 0;
    float _scrollX = 0.0f;
    int16_t _startX = 0, _startY = 0, _lastX = 0, _lastY = 0;
    bool _dragging = false;
    bool _fingerDown = false;
    uint32_t _lastPoll = 0;
    std::vector<uint16_t> _indices;

    int totalCards() const { return 1 + (int)_indices.size(); }

    /** T218: the views changed (a new answer on top, a result) - read them again, the card on screen stays put. */
    void reloadIfChanged() {
        const int oldIdx = _cardIdx;
        uint32_t keepT = 0;
        String keepSym;
        if (_cardIdx > 0 && _cardIdx - 1 < (int)_indices.size() && _indices[_cardIdx - 1] < gAnticViews.size()) {
            keepT = gAnticViews[_indices[_cardIdx - 1]].epoch;
            keepSym = gAnticViews[_indices[_cardIdx - 1]].symbol;
        }
        if (!refreshAnticViews()) return;
        rebuildIndices();
        for (size_t i = 0; keepT && i < _indices.size(); i++) {
            const UiAnticView& v = gAnticViews[_indices[i]];
            if (v.epoch == keepT && keepSym == v.symbol) {
                _cardIdx = (int)i + 1;
                break;
            }
        }
        if (_cardIdx >= totalCards()) _cardIdx = totalCards() - 1;
        _scrollX += (float)((_cardIdx - oldIdx) * ui::W);  // (no slide to the card's new place)
    }

    void rebuildIndices() {
        _indices.clear();
        for (size_t i = 0; i < gAnticViews.size(); i++) {
            const UiAnticView& v = gAnticViews[i];
            if (_filter == FilterNotify && !v.notify) continue;
            if (_filter == FilterSkip && v.notify) continue;
            _indices.push_back((uint16_t)i);
        }
    }

    static constexpr bool kCompact = ui::W < 280;
    static constexpr int kCardPad = kCompact ? 6 : 10;
    static constexpr int kCardW = ui::W - 2 * kCardPad;

    int hitFilterTab(int16_t x, int16_t y) const {
        (void)y;
        if (kCompact) {
            if (x >= 34 && x < 94) return 0;    // ทั้งหมด
            if (x >= 96 && x < 148) return 1;   // แจ้ง
            if (x >= 150 && x < 202) return 2;  // ข้าม
            return -1;
        }
        if (x >= 46 && x < 112) return 0;   // ทั้งหมด
        if (x >= 114 && x < 172) return 1;  // แจ้ง
        if (x >= 174 && x < 232) return 2;  // ข้าม
        return -1;
    }

    int hitPeriod(int16_t x) const {
        const int x0 = kCardPad + 6;
        const int step = (kCardW - 12) / 4;
        if (x < x0 || x >= x0 + step * 4) return -1;
        return (x - x0) / step;
    }

    void drawTopBar(LGFX_Sprite& c);
    void drawDashboardCard(LGFX_Sprite& c, int baseX);
    void drawEventCard(LGFX_Sprite& c, int baseX, size_t viewIdx);
    void drawBottomBar(LGFX_Sprite& c);
};

AlertsHubScreen gAlertsHub;
AnticCardViewerScreen gAnticViewer;

void AlertsHubScreen::openCard(int idx) {
    switch (idx) {
        case 0: openAnticHistory(); break;
        case 1: openAnticWatchList(); break;
        case 2: openPriceAlertsList(); break;
        case 3: openRemindersList(); break;
        default: break;
    }
}

void AlertsHubScreen::drawHubCard(LGFX_Sprite& c, int idx, int x, int y, int anticCount, int watchCount, int priceCount, int remCount) {
    const bool pressed = (_pressed == idx);
    c.fillSmoothRoundRect(x, y, kCardW, kCardH, 10, pressed ? ui::PANEL_HI : ui::PANEL);
    c.drawRoundRect(x, y, kCardW, kCardH, 10, pressed ? ui::ACCENT : ui::LINE);

    uint16_t badgeCol = 0;
    const char* title = "";
    String sub = "";

    char subBuf[64];
    switch (idx) {
        case 0:
            badgeCol = 0x799F;
            title = uilang::tr(S::AlertAnticTitle);
            if (anticCount > 0) snprintf(subBuf, sizeof(subBuf), uilang::tr(S::AlertItemsStatsFmt), anticCount), sub = subBuf;
            else sub = uilang::tr(S::AlertNoHistory);
            break;
        case 1:
            badgeCol = 0x0548;
            title = uilang::tr(S::AlertWatchTitle);
            if (watchCount > 0) snprintf(subBuf, sizeof(subBuf), uilang::tr(S::AlertWatchesActiveFmt), watchCount), sub = subBuf;
            else sub = uilang::tr(S::AlertNoWatches);
            break;
        case 2:
            badgeCol = 0xD460;
            title = uilang::tr(S::AlertPriceTitle);
            if (priceCount > 0) snprintf(subBuf, sizeof(subBuf), uilang::tr(S::AlertItemsSetFmt), priceCount), sub = subBuf;
            else sub = uilang::tr(S::AlertNoItems);
            break;
        case 3:
            badgeCol = 0x0576;
            title = uilang::tr(S::AlertRemTitle);
            if (remCount > 0) snprintf(subBuf, sizeof(subBuf), uilang::tr(S::AlertItemsSetFmt), remCount), sub = subBuf;
            else sub = uilang::tr(S::AlertNoItems);
            break;
    }

    const int cx = x + 24;
    const int cy = y + 26;
    drawHubIcon(c, idx, cx, cy, badgeCol);

    // Title
    gUi.drawFitted(c, title, x + 46, y + 26, kCardW - 50, gUi.thai20(), ui::TEXT, textdatum_t::middle_left);

    // Subtitle
    gUi.drawFitted(c, sub.c_str(), x + 10, y + 62, kCardW - 28, gUi.thai20(), ui::DIM, textdatum_t::middle_left);

    // Chevron >
    c.setFont(&fonts::Font2);
    c.setTextDatum(textdatum_t::middle_right);
    c.setTextColor(0x52AA);
    c.drawString(">", x + kCardW - 8, y + 62);
}

void AlertsHubScreen::drawHubIcon(LGFX_Sprite& c, int idx, int cx, int cy, uint16_t badgeCol) {
    c.fillSmoothCircle(cx, cy, 16, badgeCol);
    switch (idx) {
        case 0: {  // Candlestick chart
            c.drawFastVLine(cx - 5, cy - 9, 18, ui::TEXT);
            c.fillRect(cx - 7, cy - 5, 5, 9, ui::OK);
            c.drawFastVLine(cx + 4, cy - 7, 16, ui::TEXT);
            c.fillRect(cx + 2, cy - 1, 5, 8, ui::ERR);
            break;
        }
        case 1: {  // Radar target
            c.drawCircle(cx, cy, 10, ui::TEXT);
            c.drawCircle(cx, cy, 5, ui::TEXT);
            c.drawFastHLine(cx - 11, cy, 23, ui::TEXT);
            c.drawFastVLine(cx, cy - 11, 23, ui::TEXT);
            c.fillCircle(cx + 4, cy - 4, 2, ui::OK);
            break;
        }
        case 2: {  // Price tag / Bell
            c.fillRoundRect(cx - 7, cy - 6, 14, 13, 3, ui::TEXT);
            c.fillCircle(cx - 3, cy - 2, 1, badgeCol);
            c.setFont(&fonts::Font2);
            c.setTextDatum(textdatum_t::middle_center);
            c.setTextColor(badgeCol);
            c.drawString("$", cx + 1, cy + 1);
            break;
        }
        case 3: {  // Alarm clock
            c.drawCircle(cx, cy + 1, 9, ui::TEXT);
            c.drawFastVLine(cx, cy - 4, 6, ui::TEXT);
            c.drawFastHLine(cx, cy + 1, 5, ui::TEXT);
            c.fillCircle(cx - 7, cy - 7, 2, ui::TEXT);
            c.fillCircle(cx + 7, cy - 7, 2, ui::TEXT);
            break;
        }
    }
}

void AnticCardViewerScreen::drawTopBar(LGFX_Sprite& c) {
    c.fillRect(0, 0, ui::W, ui::kTitleH, ui::PANEL);
    c.drawFastHLine(0, ui::kTitleH - 1, ui::W, ui::LINE);

    // Back button <
    c.setFont(&fonts::FreeSansBold12pt7b);
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(ui::ACCENT);
    c.drawString("<", 18, ui::kTitleH / 2);

    // 3 Filter Tabs
    const char* tabs[3] = {uilang::tr(S::AnticTabAll), uilang::tr(S::AnticTabNotify), uilang::tr(S::AnticTabSkip)};
    const int tabX[3] = {kCompact ? 34 : 48, kCompact ? 96 : 114, kCompact ? 150 : 174};
    const int tabW[3] = {kCompact ? 58 : 62, kCompact ? 50 : 56, kCompact ? 50 : 56};
    for (int i = 0; i < 3; i++) {
        const bool active = (_filter == i);
        c.fillSmoothRoundRect(tabX[i], 4, tabW[i], 26, 4, active ? ui::ACCENT : 0x2124);
        gUi.drawFitted(c, tabs[i], tabX[i] + tabW[i] / 2, 17, tabW[i] - 4, gUi.thai20(), active ? ui::BG : ui::DIM,
                       textdatum_t::middle_center);
    }

    // Trash can at top-right
    const int tx = ui::W - 20;
    const int ty = ui::kTitleH / 2;
    c.drawFastHLine(tx - 7, ty - 6, 14, ui::DIM);
    c.drawFastHLine(tx - 4, ty - 8, 8, ui::DIM);
    c.drawRoundRect(tx - 6, ty - 5, 12, 13, 2, ui::DIM);
    c.drawFastVLine(tx - 2, ty - 3, 8, ui::DIM);
    c.drawFastVLine(tx + 2, ty - 3, 8, ui::DIM);
}

// Comfortable non-glaring colors for Win/Loss/TP/SL (high contrast on dark backgrounds)
constexpr uint16_t kColWinText   = 0x3DEE;  // Soft Jade/Mint Green (non-glaring, readable)
constexpr uint16_t kColWinBg     = 0x1163;  // Deep Pine Green (contrast against text)
constexpr uint16_t kColWinBorder = 0x2306;  // Defined forest border

constexpr uint16_t kColLossText   = 0xE30C; // Soft Coral/Rose Red (non-glaring)
constexpr uint16_t kColLossBg     = 0x30A3; // Deep Burgundy/Wine (contrast against text)
constexpr uint16_t kColLossBorder = 0x7166; // Defined crimson border

void AnticCardViewerScreen::drawDashboardCard(LGFX_Sprite& c, int baseX) {
    const int x = baseX + kCardPad;
    const int y = 38;
    const int w = kCardW;
    const int h = 178;

    c.fillSmoothRoundRect(x, y, w, h, 8, ui::PANEL);
    c.drawRoundRect(x, y, w, h, 8, ui::LINE);

    // Period buttons row: 4 buttons fitted to card width (240 px and 320 px)
    const int pStep = (w - 12) / 4;
    const int bw = pStep - 3;
    for (uint8_t p = 0; p < anticstats::kPeriodCount; p++) {
        const int bx = x + 6 + p * pStep;
        const int by = y + 6;
        const int bh = 22;
        const bool active = (p == gAnticPeriod);
        c.fillSmoothRoundRect(bx, by, bw, bh, 4, active ? ui::ACCENT : ui::PANEL_HI);
        c.drawRoundRect(bx, by, bw, bh, 4, active ? ui::ACCENT : ui::LINE);
        gUi.drawFitted(c, anticstats::periodLabel(p), bx + bw / 2, by + bh / 2, bw - 4, gUi.thai20(),
                       active ? ui::BG : ui::DIM, textdatum_t::middle_center);
    }

    // Tally stats (T218: from the views already read - this runs every frame)
    const uint32_t now = (uint32_t)time(nullptr);
    const uint32_t start = now > 1700000000u ? anticstats::periodStart(gAnticPeriod, now, TIME_UTC_OFFSET_SEC) : 0;
    anticstats::Tally t;
    for (const UiAnticView& v : gAnticViews) {
        if (start && v.epoch < start) continue;
        const bool isTrade = anticstats::tradable(v.notify, v.bias, v.price, v.sl, v.tp);
        anticstats::add(t, v.notify, isTrade, v.status, v.resultR);
    }

    // Row 1: Win / Loss
    const int row1Y = y + 32;
    const int boxW = (w - 18) / 2;
    // Win Box
    c.fillSmoothRoundRect(x + 6, row1Y, boxW, 30, 4, kColWinBg);
    c.drawRoundRect(x + 6, row1Y, boxW, 30, 4, kColWinBorder);
    c.setFont(gUi.thai20());
    c.setTextDatum(textdatum_t::middle_left);
    c.setTextColor(kColWinText);
    c.drawString(uilang::tr(S::AnticWin), x + 10, row1Y + 15);
    String winStr = String(t.win);
    if (t.winRatePct() >= 0) winStr += " (" + String(t.winRatePct()) + "%)";
    c.setTextDatum(textdatum_t::middle_right);
    c.setTextColor(ui::TEXT);
    c.drawString(winStr.c_str(), x + 6 + boxW - 6, row1Y + 15);

    // Loss Box
    const int lossX = x + 12 + boxW;
    c.fillSmoothRoundRect(lossX, row1Y, boxW, 30, 4, kColLossBg);
    c.drawRoundRect(lossX, row1Y, boxW, 30, 4, kColLossBorder);
    c.setFont(gUi.thai20());
    c.setTextDatum(textdatum_t::middle_left);
    c.setTextColor(kColLossText);
    c.drawString(uilang::tr(S::AnticLoss), lossX + 6, row1Y + 15);
    c.setTextDatum(textdatum_t::middle_right);
    c.setTextColor(ui::TEXT);
    c.drawString((String(t.sl) + " " + uilang::tr(S::Times)).c_str(), lossX + boxW - 6, row1Y + 15);

    // Row 2: Net P/L Hero Box
    const int plY = y + 66;
    c.fillSmoothRoundRect(x + 6, plY, w - 12, 34, 6, ui::PANEL_HI);
    c.drawRoundRect(x + 6, plY, w - 12, 34, 6, ui::LINE);
    gUi.drawFitted(c, kCompact ? uilang::tr(S::AnticPLShort) : uilang::tr(S::AnticPL), x + 12, plY + 17, w - 108,
                   gUi.thai20(), ui::TEXT, textdatum_t::middle_left);

    char plBuf[24];
    snprintf(plBuf, sizeof(plBuf), "%+.2f R", t.sumR);
    c.setFont(kCompact ? (const lgfx::IFont*)&fonts::FreeSansBold9pt7b : (const lgfx::IFont*)&fonts::FreeSansBold12pt7b);
    c.setTextDatum(textdatum_t::middle_right);
    c.setTextColor(t.sumR > 0.001 ? kColWinText : (t.sumR < -0.001 ? kColLossText : ui::DIM));
    c.drawString(plBuf, x + w - 12, plY + 17);

    // Row 3: Notify / Skip / Open
    const int row3Y = y + 104;
    const int pW = (w - 20) / 3;
    // Notify pill
    c.fillSmoothRoundRect(x + 6, row3Y, pW, 28, 4, ui::PANEL_HI);
    c.drawRoundRect(x + 6, row3Y, pW, 28, 4, ui::LINE);
    gUi.drawFitted(c, (String(uilang::tr(S::AnticTabNotify)) + ": " + String(t.notify)).c_str(), x + 6 + pW / 2,
                   row3Y + 14, pW - 6, gUi.thai20(), t.notify > 0 ? kColWinText : ui::DIM, textdatum_t::middle_center);

    // Skip pill
    const int skipX = x + 10 + pW;
    c.fillSmoothRoundRect(skipX, row3Y, pW, 28, 4, ui::PANEL_HI);
    c.drawRoundRect(skipX, row3Y, pW, 28, 4, ui::LINE);
    gUi.drawFitted(c, (String(uilang::tr(S::AnticTabSkip)) + ": " + String(t.skip)).c_str(), skipX + pW / 2,
                   row3Y + 14, pW - 6, gUi.thai20(), ui::DIM, textdatum_t::middle_center);

    // Open pill
    const int openX = x + 14 + pW * 2;
    c.fillSmoothRoundRect(openX, row3Y, pW, 28, 4, ui::PANEL_HI);
    c.drawRoundRect(openX, row3Y, pW, 28, 4, ui::LINE);
    gUi.drawFitted(c, (String(uilang::tr(S::AnticStatusWaiting)) + ": " + String(t.open)).c_str(), openX + pW / 2,
                   row3Y + 14, pW - 6, gUi.thai20(), t.open > 0 ? ui::WARN : ui::DIM, textdatum_t::middle_center);

    // Row 4: Hint
    gUi.drawFitted(c, uilang::tr(S::AnticSwipeHint), x + w / 2, y + 152, w - 12, gUi.thai20(), ui::ACCENT,
                   textdatum_t::middle_center);
}

void AnticCardViewerScreen::drawEventCard(LGFX_Sprite& c, int baseX, size_t viewIdx) {
    if (viewIdx >= gAnticViews.size()) return;
    const UiAnticView& v = gAnticViews[viewIdx];
    const int x = baseX + kCardPad;
    const int y = 38;
    const int w = kCardW;
    const int h = 178;

    c.fillSmoothRoundRect(x, y, w, h, 8, ui::PANEL);
    c.drawRoundRect(x, y, w, h, 8, ui::LINE);

    // Line 1: Header Badge (NOTIFY / SKIP) + Date/Time (T218: the badge sized to its text - the 24 px font overflowed it)
    const char* badge = v.notify ? uilang::tr(S::AnticNotify) : uilang::tr(S::AnticSkip);
    c.setFont(gUi.thai20());
    const int badgeW = c.textWidth(badge) + 12;
    c.fillSmoothRoundRect(x + 6, y + 5, badgeW, 20, 4, v.notify ? kColWinBg : ui::PANEL_HI);
    c.drawRoundRect(x + 6, y + 5, badgeW, 20, 4, v.notify ? kColWinBorder : ui::LINE);
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(v.notify ? kColWinText : ui::DIM);
    c.drawString(badge, x + 6 + badgeW / 2, y + 15);

    const String when = pastDayClockTh(v.epoch);
    c.setTextDatum(textdatum_t::middle_right);
    c.setTextColor(ui::DIM);
    c.drawString(when.c_str(), x + w - 6, y + 15);

    // T218: the planned reward:risk between the badge and the time (it ran off the card at the end of the levels row)
    if (v.price > 0 && v.sl > 0 && v.tp > 0 && fabs(v.price - v.sl) > 0.00001) {
        char rrBuf[24];
        snprintf(rrBuf, sizeof(rrBuf), "RR 1:%.1f", fabs(v.tp - v.price) / fabs(v.price - v.sl));
        const int gapL = x + 6 + badgeW + 6, gapR = x + w - 6 - c.textWidth(when.c_str()) - 6;
        const char* rr = c.textWidth(rrBuf) <= gapR - gapL ? rrBuf : rrBuf + 3;  // "1:1.0" when "RR " does not fit
        if (c.textWidth(rr) <= gapR - gapL) {
            c.setTextDatum(textdatum_t::middle_center);
            c.setTextColor(ui::ACCENT);
            c.drawString(rr, (gapL + gapR) / 2, y + 15);
        }
    }

    // Line 2: Asset & Timeframe + Direction Badge (BUY/SELL)
    const int pillW = kCompact ? 82 : 94;
    const String assetStr = anticShortName(v.name, v.symbol) + " " + v.timeframe;
    gUi.drawFitted(c, assetStr.c_str(), x + 6, y + 36, w - pillW - 16, gUi.thai20(), ui::TEXT, textdatum_t::middle_left);

    // Direction pill
    const bool buy = v.bias > 0;
    const bool sell = v.bias < 0;
    const uint16_t sideBg = buy ? kColWinBg : (sell ? kColLossBg : ui::PANEL_HI);
    const uint16_t sideBorder = buy ? kColWinBorder : (sell ? kColLossBorder : ui::LINE);
    const uint16_t sideFg = buy ? kColWinText : (sell ? kColLossText : ui::DIM);
    c.fillSmoothRoundRect(x + w - pillW - 6, y + 26, pillW, 22, 4, sideBg);
    c.drawRoundRect(x + w - pillW - 6, y + 26, pillW, 22, 4, sideBorder);
    char dirBuf[32];
    if (v.confidence > 0) {
        snprintf(dirBuf, sizeof(dirBuf), "%s %d%%", anticBiasTh(v.bias), (int)v.confidence);
    } else {
        snprintf(dirBuf, sizeof(dirBuf), "%s", anticBiasTh(v.bias));
    }
    gUi.drawFitted(c, dirBuf, x + w - pillW / 2 - 6, y + 37, pillW - 6, &fonts::FreeSansBold9pt7b, sideFg,
                   textdatum_t::middle_center);

    // Line 3: Trade Levels (Entry / SL / TP / RR)
    const int boxY = y + 50;
    c.fillSmoothRoundRect(x + 6, boxY, w - 12, 32, 6, ui::PANEL_HI);
    c.drawRoundRect(x + 6, boxY, w - 12, 32, 6, ui::LINE);

    c.setFont(gUi.thai20());
    c.setTextDatum(textdatum_t::middle_left);

    // Entry / SL / TP one after another by their measured width (T218: at fixed places the 24 px font ran them
    // into each other: "SL3,878.07TP3,852.72"); the "เข้า" label goes when a long price would not fit
    const String pxS = priceTh(v.price), slS = v.sl > 0 ? priceTh(v.sl) : String("-"), tpS = v.tp > 0 ? priceTh(v.tp) : String("-");
    const int gap = kCompact ? 2 : 4, sep = kCompact ? 6 : 12;
    const int body = c.textWidth(pxS.c_str()) + c.textWidth("SL") + gap + c.textWidth(slS.c_str()) + sep + c.textWidth("TP") + gap +
                     c.textWidth(tpS.c_str()) + sep;
    const char* entLbl = uilang::tr(S::AnticEntryShort);
    const bool entryLabel = body + c.textWidth(entLbl) + gap <= w - 20;
    c.setClipRect(x + 8, boxY, w - 16, 32);
    int cx = x + 10;
    auto put = [&](const char* s, uint16_t col, int after) {
        c.setTextColor(col);
        c.drawString(s, cx, boxY + 16);
        cx += c.textWidth(s) + after;
    };
    if (entryLabel) put(entLbl, ui::DIM, gap);
    put(pxS.c_str(), ui::TEXT, sep);
    put("SL", kColLossText, gap);
    put(slS.c_str(), kColLossText, sep);
    put("TP", kColWinText, gap);
    put(tpS.c_str(), kColWinText, 0);
    c.setClipRect(0, ui::kTitleH, ui::W, ui::H - ui::kTitleH - 22);

    // Line 4: Result banner
    uint16_t resCol = ui::DIM;
    const String resText = anticStatusLong(v, resCol);
    const int resY = y + 86;
    const uint16_t rBg = (resCol == ui::OK) ? kColWinBg : ((resCol == ui::ERR) ? kColLossBg : ui::PANEL_HI);
    const uint16_t rBorder = (resCol == ui::OK) ? kColWinBorder : ((resCol == ui::ERR) ? kColLossBorder : ui::LINE);
    const uint16_t rFg = (resCol == ui::OK) ? kColWinText : ((resCol == ui::ERR) ? kColLossText : ui::TEXT);
    c.fillSmoothRoundRect(x + 6, resY, w - 12, 22, 4, rBg);
    c.drawRoundRect(x + 6, resY, w - 12, 22, 4, rBorder);
    c.setFont(gUi.thai20());
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(rFg);
    c.drawString(resText.c_str(), x + w / 2, resY + 11);

    // Line 5: Reason
    if (v.reason[0]) {
        drawWrappedText(c, v.reason, x + 8, y + 114, w - 16, 3, gUi.thai20(), ui::TEXT, 18);
    }
}

void AnticCardViewerScreen::drawBottomBar(LGFX_Sprite& c) {
    // Arrow <
    c.setFont(&fonts::FreeSansBold12pt7b);
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(_cardIdx > 0 ? ui::ACCENT : 0x39E7);
    c.drawString("<", 18, 227);

    // Center badge
    c.setFont(gUi.thai20());
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(ui::TEXT);
    if (_cardIdx == 0) {
        c.drawString(uilang::tr(S::AnticDashTitle), ui::W / 2, 227);
    } else {
        char buf[32];
        snprintf(buf, sizeof(buf), uilang::tr(S::AnticCardFmt), _cardIdx, totalCards() - 1);
        c.drawString(buf, ui::W / 2, 227);
    }

    // Arrow >
    c.setFont(&fonts::FreeSansBold12pt7b);
    c.setTextDatum(textdatum_t::middle_center);
    c.setTextColor(_cardIdx < totalCards() - 1 ? ui::ACCENT : 0x39E7);
    c.drawString(">", ui::W - 18, 227);
}

void openAnticHistory() {
    gAnticViewer.open(AnticCardViewerScreen::FilterAll);
}

void openAnticWatchList() {
    fetchAlerts();
    int count = 0;
    uint32_t singleId = 0;
    for (const UiAlert& a : gAlertList) {
        if (a.kind == UiAlert::AnticWatch) {
            count++;
            singleId = a.id;
        }
    }
    if (count == 1) {
        openAlertDetail(UiAlert::AnticWatch, singleId);
        return;
    }
    gAlerts.setup(uilang::tr(S::AnticWatchListTitle), [](ListScreen& l) {
        fetchAlerts();
        int c = 0;
        for (const UiAlert& a : gAlertList) {
            if (a.kind != UiAlert::AnticWatch) continue;
            c++;
            const String title = String(uilang::tr(S::AnticWatchPrefix)) + anticShortName(a.label, a.what);
            const String value = a.sub;
            const uint32_t id = a.id;
            ListScreen::Item& it = l.addSubmenu(title, value, [id]() { openAlertDetail(UiAlert::AnticWatch, id); });
            it.valueColor = ui::OK;
        }
        if (c == 0) {
            l.add(uilang::tr(S::AnticNoWatch), "", nullptr);
            l.add(uilang::tr(S::AnticWatchHint), "", nullptr);
        }
    });
    gAlerts.onTick = rebuildOnChange;
    gUi.push(&gAlerts);
}

void openPriceAlertsList() {
    gAlerts.setup(uilang::tr(S::PriceAlertListTitle), [](ListScreen& l) {
        fetchAlerts();
        int count = 0;
        for (const UiAlert& a : gAlertList) {
            if (a.kind != UiAlert::Price) continue;
            count++;
            String value;
            if (a.what[0]) {
                value = a.what;
            } else {
                value = String(a.above ? uilang::tr(S::PriceAbovePrefix) : uilang::tr(S::PriceBelowPrefix)) +
                        priceTh(a.target);
            }
            const uint32_t id = a.id;
            ListScreen::Item& it = l.addSubmenu(a.label, value, [id]() { openAlertDetail(UiAlert::Price, id); });
            it.valueColor = ui::WARN;
        }
        if (count == 0) {
            l.add(uilang::tr(S::NoPriceAlerts), "", nullptr);
            l.add(uilang::tr(S::PriceAlertHint), "", nullptr);
        }
    });
    gAlerts.onTick = rebuildOnChange;
    gUi.push(&gAlerts);
}

void openRemindersList() {
    gAlerts.setup(uilang::tr(S::RemindersListTitle), [](ListScreen& l) {
        fetchAlerts();
        int count = 0;
        for (const UiAlert& a : gAlertList) {
            if (a.kind != UiAlert::Timer && a.kind != UiAlert::Reminder) continue;
            count++;
            String value;
            String title = a.label;
            if (a.kind == UiAlert::Timer) {
                if (!title.length()) title = uilang::tr(S::TimerTitle);
                value = leftTh(a.due);
            } else {
                value = dayTh(a.due) + " " + clockTh(a.due);
            }
            const UiAlert::Kind k = a.kind;
            const uint32_t id = a.id;
            ListScreen::Item& it = l.addSubmenu(title, value, [k, id]() { openAlertDetail(k, id); });
            it.valueColor = (k == UiAlert::Timer) ? ui::OK : ui::ACCENT;
        }
        if (count == 0) {
            l.add(uilang::tr(S::NoReminders), "", nullptr);
            l.add(uilang::tr(S::ReminderHint), "", nullptr);
        }
    });
    gAlerts.onTick = rebuildOnChange;
    gUi.push(&gAlerts);
}

void openAlertMinute(uint32_t id, int hour) {
    gSubPicker.setup(uilang::tr(S::MinuteLabel), [id, hour](ListScreen& l) {
        const UiAlert* a = findAlert(UiAlert::Reminder, id);
        struct tm d{};
        const time_t due = a ? (time_t)a->due : 0;
        localtime_r(&due, &d);
        for (int m = 0; m < 60; m += 5) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%02d:%02d", hour, m);
            ListScreen::Item& it = l.add(buf, "", [id, hour, m]() {
                const UiAlert* a = findAlert(UiAlert::Reminder, id);
                if (a) {
                    UiAlertEdit e;
                    e.op = UiAlertEdit::Update;
                    e.id = id;
                    e.due = withDayAndTime(a->due, -1, hour, m);
                    e.repeat = a->repeat;
                    sendAlertEdit(e);
                }
                gUi.pop();  // minutes
                gUi.pop();  // hours
            });
            if (m == d.tm_min / 5 * 5) it.checked = true;
        }
        l.reveal(d.tm_min / 5);
    });
    gUi.push(&gSubPicker);
}
}  // namespace

void openAlerts() {
    gAlertsHub.open();
}

namespace {
void openAlertDetail(UiAlert::Kind kind, uint32_t id) {
    const char* title = kind == UiAlert::AnticWatch ? uilang::tr(S::AnticWatchListTitle)
                        : kind == UiAlert::Price    ? uilang::tr(S::AlertPriceTitle)
                        : kind == UiAlert::Timer    ? uilang::tr(S::TimerTitle)
                                                    : uilang::tr(S::ReminderTitle);
    gAlertDetail.setup(title, [kind, id](ListScreen& l) {
        fetchAlerts();
        const UiAlert* a = findAlert(kind, id);
        if (!a) {
            l.add(uilang::tr(S::AlertGone), uilang::tr(S::AlertGoneSub), nullptr);
            return;
        }
        if (kind == UiAlert::AnticWatch) {
            l.add(uilang::tr(S::AssetLabel), anticShortName(a->label, a->what), nullptr).valueColor = ui::ACCENT;
            l.add(uilang::tr(S::SymbolLabel), a->what, nullptr);
            l.add(uilang::tr(S::StatusLabel), uilang::tr(S::WatchActiveStatus), nullptr).valueColor = ui::OK;
            l.add(uilang::tr(S::DetectionLabel), a->sub, nullptr);
            l.add(uilang::tr(S::LastEvalLabel), a->due ? pastDayClockTh(a->due) : String(uilang::tr(S::WaitNextBar)), nullptr);

            refreshAnticViews();
            for (const UiAnticView& v : gAnticViews) {
                if (!strcmp(v.symbol, a->what) || (a->label[0] && strstr(v.name, a->label))) {
                    String sigText = String(anticBiasTh(v.bias));
                    if (v.confidence > 0) sigText += " (" + String((unsigned)v.confidence) + "%)";
                    sigText += " @ " + priceTh(v.price);
                    uint16_t sigCol = v.bias > 0 ? ui::OK : (v.bias < 0 ? ui::ERR : ui::DIM);
                    l.add(uilang::tr(S::LastSignalLabel), sigText, nullptr).valueColor = sigCol;
                    uint16_t stCol = ui::DIM;
                    l.add(uilang::tr(S::LastResultLabel), anticStatusShort(v, stCol), nullptr).valueColor = stCol;
                    break;
                }
            }

            const String sym = a->what;
            l.add(uilang::tr(S::AnticStopWatch), uilang::tr(S::Delete), [kind, id, sym]() {
                gConfirm.ask(uilang::tr(S::AnticStopWatchTitle), uilang::tr(S::AnticStopWatchConfirm),
                             uilang::tr(S::AnticStopWatchBtn), [kind, id, sym]() {
                                 UiAlertEdit e;
                                 e.op = UiAlertEdit::Remove;
                                 e.kind = kind;
                                 e.id = id;
                                 snprintf(e.label, sizeof(e.label), "%s", sym.c_str());
                                 sendAlertEdit(e);
                                 gUi.pop();
                             });
            }).valueColor = ui::ERR;
            return;
        }
        if (kind == UiAlert::Price && a->what[0]) {
            l.add(a->label, "", nullptr);
            l.add(uilang::tr(S::ConditionLabel), a->what, nullptr).valueColor = ui::WARN;
            if (a->editable) {
                l.addSubmenu(uilang::tr(S::RsiLevelLabel), String((int)lround(a->target)), [id]() {
                    const UiAlert* a = findAlert(UiAlert::Price, id);
                    if (!a) return;
                    static char initial[8];
                    snprintf(initial, sizeof(initial), "%d", (int)lround(a->target));
                    KeyboardScreen::Options o;
                    o.title = "RSI (1-99)";
                    o.initial = initial;
                    o.maxBytes = 2;
                    o.asciiOnly = true;
                    gKeyboard.open(o, [id](const String& t) {
                        const double level = atof(t.c_str());
                        if (!(level >= 1 && level <= 99)) return;
                        UiAlertEdit e;
                        e.op = UiAlertEdit::Update;
                        e.kind = UiAlert::Price;
                        e.id = id;
                        e.target = level;
                        sendAlertEdit(e);
                    });
                }).valueColor = ui::WARN;
            }
            l.add(uilang::tr(S::PriceCheckLabel), uilang::tr(S::CheckEvery2mBar), nullptr);
        } else if (kind == UiAlert::Price) {
            l.add(a->label, "", nullptr);
            l.addSubmenu(a->above ? uilang::tr(S::NotifyAbove) : uilang::tr(S::NotifyBelow), priceTh(a->target), [id]() {
                const UiAlert* a = findAlert(UiAlert::Price, id);
                if (!a) return;
                static char initial[24];
                snprintf(initial, sizeof(initial), "%.6g", a->target);
                KeyboardScreen::Options o;
                o.title = uilang::tr(S::PriceTargetPrompt);
                o.initial = initial;
                o.maxBytes = 16;
                o.asciiOnly = true;
                gKeyboard.open(o, [id](const String& t) {
                    String v = t;
                    v.replace(",", "");
                    const double target = atof(v.c_str());
                    if (!(target > 0)) return;
                    UiAlertEdit e;
                    e.op = UiAlertEdit::Update;
                    e.kind = UiAlert::Price;
                    e.id = id;
                    e.target = target;
                    sendAlertEdit(e);
                });
            }).valueColor = ui::WARN;
            l.add(uilang::tr(S::PriceCheckLabel), uilang::tr(S::Every2Min), nullptr);
        } else if (kind == UiAlert::Timer) {
            l.add(a->label[0] ? a->label : uilang::tr(S::TimerTitle), "", nullptr);
            l.add(uilang::tr(S::RingsAt), clockTh(a->due), nullptr);
            l.add(uilang::tr(S::TimeLeft), leftTh(a->due), nullptr).valueColor = ui::OK;
        } else {
            l.addSubmenu(uilang::tr(S::MessageLabel), a->label, [id]() {
                const UiAlert* a = findAlert(UiAlert::Reminder, id);
                if (!a) return;
                static char initial[96];
                snprintf(initial, sizeof(initial), "%s", a->label);
                KeyboardScreen::Options o;
                o.title = uilang::tr(S::MessagePrompt);
                o.initial = initial;
                o.maxBytes = 90;
                gKeyboard.open(o, [id](const String& t) {
                    if (!t.length()) return;
                    UiAlertEdit e;
                    e.op = UiAlertEdit::Update;
                    e.id = id;
                    const UiAlert* a = findAlert(UiAlert::Reminder, id);
                    e.repeat = a ? a->repeat : 0;
                    snprintf(e.label, sizeof(e.label), "%s", t.c_str());
                    sendAlertEdit(e);
                });
            });
            l.addSubmenu(uilang::tr(S::DayLabel), dayTh(a->due), [id]() {
                gPicker.setup(uilang::tr(S::PickDayTitle), [id](ListScreen& l) {
                    const UiAlert* a = findAlert(UiAlert::Reminder, id);
                    if (!a) return;
                    for (int d = 0; d < 14; d++) {
                        const uint32_t t = withDayAndTime(a->due, d, -1, -1);
                        if (t <= (uint32_t)time(nullptr)) continue;
                        ListScreen::Item& it = l.add(dayTh(t), clockTh(t), [id, t]() {
                            const UiAlert* a = findAlert(UiAlert::Reminder, id);
                            UiAlertEdit e;
                            e.op = UiAlertEdit::Update;
                            e.id = id;
                            e.due = t;
                            e.repeat = a ? a->repeat : 0;
                            sendAlertEdit(e);
                            gUi.pop();
                        });
                        it.checked = dayTh(t) == dayTh(a->due);
                    }
                });
                gUi.push(&gPicker);
            });
            l.addSubmenu(uilang::tr(S::TimeLabel), clockTh(a->due), [id]() {
                gPicker.setup(uilang::tr(S::HourLabel), [id](ListScreen& l) {
                    const UiAlert* a = findAlert(UiAlert::Reminder, id);
                    struct tm d{};
                    const time_t due = a ? (time_t)a->due : 0;
                    localtime_r(&due, &d);
                    for (int h = 0; h < 24; h++) {
                        char buf[12];
                        snprintf(buf, sizeof(buf), "%02d:00", h);
                        l.addSubmenu(buf, "", [id, h]() { openAlertMinute(id, h); }).checked = h == d.tm_hour;
                    }
                    l.reveal(d.tm_hour);
                });
                gUi.push(&gPicker);
            });
            l.addSubmenu(uilang::tr(S::RepeatLabel), repeatTh(a->repeat), [id]() {
                gPicker.setup(uilang::tr(S::RepeatLabel), [id](ListScreen& l) {
                    const UiAlert* a = findAlert(UiAlert::Reminder, id);
                    for (uint8_t r = 0; r < 4; r++) {
                        ListScreen::Item& it = l.add(repeatTh(r), "", [id, r]() {
                            UiAlertEdit e;
                            e.op = UiAlertEdit::Update;
                            e.id = id;
                            e.repeat = r;
                            sendAlertEdit(e);
                            gUi.pop();
                        });
                        it.checked = a && a->repeat == r;
                    }
                });
                gUi.push(&gPicker);
            });
        }
        l.add(uilang::tr(S::Delete), "", [kind, id]() {
            gConfirm.ask(uilang::tr(S::Delete),
                         uilang::pick("ลบรายการนี้? ย้อนกลับไม่ได้", "Delete this item? Cannot be undone",
                                      "删除此项？无法恢复", "Xóa mục này? Không thể hoàn tác",
                                      "Hapus item ini? Tidak bisa dibatalkan"),
                         uilang::tr(S::Delete), [kind, id]() {
                             UiAlertEdit e;
                             e.op = UiAlertEdit::Remove;
                             e.kind = kind;
                             e.id = id;
                             sendAlertEdit(e);
                             gUi.pop();
                         });
        }).valueColor = ui::ERR;
    });
    gAlertDetail.onTick = rebuildOnChange;
    gUi.push(&gAlertDetail);
}
}  // namespace

namespace settingsui {

void openAlerts() { ::openAlerts(); }

void openCalibration() { gUi.push(&gCalibration); }

void openMenu() {
    gLauncher.setPage(0);
    gUi.push(&gLauncher);
}

void openLanguageModes(int page) { openLanguageScreen(page); }  // T238

bool openPage(const char* page) {
    if (!strcmp(page, "menu")) openMenu();
    else if (!strcmp(page, "menu2")) {
        gLauncher.setPage(1);
        if (gUi.top() != &gLauncher) gUi.push(&gLauncher);
    } else if (!strcmp(page, "wifi")) openWifi();
    else if (!strcmp(page, "persona")) openCatPersona();
    else if (!strcmp(page, "ai")) openCatAi();
    else if (!strcmp(page, "audio")) openCatAudio();
    else if (!strcmp(page, "display")) openCatDisplay();
    else if (!strcmp(page, "clocktheme")) openClockThemes();
    else if (!strcmp(page, "clockcolor")) openClockColors();
    else if (!strcmp(page, "alerts")) openAlerts();
    else if (!strcmp(page, "antichistory")) openAnticHistory();
    else if (!strcmp(page, "anticdash")) openAnticDashboard();
    else if (!strcmp(page, "city")) openWeatherCity();
    else if (!strcmp(page, "profile")) openProfiles();
    else if (!strcmp(page, "voice")) openVoices();
    else if (!strcmp(page, "info")) gUi.push(&gInfo);
    else if (!strcmp(page, "language")) openLanguageScreen(0);  // T238
    else if (!strcmp(page, "uilang") || !strcmp(page, "uilanguage")) openUiLanguage();
    else if (!strcmp(page, "ailang")) openLanguage();
    else if (!strcmp(page, "interpreter")) openLanguageScreen(1);
    else if (!strcmp(page, "lesson")) openLanguageScreen(2);
    else if (!strcmp(page, "meeting")) openLanguageScreen(3);
    else if (!strcmp(page, "update")) openUpdate();
    else if (!strcmp(page, "calibrate")) openCalibration();
    else if (!strcmp(page, "agent") || !strcmp(page, "user") || !strcmp(page, "apikey")) {
        openMenu();
        const SettingsData d = gSettings.get();
        if (!strcmp(page, "agent")) {
            editText(uilang::tr(S::AgentNameTitle), d.agentName, 45, false, false, [](SettingsData& x, const String& t) {
                if (t.length()) strncpy(x.agentName, t.c_str(), sizeof(x.agentName) - 1);
            });
        } else if (!strcmp(page, "user")) {
            editText(uilang::tr(S::UserNameTitle), d.userName, 45, false, false, [](SettingsData& x, const String& t) {
                strncpy(x.userName, t.c_str(), sizeof(x.userName) - 1);
            });
        } else {
            editText("Gemini API Key", d.apiKey, 120, true, true, [](SettingsData& x, const String& t) {
                strncpy(x.apiKey, t.c_str(), sizeof(x.apiKey) - 1);
            });
        }
    } else {
        return false;
    }
    return true;
}

}  // namespace settingsui
