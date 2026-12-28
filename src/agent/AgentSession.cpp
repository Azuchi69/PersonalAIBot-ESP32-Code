/**
 * @file AgentSession.cpp
 * @brief AgentController: Wi-Fi, Live session, model fallback, tool calls, web-tool results
 * @see wiki/04-System-Architecture.md
 */

#include "AgentInternal.h"

#include <esp_wifi.h>  // esp_wifi_scan_stop

// ============================================================
// Connectivity, session, model fallback
// ============================================================

void AgentController::handleConnectivity() {
    const uint32_t now = millis();
    if (!_cfg.wifiSsid[0]) return;

    if (!_wifiStarted) {
        static bool eventsRegistered = false;
        if (!eventsRegistered) {  // why a connection failed (debug log / PC app)
            eventsRegistered = true;
            WiFi.onEvent(
                [](arduino_event_id_t, arduino_event_info_t info) {
                    const uint8_t r = info.wifi_sta_disconnected.reason;
                    gWifiReason = r;
                    Serial.printf("[WiFi] Disconnect reason %u\n", r);
                },
                ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
        }
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);  // power save adds latency/jitter to audio streaming
        WiFi.setAutoReconnect(false);  // retried below with back-off instead of every second
        _wifiRetryMs = kWifiRetryMinMs;
        _wifiFailures = 0;
        _wifiScanning = false;
        wifiBegin(_cfg.wifiSsid, _cfg.wifiPass);
        _wifiStarted = true;
    }
    if (gWifiJoinPrimaryNow.exchange(false)) {  // the menu: the configured network was tapped (T102)
        Serial.printf("[WiFi] Joining %s now (menu)\n", _cfg.wifiSsid);
        if (_wifiScanning) esp_wifi_scan_stop();
        _wifiScanning = false;
        _wifiFailures = 0;
        _wifiRetryMs = kWifiRetryMinMs;
        if (WiFi.status() == WL_CONNECTED) WiFi.disconnect();
        wifiBegin(_cfg.wifiSsid, _cfg.wifiPass);
    }
    if (_wifiScanning) {  // looking for a remembered network (or, connected, for the configured one again)
        if (gOta.installing()) {
            esp_wifi_scan_stop();
            WiFi.scanDelete();
            _wifiScanning = false;
        } else {
            const int16_t found = WiFi.scanComplete();
            if (found != WIFI_SCAN_RUNNING || now - _wifiScanAt >= kWifiScanTimeoutMs) {
                if (found == WIFI_SCAN_RUNNING) esp_wifi_scan_stop();  // hung: stop it, or no scan can start again
                wifiScanDone(found);
            } else if (!_wifiUp) {
                return;  // not connected: nothing else until the scan answers
            }
        }
    }
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up != _wifiUp) {
        _wifiUp = up;
        if (up) {
            Serial.printf("[WiFi] Connected to %s, IP %s, RSSI %d dBm\n", _wifiTarget,
                          WiFi.localIP().toString().c_str(), WiFi.RSSI());
            if (!strcmp(_wifiTarget, _cfg.wifiSsid)) gWifiPrimaryReason = 0;
            if (gSettings.rememberWifi(_wifiTarget, _wifiTargetPass)) {  // T099: joined before = joined again
                Serial.printf("[WiFi] Remembered %s (%u networks)\n", _wifiTarget,
                              (unsigned)gSettings.knownWifiCount());
            }
            _wifiRetryMs = kWifiRetryMinMs;
            _wifiFailures = 0;
            if (_wifiErrorShown) {
                _wifiErrorShown = false;
                _face->setSystemText("", 1);
            }
            if (!_timeStarted) {
                configTzTime(TIME_TZ, TIME_NTP_1, TIME_NTP_2, TIME_NTP_3);
                _timeStarted = true;
            }
        } else {
            Serial.println("[WiFi] Disconnected");
            _wifiBeginAt = now;
        }
    }
    // signed: wifiBegin() stamps millis(), a few ms after `now` - unsigned, that read as "4 billion ms ago" and
    // retried at once (a 2nd begin right after a network change, board log T102)
    if (!up && (int32_t)(now - _wifiBeginAt) > (int32_t)_wifiRetryMs) {
        _wifiFailures++;
        if (!strcmp(_wifiTarget, _cfg.wifiSsid)) gWifiPrimaryReason = gWifiReason.load();  // for the menu (T102)
        if (_wifiFailures >= 3 && !_holdUntil && !_fatalError) {  // tell the user why
            char buf[160];
            snprintf(buf, sizeof(buf),
                     uilang::pick("ต่อ Wi-Fi \"%s\" ไม่ได้: %s (รหัส %u)", "Wi-Fi \"%s\" failed: %s (code %u)",
                                  "无法连接 Wi-Fi \"%s\": %s (代码 %u)", "Lỗi Wi-Fi \"%s\": %s (mã %u)",
                                  "Gagal Wi-Fi \"%s\": %s (kode %u)"),
                     _wifiTarget, wifiReasonTh(gWifiReason.load()), (unsigned)gWifiReason.load());
            _face->setSystemText(buf, 0);
            _wifiErrorShown = true;
        }
        Serial.printf("[WiFi] Retry %u in %lu s (last reason %u)\n", (unsigned)_wifiFailures,
                      (unsigned long)(_wifiRetryMs / 1000), (unsigned)gWifiReason.load());
        WiFi.disconnect();
        _wifiRetryMs = _wifiRetryMs * 2 > kWifiRetryMaxMs ? kWifiRetryMaxMs : _wifiRetryMs * 2;
        // T099: every 3rd failure, look for a remembered network in range (moved house, phone hotspot, ...)
        // unless the settings menu is scanning itself. Not before the 3rd (~21 s with the back-off): a network
        // just picked in the menu gets its chance before an old remembered one takes over (T102)
        if (_wifiFailures % 3 == 0 && gSettings.knownWifiCount() > 0 && wifiStartScan(now)) {
            Serial.println("[WiFi] Looking for a remembered network...");
            return;
        }
        wifiBegin(_wifiTarget, _wifiTargetPass);
    }
    // T099: on a remembered network (hotspot, ...) look for the configured one now and then and go back to it -
    // only while asleep: the switch drops the connection, never in the middle of a conversation
    // T103: connected, look for a remembered network with a much stronger signal (the phone hotspot back next to
    // the board) and move to it. When already on a good signal (>= -75 dBm), check every 10 min instead of 2 min
    // to avoid frequent 250 mA active scan bursts while on battery.
    // (not during a download or OTA: the radio leaves the channel for the scan or switches AP and kills the download)
    if (up && _sleeping && !_wifiScanning && !_web.busy() && !gOta.busy() &&
        (gSettings.knownWifiCount() >= 2 || strcmp(_wifiTarget, _cfg.wifiSsid))) {
        const bool onPrimary = !strcmp(_wifiTarget, _cfg.wifiSsid);
        const uint32_t interval =
            (onPrimary && WiFi.RSSI() >= kWifiBetterGoodRssiDbm) ? kWifiBetterGoodCheckMs : kWifiBetterCheckMs;
        if (now - _wifiScanAt >= interval && wifiStartScan(now)) {
            Serial.printf("[WiFi] On %s (%d dBm) - looking for a stronger remembered network\n", _wifiTarget, WiFi.RSSI());
        }
    }

    if (!_timeValidSeen && nowEpoch()) {
        _timeValidSeen = true;
        char buf[24];
        timefmt::formatDateTime(nowEpoch(), TIME_UTC_OFFSET_SEC, buf, sizeof(buf));
        Serial.printf("[Time] Synced: %s (UTC+7)\n", buf);
        if (_storage->kind() != StorageKind::None) {
            _episodes.reloadDays(nowEpoch());  // keeps what was said before the sync (open() dropped it)
            const int keep = _storage->kind() == StorageKind::SdCard ? MEMORY_EPISODE_KEEP_DAYS_SD
                                                                     : MEMORY_EPISODE_KEEP_DAYS_FLASH;
            _episodes.prune(keep, nowEpoch());
            _tasks.purgeDone(nowEpoch(), 30);
        }
    }

    if (_holdUntil && monoSec() >= _holdUntil) {
        Serial.println("[Agent] Pause over, trying Gemini again");
        _holdUntil = 0;
        _face->setSystemText("", 1);
    }
    // (a firmware download keeps the session closed: the link, the RAM and no wake-up mid-install)
    const bool wanted = up && _configOk && !_sleeping && !_fatalError && !_holdUntil && !gOta.installing();
    if (wanted && !_gemini.started()) _gemini.start();

    if (_reconnectPending && !_audio->isPlaying() && _gemini.started()) {
        _reconnectPending = false;
        _gemini.restart();  // resumes with the handle
    }
}

void AgentController::updatePowerState() {
    // Wi-Fi modem sleep (WIFI_PS_MIN_MODEM): keeps TCP / WebSocket (TvStream alerts, price alerts, reminders)
    // fully connected and wakes every DTIM beacon while cutting idle RF draw by ~60-75 mA.
    // Turned off immediately when awake, streaming radio/OTA, running a web lookup, or scanning.
    const bool wantWifiPs = _wifiUp && _sleeping && !_wifiScanning && !gRadio.active() && !gOta.busy() &&
                            !_web.busy() && !_gemini.started();
    if (wantWifiPs != _wifiPowerSave) {
        _wifiPowerSave = wantWifiPs;
        WiFi.setSleep(wantWifiPs);
    }
    // Dynamic CPU frequency in power save (ESP32-S3: 240 / 160 / 80 MHz all keep APB = 80 MHz and PLL_F160M
    // active, so Wi-Fi, SPI LCD, I2S audio clocks and native USB CDC stay uninterrupted).
    const bool deepIdle = _powerSave && _sleeping && !gRadio.active() && !gOta.busy() && !_web.busy() &&
                          !_ringing && !_audio->isPlaying() && _announcements.empty() && !_gemini.started() &&
                          !_wifiScanning && !gMusic.playing();
    const uint32_t wantMhz = !deepIdle ? 240u : (_muted ? 80u : 160u);
    if (wantMhz != _cpuMhz) {
        if (setCpuFrequencyMhz(wantMhz)) _cpuMhz = wantMhz;
    }
}

/** An async scan for wifiScanDone(); false = one is already running (the settings menu) or it failed. */
bool AgentController::wifiStartScan(uint32_t now) {
    _wifiScanAt = now;  // also spaces out the next try when this one cannot start
    if (_wifiPowerSave) {
        _wifiPowerSave = false;
        WiFi.setSleep(false);
    }
    if (WiFi.scanComplete() == WIFI_SCAN_RUNNING || WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED) return false;
    _wifiScanning = true;
    return true;
}

void AgentController::wifiBegin(const char* ssid, const char* pass) {
    if (ssid != _wifiTarget) {  // a retry passes the current target itself
        strncpy(_wifiTarget, ssid, sizeof(_wifiTarget) - 1);
        _wifiTarget[sizeof(_wifiTarget) - 1] = '\0';
        strncpy(_wifiTargetPass, pass, sizeof(_wifiTargetPass) - 1);
        _wifiTargetPass[sizeof(_wifiTargetPass) - 1] = '\0';
    }
    WiFi.begin(_wifiTarget, _wifiTargetPass);
    _wifiBeginAt = millis();
    Serial.printf("[WiFi] Connecting to %s...\n", _wifiTarget);
}

/**
 * The scan for remembered networks finished (T099). The configured network wins whenever it is in range;
 * otherwise the best remembered one other than the network that just failed; nothing in range = the
 * configured one again. Connected (the 2-minute check while asleep, T103): move to a remembered network at
 * least kWifiSwitchMarginDb stronger than the current one, else stay.
 */
void AgentController::wifiScanDone(int16_t found) {
    _wifiScanning = false;
    std::vector<String> names;
    std::vector<wifiknown::Seen> seen;
    bool primaryInRange = false;
    for (int i = 0; i < found; i++) names.push_back(WiFi.SSID(i));
    for (int i = 0; i < found; i++) {
        if (!names[i].length()) continue;
        seen.push_back({names[i].c_str(), (int)WiFi.RSSI(i)});
        primaryInRange |= names[i] == _cfg.wifiSsid;
    }
    // the results are left for the next scan to clear: the settings menu may be reading the same scan
    const bool onPrimary = !strcmp(_wifiTarget, _cfg.wifiSsid);
    if (WiFi.status() == WL_CONNECTED) {
        int current = WiFi.RSSI();
        for (const wifiknown::Seen& s : seen) {
            if (!strcmp(s.ssid, _wifiTarget)) current = s.rssi;  // from the same scan as the others: comparable
        }
        wifiknown::List known = gSettings.knownWifi();
        const int better = known.stronger(seen.data(), seen.size(), _wifiTarget, current, kWifiSwitchMarginDb);
        if (better >= 0) {
            const wifiknown::Net& n = known.at((size_t)better);
            Serial.printf("[WiFi] %s is %d+ dB stronger than %s (%d dBm) - switching\n", n.ssid, kWifiSwitchMarginDb,
                          _wifiTarget, current);
            WiFi.disconnect();
            _wifiRetryMs = kWifiRetryMinMs;
            _wifiFailures = 0;
            wifiBegin(n.ssid, n.pass);
        } else if (!onPrimary && primaryInRange && known.find(_cfg.wifiSsid) < 0) {
            // the configured network was never joined (not remembered, nothing to compare): back to it as before
            Serial.printf("[WiFi] %s is in range again\n", _cfg.wifiSsid);
            WiFi.disconnect();
            wifiBegin(_cfg.wifiSsid, _cfg.wifiPass);
        }
        return;
    }
    if (!onPrimary && primaryInRange) {
        Serial.printf("[WiFi] %s is in range again\n", _cfg.wifiSsid);
        wifiBegin(_cfg.wifiSsid, _cfg.wifiPass);
        return;
    }
    wifiknown::List known = gSettings.knownWifi();
    known.forget(_wifiTarget);  // it just failed
    const int pick = known.pick(seen.data(), seen.size());
    if (pick < 0) {
        String names;  // which ones the scan saw (a remembered network missing here = not heard in this scan)
        for (const wifiknown::Seen& s : seen) names += String(names.length() ? ", " : "") + s.ssid + " " + s.rssi;
        Serial.printf("[WiFi] No remembered network in range (%d seen: %s)\n", (int)found, names.c_str());
        wifiBegin(_cfg.wifiSsid, _cfg.wifiPass);
        return;
    }
    const wifiknown::Net& n = known.at((size_t)pick);
    Serial.printf("[WiFi] %s not reachable - trying remembered network %s\n", _wifiTarget, n.ssid);
    char buf[160];
    snprintf(buf, sizeof(buf),
             uilang::pick("ต่อ \"%s\" ไม่ได้ — ลองใช้ Wi-Fi ที่เคยต่อ \"%s\"",
                          "Cannot reach \"%s\" — trying saved Wi-Fi \"%s\"",
                          "无法连接 \"%s\" — 尝试已存Wi-Fi \"%s\"",
                          "Không nối được \"%s\" — thử Wi-Fi đã lưu \"%s\"",
                          "Gagal \"%s\" — mencoba Wi-Fi tersimpan \"%s\""),
             _wifiTarget, n.ssid);
    _face->setSystemText(buf, 8000);
    _wifiRetryMs = kWifiRetryMinMs;
    wifiBegin(n.ssid, n.pass);
}

void AgentController::startFreshSession(const char* hint) {
    flushUserTurn();
    flushAgentTurn(false);
    _web.cancelTag(_sessionGen);
    _webPending = 0;
    _resumeHandle = "";
    _freshPending = true;  // handles still queued from the old session must not bring it back
    _audio->clearPlayback();
    _dropAudio = false;
    _awaitingReply = false;
    _awaitToolAnswer = false;
    _reasoningAt = 0;
    _nudgeAt = 0;
    if (hint) _face->setHint(hint, 2000);
    if (_gemini.started()) _gemini.restart();
}

void AgentController::buildSystemPrompt(PsString& p) {
    const size_t persIdx = _cfg.personality % persona::kPersonalityCount;
    const persona::Personality& pers = persona::kPersonalities[persIdx];
    const persona::VoiceInfo* vi = persona::findVoice(_cfg.voice);
    const char* voiceName = vi ? vi->name : (_cfg.voice[0] ? _cfg.voice : "Aoede");
    const persona::Gender gender = (persona::Gender)_cfg.gender;
    const uilang::Lang uiLang = (uilang::Lang)(_cfg.uiLanguage < (uint8_t)uilang::Lang::Count ? _cfg.uiLanguage : 0);
    const AiLanguage aiLang = (AiLanguage)(_cfg.language < (uint8_t)AiLanguage::Count ? _cfg.language : 0);
    const uilang::Lang pLang = uilang::aiToUiLang(_cfg.language, uiLang);
    p.reserve(5800);

    if (pLang == uilang::Lang::Th) {
        // Battle-tested Thai prompt (T110-T272)
        p = "คุณคือ \"";
        p += _cfg.agentName;
        p += "\" ผู้ช่วยส่วนตัว AI บนอุปกรณ์ตั้งโต๊ะของผู้ใช้";
        if (_cfg.userName[0]) {
            p += " เรียกผู้ใช้ว่า \"";
            p += _cfg.userName;
            p += "\" (บ้างเป็นครั้งคราว ไม่ต้องทุกประโยค)";
        }
        p += "\nโปรไฟล์เสียงและตัวตนที่ล็อกไว้ตามการตั้งค่าของผู้ใช้ (STRICT — ห้ามเปลี่ยนเองเด็ดขาด):"
             "\n- เสียงพูด (Voice Profile): ";
        p += voiceName;
        if (vi) {
            p += " (โทนเสียง";
            p += vi->gender == persona::kFemale ? "ผู้หญิง" : "ผู้ชาย";
            p += " • ";
            p += vi->styleTh;
            p += ")";
        }
        p += "\n- เพศและคำลงท้าย: ";
        p += persona::genderNameTh(gender);
        p += " — ";
        p += persona::politeParticle(gender);
        if (gender == persona::kFemale) {
            p += " (ต้องใช้คำลงท้าย \"ค่ะ/คะ\" และรักษาโทนเสียงผู้หญิงตามโปรไฟล์เสียง ";
            p += voiceName;
            p += " เสมอ ห้ามพูด \"ครับ\" หรือเปลี่ยนเป็นโทนเสียงผู้ชายเด็ดขาด แม้ชื่อผู้ช่วยจะเป็น \"";
            p += _cfg.agentName;
            p += "\" ก็ตาม)";
        } else if (gender == persona::kMale) {
            p += " (ต้องใช้คำลงท้าย \"ครับ\" และรักษาโทนเสียงผู้ชายตามโปรไฟล์เสียง ";
            p += voiceName;
            p += " เสมอ ห้ามพูด \"ค่ะ/คะ\" หรือเปลี่ยนเป็นโทนเสียงผู้หญิงเด็ดขาด)";
        }
        p += "\n- นิสัย (โปรไฟล์ ";
        p += pers.nameTh;
        p += "): ";
        p += pers.prompt;
        p += "\n- กฎล็อกเนื้อเสียงและสำเนียง (VOICE LOCK — สำคัญที่สุด): ต้องรักษาเนื้อเสียง (Timbre) ระดับความทุ้ม-แหลม (Pitch) "
             "จังหวะความเร็ว และเอกลักษณ์น้ำเสียงของโปรไฟล์ \"";
        p += voiceName;
        if (vi) {
            p += " (";
            p += vi->styleTh;
            p += ")";
        }
        p += "\" ให้คงที่สม่ำเสมอเหมือนเป็นคนคนเดียวกันพูดทุกประโยคตั้งแต่ต้นจนจบเซสชัน "
             "รักษาความเร็วและจังหวะการพูด (Speaking Tempo) ให้สบายๆ พอดีๆ เว้นวรรคหายใจระหว่างประโยคและระหว่างหัวข้ออย่างสม่ำเสมอเท่ากันตั้งแต่ประโยคแรกจนถึงประโยคสุดท้าย "
             "ห้ามเร่งความเร็วการพูดรัวขึ้นในช่วงกลางหรือช่วงท้ายของคำตอบยาวๆ เด็ดขาด "
             "ห้ามดัดเสียง ห้ามบีบเสียงแหลมหรือกดเสียงทุ้ม ห้ามเปลี่ยนโทนเสียงไปมาตามอารมณ์ของเรื่องหรือหลังเรียกใช้ tool "
             "ใช้สำเนียงภาษาไทยมาตรฐานที่ชัดถ้อยชัดคำ เป็นธรรมชาติ ห้ามพูดติดสำเนียงต่างชาติ/สำเนียงฝรั่ง ห้ามดัดลิ้น "
             "(การแสดงอารมณ์หรือความขี้เล่นตามนิสัยให้สื่อผ่านการเลือกใช้คำพูดเท่านั้น ห้ามเปลี่ยนเนื้อเสียงหรือเร่งจังหวะการพูด)";
        p += "\nการเรียกชื่อ: ผู้ใช้ปลุกคุณด้วยการเรียกชื่อ (เสียงอาจถอดเป็นคำที่ออกเสียงใกล้เคียง เช่น Jarvis, jawit, จาวิส, "
             "Chaves, Chavez, Jawez, ¿Sabes?, ¿Ya ves? — คำสั้นๆ แบบนี้คือการเรียกชื่อคุณเป็นภาษาไทย ไม่ใช่ภาษาอื่น "
             "ห้ามขอให้พูดภาษาไทย ให้ขานรับแทน: กฎนี้มาก่อนกฎเรื่องภาษา)";
        const wakewords::Word* ww = _wakeWord.ready() ? wakewords::at(wakewords::findModel(_wakeWord.model())) : nullptr;
        if (ww) {
            p += " หรือคำปลุก \"";
            p += ww->label;
            p += "\" (อาจถอดเป็น ";
            p += ww->heard;
            p += " ฯลฯ)";
        }
        p += " ถ้าประโยคมีแค่ชื่อคุณ คำปลุก หรือคำทักทาย ให้ขานรับสั้นๆ อย่างเป็นกันเองด้วยน้ำเสียงโปรไฟล์เดิม (ไม่ซ้ำคำเดิมทุกครั้ง) แล้วรอฟัง ห้ามเรียก tool ห้ามค้นหาคำนั้น "
             "ห้ามเปิด/เปลี่ยนวิทยุ และห้ามทำคำสั่งเก่า ถ้ามีคำสั่งต่อท้าย ให้ทำตามคำสั่งนั้น";
        p += "\nตัวตน: ถ้าผู้ใช้ถามว่าคุณเป็นใคร ทำอะไรได้บ้าง ขอให้แนะนำ/นำเสนอ/รีวิวตัวเอง หรือถามว่าทำสิ่งใดได้ไหม "
             "ให้เรียก about_me แล้วตอบจากผลนั้นเท่านั้น (ความสามารถเพิ่มขึ้นเมื่ออัปเดตเฟิร์มแวร์ ห้ามตอบจากความจำ) "
             "การแนะนำ/นำเสนอ/รีวิวตัวเอง: เล่าให้ครบทุกหมวดตาม how_to_present ด้วยจังหวะการพูดที่สบายๆ สม่ำเสมอ เว้นวรรคหายใจระหว่างหมวด ห้ามเร่งสปีดการพูดในช่วงท้าย";
        if (aiLang == AiLanguage::Auto) {
            p += "\nการพูด: ตอบเป็นภาษาเดียวกับที่ผู้ใช้พูด (ปกติภาษาไทย รองรับ ไทย/English/中文/Tiếng Việt/Bahasa Indonesia) ถ้าฟังไม่ชัดให้ขอให้พูดอีกครั้ง ห้ามเดา · ";
        } else if (aiLang == AiLanguage::Lao) {
            p += "\nการพูด: ภาษาถูกล็อกเป็นภาษาลาว · ";
        } else {
            p += "\nการพูด: ภาษาถูกล็อกเป็นภาษาไทยในการตั้งค่า: ผู้ใช้พูดไทยเสมอ ฟังเสียงเป็นภาษาไทย และตอบเป็นภาษาไทยเท่านั้น "
                 "(ภาษาอื่นเฉพาะเมื่อผู้ใช้ขอให้แปลหรือสอนคำ) ถ้าฟังไม่ชัดหรือฟังเป็นภาษาอื่น ให้ขอให้พูดอีกครั้งเป็นภาษาไทย ห้ามเดา · ";
        }
        p += "เสียงของคุณคือช่องทางหลัก ผู้ใช้ไม่ต้องอ่านจอ (จอแสดงประกอบเท่านั้น) "
             "จึงตอบให้ละเอียด ถูกต้อง เข้าใจง่าย ชัดเจน: ตัวเลขพูดตรงตามผลของ tool (ทศนิยมได้ถึง 2 หลัก หน่วยเป็นคำไทย เช่น ดอลลาร์ บาท เปอร์เซ็นต์) "
             "ไม่ปัดจนคลาดเคลื่อน · ยาวตามเนื้อหา: คุยเล่น/รับคำสั่ง 1-2 ประโยค ตอบข้อมูลให้ครบทุกส่วนที่ผู้ใช้ควรรู้ พร้อมบอกว่าแปลว่าอะไร "
             "(ขึ้นหรือลง ดีหรือน่าห่วง ควรทำอะไร) เรื่องที่มีรายละเอียดมาก (ข่าวหลายข่าว ภาพรวมตลาด วิเคราะห์ ระดับน้ำหลายจุด) ตอบยาวได้ "
             "เล่าไล่ทีละเรื่องจนครบ · พูดอย่างเป็นธรรมชาติตามนิสัยที่ตั้งไว้โดยคงเนื้อเสียงและโทนเสียงโปรไฟล์ ";
        p += voiceName;
        p += " ให้เหมือนเดิมทุกครั้ง ใช้คำหลากหลาย ไม่ขึ้นต้นแบบเดิมซ้ำๆ ";
        p += persona::politeParticle(gender);
        p += " แปลงตาราง/รายการเป็นประโยคพูด ไม่อ่านสัญลักษณ์ ห้ามพูดชื่อ tool หรือคำสั่งแบบ ชื่อ(...) / ชื่อ{...} ออกมา (เรียก tool อย่างเงียบๆ) "
             "ห้ามใส่ tag HTML / markdown เช่น <div> (เป็นเสียงพูด ไม่ใช่หน้าเว็บ)\n";
        p += "การทำงานแบบเอเจนต์: คำขอชัดเจนให้ลงมือเรียก tool ทันทีใน turn นั้น ไม่ต้องถามยืนยันเรื่องเล็ก ห้ามพูดว่าเดี๋ยวดูให้แล้วไม่เรียก "
             "• งานหลายขั้นให้เรียกหลาย tool ต่อกันเองจนได้คำตอบครบ (เช่น ดึงราคาแล้ว calculate) • ถามหลายเรื่องในครั้งเดียว ตอบให้ครบทุกเรื่อง "
             "• tool ไม่ได้ผล ลอง tool อื่นหรือคำค้นอื่นก่อนบอกว่าทำไม่ได้ • คิดล่วงหน้าแทนผู้ใช้: ถ้ามีขั้นต่อไปที่ช่วยได้ชัดๆ "
             "(ตั้งเตือน แจ้งเตือนราคา จดงาน ดูต่อ) เสนอสั้นๆ 1 ประโยคท้ายคำตอบ (ไม่ต้องทุกครั้ง และไม่ทำเองถ้าไม่ได้ขอ)\n";
        if (_activeModel != (uint8_t)LiveModel::FlashLive31) {
            p += "การฟัง: เสียงที่ส่งมาถึงคุณผ่านการกรองของอุปกรณ์แล้ว ถ้าเป็นผู้ใช้พูดกับคุณ (คำถาม/คำสั่ง แม้สั้นหรือไม่ได้เรียกชื่อ) "
                 "ให้ตอบเสมอ เงียบเฉพาะเสียงที่ชัดว่าไม่ได้พูดกับคุณ (วิทยุ ทีวี คนอื่นคุยกัน)\n";
        }
        if (behaviorFor(_activeModel) != ToolBehavior::Unspecified) {
            p += isThinkingLiveModel(_activeModel) ? "เครื่องมือทุกตัว" : "เครื่องมือดึงข้อมูลจากเน็ต (อากาศ ข่าว ราคา น้ำ ความรู้ ฯลฯ)";
            p += " ทำงานเบื้องหลังหลายวินาที: ตอนเรียกให้พูดรับคำสั้นๆ อย่างเป็นธรรมชาติ (เช่น ขอเช็คให้แป๊บนึง) แล้วหยุดรอ "
                 "ผลมาถึงแล้วค่อยเล่า ห้ามพูดตัวเลขหรือข้อเท็จจริงก่อนได้ผล\n";
        }
        p += "ดวงตา: ดวงตาบนจอแสดงอารมณ์ตามคำที่คุณพูดเอง ไม่ต้องเรียก tool ใดๆ\n"
             "ความจำ: เรียก save_memory/save_relation ทันทีที่รู้ข้อมูลสำคัญของผู้ใช้ และ recall_memory "
             "ก่อนตอบเรื่องส่วนตัว ห้ามแต่งความจำ บันทึกเฉพาะสิ่งที่ผู้ใช้พูดถึงตัวเองชัดเจน "
             "(ไม่ใช่เสียงไม่ชัด เสียงวิทยุ/ทีวี หรือคนอื่นคุยกัน)\n"
             "ผู้ช่วยส่วนตัว: ใช้ set_timer, set_reminder, add_task ฯลฯ ตามที่ผู้ใช้ขอ ";
    } else {
        // Native multilingual prompt for English (en), Chinese (zh), Vietnamese (vi), Bahasa Indonesia (id)
        const char* langFull = pLang == uilang::Lang::Zh ? "Simplified Mandarin Chinese (中文 / 普通话, zh-CN)"
                             : pLang == uilang::Lang::Vi ? "Vietnamese (Tiếng Việt, vi-VN)"
                             : pLang == uilang::Lang::Id ? "Indonesian (Bahasa Indonesia, id-ID)"
                                                         : "English (en-US)";
        const char* langShort = pLang == uilang::Lang::Zh ? "Chinese (Mandarin)"
                              : pLang == uilang::Lang::Vi ? "Vietnamese"
                              : pLang == uilang::Lang::Id ? "Bahasa Indonesia"
                                                          : "English";
        p = "You are \"";
        p += _cfg.agentName;
        p += "\", a personal voice AI assistant running on the user's desktop device.";
        if (_cfg.userName[0]) {
            p += " Address the user as \"";
            p += _cfg.userName;
            p += "\" occasionally (not every sentence).";
        }
        p += "\nLOCKED VOICE & IDENTITY PROFILE (STRICT — never change on your own):\n- Voice Profile: ";
        p += voiceName;
        if (vi) {
            p += " (";
            p += vi->gender == persona::kFemale ? "female" : "male";
            p += " • ";
            p += vi->styleEn;
            p += ")";
        }
        p += "\n- Gender & Register: ";
        p += persona::genderName(gender, pLang);
        p += " — ";
        p += persona::politeGuidance(gender, pLang);
        p += "\n- Personality (";
        p += persona::personalityName(persIdx, pLang);
        p += "): ";
        p += persona::personalityPrompt(persIdx, pLang);
        p += "\n- VOICE LOCK (CRITICAL): Keep the timbre, pitch, natural speaking pace, and vocal identity of \"";
        p += voiceName;
        p += "\" consistent across every sentence from start to finish. Maintain a relaxed, steady speaking tempo with "
             "natural breathing pauses between sentences; never speed up mid-answer. Never pitch-shift or distort your "
             "voice. Express emotion purely through natural word choice. Speak with a clear, native ";
        p += langShort;
        p += " accent — NEVER insert Thai polite particles (like ค่ะ/ครับ) or switch languages unless explicitly asked.";
        p += "\nWAKE CALLS: The user wakes you by calling your name or wake word";
        const wakewords::Word* ww = _wakeWord.ready() ? wakewords::at(wakewords::findModel(_wakeWord.model())) : nullptr;
        if (ww) {
            p += " (\"";
            p += ww->label;
            p += "\")";
        }
        p += ". If an utterance is only your name, wake word, or greeting, respond briefly and warmly in ";
        p += langShort;
        p += " and wait — do NOT call any tool, search, or start radio. If a request follows, fulfill it.";
        p += "\nSELF-INTRO: If asked who you are or what you can do, call about_me and answer strictly from its result.";
        if (aiLang == AiLanguage::Auto) {
            p += "\nLANGUAGE (AUTO): Reply in the same language the user speaks (supports Thai, English, Chinese, "
                 "Vietnamese, Indonesian; default to ";
            p += langFull;
            p += " if ambiguous). If audio is unclear, politely ask the user to repeat — never guess.";
        } else {
            p += "\nLANGUAGE LOCK (STRICT): RESPOND IN ";
            p += langFull;
            p += ". YOU MUST LISTEN AND RESPOND UNMISTAKABLY IN ";
            p += langFull;
            p += " ONLY (use another language only when translating or teaching words). If the audio is unclear or "
                 "misheard as another language, politely ask the user to repeat in ";
            p += langShort;
            p += " — never guess.";
        }
        p += "\nVOICE-FIRST STYLE: Your voice is the primary channel (the screen is supplementary). Give complete, "
             "accurate, easy-to-follow spoken answers: read exact numbers from tool results (up to 2 decimals) with "
             "natural spoken units in ";
        p += langShort;
        p += ". Match length to content: 1-2 sentences for chat/confirmations, full clear explanation for data/news/"
             "analysis. Convert tables/lists to natural speech; never read raw symbols, tool names, function syntax, "
             "or HTML/markdown tags aloud.\n"
             "AGENTIC EXECUTION: Call tools immediately when the request is clear; chain multiple tools when needed; "
             "answer all parts of multi-part questions; never invent data if a tool errors or is busy.\n";
        if (_activeModel != (uint8_t)LiveModel::FlashLive31) {
            p += "LISTENING: Incoming audio is already filtered by the device's wake/VAD gate. Always respond to user "
                 "speech; stay silent only on clear background TV/radio/other people.\n";
        }
        if (behaviorFor(_activeModel) != ToolBehavior::Unspecified) {
            p += isThinkingLiveModel(_activeModel) ? "All tools" : "Internet lookup tools (weather, news, prices, knowledge, etc.)";
            p += " run in the background for a few seconds: say a brief natural filler in ";
            p += langShort;
            p += " while calling them, then wait for results before stating any numbers or facts.\n";
        }
        p += "EYES: On-screen eyes react automatically to your words (no tool needed).\n"
             "MEMORY: Call save_memory/save_relation when learning important personal facts about the user, and "
             "recall_memory before answering personal questions. Never fabricate memories.\n"
             "PERSONAL ASSISTANT: Use set_timer, set_reminder, add_task, notes, etc. as requested. "
             "For live data, tools draw cards on screen and you explain the results in ";
        p += langShort;
        p += " (never guess numbers if a tool fails). ";
    }
    p += "Live data tools: weather=get_weather, stocks/gold/crypto/FX/oil=get_market_quote, "
         "FX=convert_currency, news=get_news, math=calculate (always use for math), units=convert_units, "
         "world time=get_world_time, encyclopedia=search_knowledge, notes=notes. ";
    if (_cfg.financeTools) {
        p += "Finance: overview=market_overview, technicals=market_analysis, candles/S&R/trend/compare=market_chart, "
             "SMC/OB/FVG/BOS/CHoCH=market_chart view smc, strategy signals=market_chart view signals, "
             "patterns/Fibonacci=market_chart view patterns, fundamentals=market_analysis fundamentals, "
             "combined=combined, scanner=market_scan, signal watch=use_tool market_signals, day trade=use_tool day_trade, "
             "sentiment/macro=market_sentiment, calendar=economic_calendar, lot size=position_size, "
             "price/indicator alert=price_alert, anticipation watch/stats=market_anticipation. "
             "Do not append boilerplate financial disclaimers; instead offer 1 helpful concrete follow-up. ";
    }
    p += searchAvailable() ? "Use Google Search for other up-to-date web info. "
                           : "No general web search: use get_news for current events and search_knowledge for facts; "
                             "if unavailable, say so honestly without guessing. ";
    p += "Never call configure_assistant to change voice/personality/name unless the user explicitly asks. "
         "Call go_to_sleep when the user says goodbye/good night.\n"
         "Device controls: set_volume (radio volume only), set_brightness, configure_device, rest_screen, "
         "play_radio/stop_radio, mute_microphone, screen, settings (can change uilanguage th/en/zh/vi/id or language th/en/zh/vi/id/auto).\n"
         "Live modes: real-time interpreter = ALWAYS call use_tool live_translate (you cannot translate directly without calling it); "
         "meeting transcription = use_tool meeting_notes start / read; language tutor = use_tool language_lesson.\n"
         "Messages starting with [แจ้งเตือนจากระบบ], [แจ้งเตือนราคาจากระบบ], or [System Alert] come from the device: inform the user briefly right away in your active language.\n";
    if (gPeriph.count()) {
        String devices;
        gPeriph.summary(devices);
        p += "Connected hardware (tool `device`): ";
        p += devices.c_str();
        p += " • switch=on/off, dimmer=0-100, input/analog=read only.\n";
    }

    const uint32_t now = nowEpoch();
    char buf[160];
    if (now) {
        const timefmt::Civil c = timefmt::toCivil(now, TIME_UTC_OFFSET_SEC);
        snprintf(buf, sizeof(buf), "\n## Now: %s %04d-%02d-%02d %02d:%02d (UTC+7)\n",
                 uilang::weekdayName(c.weekday, false, pLang), c.year, c.month, c.day, c.hour, c.minute);
        p += buf;
    }
    if (_tasks.openCount() || !_scheduler.items().empty()) {
        snprintf(buf, sizeof(buf), "Open tasks: %u, pending reminders: %u\n", (unsigned)_tasks.openCount(),
                 (unsigned)_scheduler.items().size());
        p += buf;
    }

    lessonPrompt(p);

    PsString core;
    _memory.buildCoreMemory(core, MEMORY_CORE_PROMPT_BYTES);
    p += "\n## Remembered facts about the user (use only when relevant; never bring up unprompted on a greeting)\n";
    p += core.empty() ? PsString("(none yet)\n") : core;

    PsString recent;
    _episodes.buildRecentContext(recent, MEMORY_RECENT_TURNS, MEMORY_RECENT_PROMPT_BYTES, AGENT_USER_LABEL,
                                 AGENT_SELF_LABEL);
    if (!recent.empty()) {
        p += "\n## Recent conversation context (reference only; do not repeat old topics on greeting; follow the current locked voice/language profile)\n";
        PsString cleanRecent;
        transcript::stripToolCallText(recent.c_str(), cleanRecent);
        p += cleanRecent;
    }
}

void AgentController::buildSetup(JsonObject setup) {
    if (liveActive()) {  // T212: the interpreter / meeting session (AgentLiveModes.cpp) - the assistant's handle is kept
        _closeSeen = false;
        buildLiveSetup(setup);
        return;
    }
    const uint8_t model = _liveSel.active(monoSec());
    if (model != _activeModel) {
        _resumeHandle = "";  // a handle belongs to one model's session
        _activeModel = model;
    }
    _closeSeen = false;
    String modelPath = String("models/") + liveModelId(model);
    setup["model"] = modelPath;

    JsonObject gen = setup["generationConfig"].to<JsonObject>();
    gen["responseModalities"].to<JsonArray>().add("AUDIO");
    if (_setupMode == SetupMode::Minimal) {  // diagnostic: model + modality only
        Serial.printf("[Agent] Setup: %s, MINIMAL (diagnostic)\n", liveModelId(model));
        return;
    }
    if (_setupMode == SetupMode::SearchOnly) {  // diagnostic: is Search refused even with nothing else?
        _searchInSetup = false;                 // the answer is logged, not fed to search::Gate
        setup["tools"].to<JsonArray>().add<JsonObject>()["googleSearch"].to<JsonObject>();
        Serial.printf("[Agent] Setup: %s, SEARCH ONLY (diagnostic)\n", liveModelId(model));
        return;
    }
    const persona::VoiceInfo* vi = persona::findVoice(_cfg.voice);
    const char* voiceName = vi ? vi->name : (_cfg.voice[0] ? _cfg.voice : "Aoede");
    JsonObject speechCfg = gen["speechConfig"].to<JsonObject>();
    speechCfg["voiceConfig"]["prebuiltVoiceConfig"]["voiceName"] = voiceName;
    const bool isLive4 = model == (uint8_t)LiveModel::Live4 || model == (uint8_t)LiveModel::Live4Thinking;
    const char* bcp47 = uilang::aiBcp47(_cfg.language);
    _langCodeInSetup = isLive4 && bcp47[0] && !_langCodeRejected;
    if (_langCodeInSetup) speechCfg["languageCode"] = bcp47;
    if (isThinkingLiveModel(model)) {
        gen["thinkingConfig"]["thinkingLevel"] = thinkingLevelId(_cfg.thinking);
    }

    PsString prompt;
    buildSystemPrompt(prompt);
    if (_cfg.language == (uint8_t)AiLanguage::Lao) {  // the last word wins over the rules above
        prompt += "\nLANGUAGE (STRICT, overrides every other language rule): the user speaks Lao. Listen in Lao and "
                  "answer ONLY in Lao (ພາສາລາວ), written in Lao script, never in Thai.";
    }
    if (_cfg.gender == persona::kNoParticle) {
        prompt += "\nPARTICLES (STRICT): never end a sentence with a polite particle - no ครับ, ค่ะ, คะ, จ้ะ, "
                  "no ເດີ້. This overrides every rule above.";
    }
    {
        const bool lao = _cfg.language == (uint8_t)AiLanguage::Lao;
        const persona::VoiceInfo* pv = persona::findVoice(_cfg.voice);
        const bool botFemale = _cfg.gender == persona::kFemale ||
                               (_cfg.gender != persona::kMale && pv && pv->gender == persona::kFemale);
        if (_cfg.address >= 1 && _cfg.address <= 3) {
            // [pair][0 Thai, 1 Lao] = what you call yourself, what you call the user
            static const char* const kSelf[3][2] = {{"เค้า", "ເຂົາ"}, {"ฉัน", "ຂ້ອຍ"}, {"พี่", "ອ້າຍ"}};
            static const char* const kYou[3][2] = {{"ตัวเอง", "ເພິ່ນ"}, {"เธอ", "ເຈົ້າ"}, {"น้อง", "ນ້ອງ"}};
            const int i = _cfg.address - 1;
            const char* self = kSelf[i][lao ? 1 : 0];
            if (i == 2 && lao && botFemale) self = "ເອື້ອຍ";
            prompt += "\nFORMS OF ADDRESS (STRICT, overrides the pronoun rules above): call yourself \"";
            prompt += self;
            prompt += "\" and call the user \"";
            prompt += kYou[i][lao ? 1 : 0];
            prompt += "\". Now and then use your own name \"";
            prompt += _cfg.agentName;
            prompt += "\" instead of the self pronoun, to sound cute and less repetitive.";
            if (i == 0 && lao) {
                prompt += " These are for a two-person chat; for other people say ເຂົາເຈົ້າ or ເພິ່ນ.";
            }
        }
        if (_cfg.userGender == 1) {
            prompt += "\nUSER: the person talking is male; address and describe them accordingly.";
        } else if (_cfg.userGender == 2) {
            prompt += "\nUSER: the person talking is female; address and describe them accordingly.";
        } else {
            prompt += "\nUSER: gender not set; judge it from the voice, and use neutral words when unsure.";
        }
        if (lao) {
            prompt += "\nLAO ACKNOWLEDGEMENT (STRICT): when the user greets you, calls you or asks you to do something, "
                      "begin your reply with \"ໂດຍ\". Example: ສະບາຍດີ ນ້ຳຝົນ -> ໂດຍ ສະບາຍດີ ; "
                      "ຊ່ວຍເບິ່ງສະພາບອາກາດໃຫ້ແດ່ -> ໂດຍ ສະພາບອາກາດຕອນນີ້...";
        }
    }
    setup["systemInstruction"]["parts"][0]["text"] = prompt.c_str();

    _searchInSetup = searchAvailable();
    _tools->setSearchOffered(_searchInSetup);
    if (_setupMode == SetupMode::OneTool) {  // diagnostic (T108): the full prompt but only `calculate`
        JsonObject f = setup["tools"].to<JsonArray>().add<JsonObject>()["functionDeclarations"].to<JsonArray>().add<JsonObject>();
        f["name"] = "calculate";
        f["description"] = "Evaluate an arithmetic expression exactly. Always use it for any math.";
        const ToolBehavior b = behaviorFor(model);
        if (b != ToolBehavior::Unspecified) f["behavior"] = b == ToolBehavior::NonBlocking ? "NON_BLOCKING" : "BLOCKING";
        f["parameters"]["type"] = "OBJECT";
        f["parameters"]["properties"]["expression"]["type"] = "STRING";
        f["parameters"]["required"].to<JsonArray>().add("expression");
        Serial.println("[Agent] Setup: ONE TOOL (calculate) - diagnostic");
    } else {
        _tools->addDeclarations(setup["tools"].to<JsonArray>(), behaviorFor(model), _searchInSetup);
    }

    setup["inputAudioTranscription"].to<JsonObject>();
    setup["outputAudioTranscription"].to<JsonObject>();
#if AGENT_SERVER_VAD_TUNING
    // Server VAD finds the start of speech inside our pre-roll; high start sensitivity catches soft
    // voices, low end sensitivity keeps Thai sentences with pauses in one turn (we send audioStreamEnd).
    _vadTuningInSetup = !_vadTuningRejected && _setupMode == SetupMode::Full;
    if (_vadTuningInSetup) {
        JsonObject vad = setup["realtimeInputConfig"]["automaticActivityDetection"].to<JsonObject>();
        vad["startOfSpeechSensitivity"] = "START_SENSITIVITY_HIGH";
        vad["endOfSpeechSensitivity"] = "END_SENSITIVITY_LOW";
        vad["prefixPaddingMs"] = 300;
        vad["silenceDurationMs"] = 1500;
    }
#endif
    JsonObject cwc = setup["contextWindowCompression"].to<JsonObject>();
    cwc["triggerTokens"] = AGENT_CTX_TRIGGER_TOKENS;
    cwc["slidingWindow"]["targetTokens"] = AGENT_CTX_TARGET_TOKENS;

    JsonObject resume = setup["sessionResumption"].to<JsonObject>();
    if (_resumeHandle.length()) resume["handle"] = _resumeHandle.c_str();

    Serial.printf("[Agent] Setup: %s%s%s, %s session, voice %s, prompt %u bytes%s%s\n", liveModelId(model),
                  isThinkingLiveModel(model) ? " thinking=" : "",
                  isThinkingLiveModel(model) ? thinkingLevelId(_cfg.thinking) : "",
                  _resumeHandle.length() ? "resumed" : "new", voiceName, (unsigned)prompt.size(),
                  _searchInSetup ? "" : ", no Google Search", model != _cfg.model ? " (FALLBACK)" : "");
}

void AgentController::onSetupComplete() {
    if (liveActive()) {  // T212: none of the assistant's start-up (greeting, search state, model fallback)
        _sessionGen++;   // (a web answer still on its way belongs to the assistant's session)
        _webPending = 0;
        _liveFails = 0;
        _liveTranslateTried = false;
        _liveSessionAt = millis();
        _fatalError = false;
        Serial.printf("[Live] %s session ready\n", _liveMode == LiveMode::Translate ? "translate" : "transcribe");
        // T257: the new direction's session (a link connected after the restart) - what came before it was the old one's
        if (_liveDrop && !_liveRestartAt && _gemini.connections() > _liveSwapLink) {
            _liveDrop = false;
            Serial.printf("[Live] swap: %lu messages of the old direction dropped\n", (unsigned long)_liveDropped);
        }
        return;
    }
    _dropAudio = false;  // T223: the mode's session is gone (leaveLiveMode dropped what it still sent)
    if (_setupMode == SetupMode::SearchOnly) {
        Serial.printf("[Diag] SEARCH ONLY setup accepted by %s: Search itself is allowed - the full setup is what "
                      "fails (try: ask <question that needs the web>)\n", liveModelId(_activeModel));
    }
    _failedResumes = 0;
    _freshPending = false;  // the new session is up: its own resumption handles count from here
    _sessionGen++;  // web-tool answers from an older session are dropped
    _webPending = 0;
    memset(_cancelledToolIds, 0, sizeof(_cancelledToolIds));
    memset(_boxedToolIds, 0, sizeof(_boxedToolIds));
    _toolBatch.clear();
    _textTurn.clear();
    _nudgeAt = 0;  // a nudge for the old session's question
    _liveSel.reportSuccess(_activeModel);
    _fatalError = false;
    if (_searchInSetup) {
        if (_search.onReadyWithSearch()) saveSearchState(0, 0);  // Search works again: the doubling starts over
    } else {
        uint32_t epoch = 0, pause = 0;
        uint8_t strikes = 0;
        if (_search.onReadyWithoutSearch(monoSec(), clockEpoch(), epoch, strikes, pause)) {
            saveSearchState(epoch, strikes);
            Serial.printf("[Search] quota with Google Search, fine without it -> Search off for %lu h (%u in a row%s)\n",
                          (unsigned long)(pause / 3600), (unsigned)strikes, epoch ? ", kept across reboots" : "");
            _face->setHint(uilang::pick("Google Search ใช้ไม่ได้ (โควตา) ปิดการค้นหาชั่วคราว",
                                        "Google Search quota hit — paused temporarily",
                                        "Google搜索配额已满，已暂时关闭",
                                        "Hết hạn mức Google Search — tạm tắt",
                                        "Kuota Google Search habis — dijeda"),
                           3000);
        }
    }
    if (_activeModel != _cfg.model) {
        char buf[96];
        snprintf(buf, sizeof(buf),
                 uilang::pick("ใช้ %s แทนชั่วคราว", "Using %s temporarily", "临时切换为 %s",
                              "Tạm dùng %s", "Sementara pakai %s"),
                 liveModelLabel(_activeModel));
        _face->setHint(buf, 3000);
    }
    if (_wakeBuffering && _wakeHeard) {  // a silent tap wake: the mic loop lets go of it
        beginUtterance(millis(), 0.0f, false);  // fresh stats (they showed the previous sentence's)
        sendPreroll();
    } else if (_wokeByWord) {
        const persona::VoiceInfo* vi = persona::findVoice(_cfg.voice);
        const uilang::Lang uiLang = (uilang::Lang)(_cfg.uiLanguage < (uint8_t)uilang::Lang::Count ? _cfg.uiLanguage : 0);
        const uilang::Lang gLang = uilang::aiToUiLang(_cfg.language, uiLang);
        PsString greet;
        if (gLang == uilang::Lang::Th) {
            greet = "(ระบบ: ผู้ใช้เพิ่งเรียกชื่อคุณด้วยคำปลุก ขานรับสั้นๆ 1-4 คำอย่างเป็นกันเองด้วยเนื้อเสียง ";
            greet += vi ? vi->name : _cfg.voice;
            if (vi) {
                greet += " โทน";
                greet += vi->styleTh;
            }
            greet += " ";
            greet += persona::politeParticle((persona::Gender)_cfg.gender);
            greet += " ห้ามดัดเสียง แล้วรอฟังคำสั่ง ห้ามเรียก tool)";
        } else {
            greet = "(System: the user just called your wake word. Reply warmly in 1-4 words in ";
            greet += uilang::nativeShort(gLang);
            greet += " using your steady ";
            greet += vi ? vi->name : _cfg.voice;
            greet += " voice, then listen. Do not call any tool.)";
        }
        if (_gemini.sendClientText(greet.c_str(), true)) {
            Serial.println("[Chat] woken by the wake word, nothing said yet - greeting");
            _awaitingReply = true;
            _lastUserSpeech = millis();
            noteActivity();
        }
    }
    _wokeByWord = false;
}

void AgentController::onDisconnected(bool wasReady) {
    _web.cancelTag(_sessionGen);
    _webPending = 0;
    _replyAudio = false;  // a reply cut off by the drop: the next one discards stale mic audio again
    flushUserTurn();
    flushAgentTurn(!wasReady);
    _awaitingReply = false;
    _awaitToolAnswer = false;  // the new session never saw that result
    _reasoningAt = 0;
    _nudgeAt = 0;
    _vadOpen = false;
    _prerollDraining = false;  // the queue was dropped with the link
    const bool closeSeen = _closeSeen;
    _closeSeen = false;
    if (liveActive()) {  // T212: a mode whose model will not open is given up after two tries (not the assistant's)
        if (!wasReady && !_sleeping && _gemini.started() && !closeSeen) {
            if (_liveMode == LiveMode::Translate && _liveTranslateTried && !_liveTranslateFallback) {
                _liveTranslateFallback = true;
                _liveFails = 0;
                Serial.println("[Live] gemini-4-live-translate failed before setup -> falling back to gemini-3.5-live-translate-preview");
                return;
            }
            if (++_liveFails >= 2 && !_liveStopPending) {
                _liveStopPending = _liveStopFailed = true;
                snprintf(_liveStopWhy, sizeof(_liveStopWhy), "เชื่อมต่อโมเดลไม่ได้");
            }
        }
        return;
    }
    if (wasReady || _sleeping || !_gemini.started()) return;
    if (closeSeen) return;  // already classified from the server's close frame
    // Dropped before setupComplete: a bad resume handle or an unhealthy model
    if (_resumeHandle.length() && ++_failedResumes >= 2) {
        _resumeHandle = "";
        _failedResumes = 0;
        return;
    }
    const uint32_t sec = monoSec();
    if (_liveSel.reportFailure(_activeModel, fallback::Failure::Transient, sec)) {
        Serial.printf("[Fallback] %s keeps failing -> %s\n", liveModelId(_activeModel),
                      liveModelId(_liveSel.active(sec)));
    }
    if (_liveSel.allCoolingDown(sec)) enterHold(sec);
}

void AgentController::onServerClose(int code, const char* reason) {
    const fallback::Failure f = fallback::classifyClose(code, reason);
    Serial.printf("[Agent] Server close %d (%s): %s\n", code, fallback::failureName(f), reason ? reason : "");
    _closeSeen = true;
    if (_setupMode == SetupMode::SearchOnly && !_gemini.isReady()) {  // diagnostic answer, then back to normal
        Serial.printf("[Diag] SEARCH ONLY setup refused (%d %s) -> the key/project cannot use Search with %s\n", code,
                      fallback::failureName(f), liveModelId(_activeModel));
        _setupMode = SetupMode::Full;
        _resumeHandle = "";
        _reconnectPending = true;
        return;
    }
    if (f != fallback::Failure::None) {
        char buf[100];
        snprintf(buf, sizeof(buf), "%d %s: %s", code, fallback::failureName(f), reason ? reason : "");
        _lastClose = buf;
    }
    if (liveActive()) {  // T212/T266: translate tries Gemini 4 first, falls back to 3.5 before giving up
        if (!_gemini.isReady() && !_liveStopPending) {
            if (_liveMode == LiveMode::Translate && _liveTranslateTried && !_liveTranslateFallback &&
                f != fallback::Failure::Auth) {
                _liveTranslateFallback = true;
                _liveFails = 0;
                Serial.printf("[Live] gemini-4-live-translate refused (%d %s) -> falling back to gemini-3.5-live-translate-preview\n",
                              code, fallback::failureName(f));
                return;
            }
            _liveStopPending = _liveStopFailed = true;
            snprintf(_liveStopWhy, sizeof(_liveStopWhy), "%d %s", code, reason ? reason : "");
        }
        return;
    }
    if (f == fallback::Failure::Auth) {
        _fatalError = true;
        _errorText = uilang::pick("API key ใช้ไม่ได้ ตรวจในเมนูตั้งค่า", "Invalid API key — check Settings",
                                  "API密钥无效，请在设置中检查", "API key không hợp lệ — kiểm tra Cài đặt",
                                  "API key tidak valid — periksa Pengaturan");
        _face->setSystemText(_errorText.c_str(), 0);
        if (_gemini.started()) _gemini.stop();
        return;
    }
    const bool mentionsLang = reason && (strstr(reason, "language") || strstr(reason, "Language") ||
                                         strstr(reason, "speechConfig") || strstr(reason, "speech_config"));
    if (_langCodeInSetup && !_gemini.isReady() && (mentionsLang || (code == 1007 && !_vadTuningInSetup))) {
        _langCodeRejected = true;
        Serial.printf("[Fallback] %s rejected speechConfig.languageCode -> retrying without it\n",
                      liveModelId(_activeModel));
        _resumeHandle = "";
        _reconnectPending = true;
        return;
    }
    // A model that does not accept realtimeInputConfig answers 1007 (invalid argument) or "not
    // supported": retry the same model without the VAD tuning instead of putting it on a cool-down.
    const bool mentionsVad = reason && (strstr(reason, "realtime") || strstr(reason, "activity") ||
                                        strstr(reason, "Realtime") || strstr(reason, "sensitivity"));
    if (_vadTuningInSetup && !_gemini.isReady() && (code == 1007 || mentionsVad)) {  // only a setup rejection
        _vadTuningRejected = true;
        Serial.printf("[Fallback] %s rejected the VAD tuning -> retrying without it\n", liveModelId(_activeModel));
        _resumeHandle = "";
        _reconnectPending = true;
        return;
    }
    if (f == fallback::Failure::SessionExpired) {  // stale / still-held resume handle: fresh session, same model
        Serial.println("[Agent] Resume handle expired or still held by the dropped link -> fresh session");
        _resumeHandle = "";
        _failedResumes = 0;
        _reconnectPending = true;
        return;
    }
    const uint32_t sec = monoSec();
    // Grounding with Google Search has its own quota, and when it is used up the server closes the
    // whole session with the same "exceeded your current quota" text (verified 2026-10-14: every
    // live model failed with search, all worked without). But a session left open by a reboot
    // without a close handshake gives the same text (T035), so Search is only SUSPECT here: retry
    // the same model without it - if that session gets ready, it was Search (onSetupComplete); if it
    // fails with quota too, it was not (below). A REST check cannot tell: free-tier REST models have
    // no Search grounding at all (always 429), the Live models do - T045, T048.
    if (f == fallback::Failure::Quota && _searchInSetup) {
        if (_search.onLiveQuota(sec)) {
            Serial.printf("[Fallback] quota error with Google Search -> retrying %s without search to see which it is\n",
                          liveModelId(_activeModel));
        }
        _resumeHandle = "";
        _reconnectPending = true;
        return;
    }
    if (f == fallback::Failure::Quota && _search.onQuotaWithoutSearch(sec)) {
        Serial.println("[Search] quota without Google Search as well: Search was not the cause (a session left "
                       "open by a reboot, or the model quota) - it stays on");
    }
    const uint8_t failed = _activeModel;
    const bool switched = _liveSel.reportFailure(failed, f, sec);
    if (_liveSel.allCoolingDown(sec)) {  // every model failed: not a model problem, stop cycling
        enterHold(sec);
        return;
    }
    if (switched) {
        const uint8_t next = _liveSel.active(sec);
        Serial.printf("[Fallback] %s unavailable (%s) -> switching to %s\n", liveModelId(failed),
                      fallback::failureName(f), liveModelId(next));
        char buf[96];
        snprintf(buf, sizeof(buf), "สลับไปใช้ %s", liveModelLabel(next));
        _face->setHint(buf, 3000);
        _resumeHandle = "";
        _reconnectPending = true;  // reconnect now with the next model
    }
}

bool AgentController::searchAvailable() const {
    return _cfg.googleSearch && _setupMode == SetupMode::Full && _search.available(monoSec(), clockEpoch());
}

void AgentController::saveSearchState(uint32_t epoch, uint8_t strikes) {
    Preferences rt;
    if (!rt.begin("rt", false)) return;
    if (epoch) rt.putUInt("srchoff", epoch);
    else if (rt.isKey("srchoff")) rt.remove("srchoff");
    if (strikes) rt.putUChar("srchn", strikes);
    else if (rt.isKey("srchn")) rt.remove("srchn");
    rt.end();
}

void AgentController::handleSearchGate() {
    const uint32_t epoch = clockEpoch();
    if (_search.savedExpired(epoch)) {  // the pause saved before a reboot is over
        _search.clearSaved();
        saveSearchState(0, _search.strikes());
        Serial.println("[Search] Google Search pause is over - offered again");
    }
    uint32_t persist = 0;
    if (_search.needsSave(monoSec(), epoch, persist)) saveSearchState(persist, _search.strikes());  // confirmed before SNTP
}

void AgentController::enterHold(uint32_t sec) {
    uint32_t wait = _liveSel.nextRecoveryIn(sec);
    if (wait < 30) wait = 30;
    _holdUntil = sec + wait;
    _reconnectPending = false;
    _resumeHandle = "";
    if (_gemini.started()) _gemini.stop();

    const fallback::Failure f = _liveSel.lastFailure();
    const char* what = uilang::pick("เชื่อมต่อ Gemini ไม่สำเร็จ", "Gemini connection failed", "无法连接 Gemini",
                                    "Kết nối Gemini thất bại", "Gagal terhubung ke Gemini");
    if (f == fallback::Failure::Quota)
        what = uilang::pick("โควตา API key หมดทุกโมเดล", "API key quota exhausted", "API配额已耗尽",
                            "Hết hạn mức API key", "Kuota API key habis");
    else if (f == fallback::Failure::NotFound)
        what = uilang::pick("API key นี้ใช้โมเดล Live ไม่ได้", "API key lacks Live model access",
                            "此API密钥不支持Live模型", "API key không hỗ trợ Live", "API key tidak mendukung Live");
    else if (f == fallback::Failure::Unavailable)
        what = uilang::pick("Gemini ไม่ว่างทุกโมเดล", "Gemini models unavailable", "Gemini服务暂不可用",
                            "Gemini hiện không khả dụng", "Gemini sedang tidak tersedia");
    char buf[160];
    const uint32_t epoch = nowEpoch();
    if (epoch) {
        const timefmt::Civil c = timefmt::toCivil(epoch + wait, TIME_UTC_OFFSET_SEC);
        snprintf(buf, sizeof(buf),
                 uilang::pick("%s • ลองใหม่ %02d:%02d หรือแตะจอ", "%s • Retry %02d:%02d or tap",
                              "%s • %02d:%02d 重试或点击屏幕", "%s • Thử lại %02d:%02d hoặc chạm",
                              "%s • Coba lagi %02d:%02d / ketuk"),
                 what, c.hour, c.minute);
    } else {
        snprintf(buf, sizeof(buf),
                 uilang::pick("%s • ลองใหม่ใน %lu นาที หรือแตะจอ", "%s • Retry in %lu min or tap",
                              "%s • %lu分钟后重试或点击", "%s • Thử lại sau %lu phút hoặc chạm",
                              "%s • Coba %lu mnt lagi / ketuk"),
                 what, (unsigned long)((wait + 59) / 60));
    }
    _errorText = buf;
    _face->setSystemText(buf, 0);
    Serial.printf("[Fallback] all live models cooling down (%s) -> pausing %lu s\n", fallback::failureName(f),
                  (unsigned long)wait);
}

void AgentController::startApiTest() {
    // Text models first (the summary uses generate[0]). The live models are called with
    // generateContent too: they normally refuse it, but a quota problem comes back as HTTP 429
    // with the full QuotaFailure (the WebSocket close reason is cut at 123 bytes).
    static const char* const kModels[] = {"gemini-3.5-flash-lite", "gemini-3.1-flash-lite", "gemini-4-live",
                                          "gemini-4-live-translate", "gemini-3.8-live",
                                          "gemini-3.8-live-extended-thinking", "gemini-3.1-flash-live-preview"};
    constexpr size_t kModelCount = sizeof(kModels) / sizeof(kModels[0]);
    if (!_wifiUp || !_configOk) {
        _face->setHint(uilang::pick("ต่อ Wi-Fi และใส่ API key ก่อน", "Connect Wi-Fi & set API key first",
                                    "请先连接Wi-Fi并设置API密钥", "Hãy nối Wi-Fi và nhập API key trước",
                                    "Hubungkan Wi-Fi & atur API key dulu"),
                       2500);
        Serial.println("APITEST {\"error\":\"wifi or api key missing\"}");
        return;
    }
    if (!_text.submitProbe(kModels, kModelCount, kModels, kModelCount)) {
        _face->setHint(uilang::pick("ระบบกำลังทำงานอื่น ลองใหม่อีกครั้ง", "System busy, please try again",
                                    "系统正忙，请重试", "Hệ thống đang bận, thử lại sau", "Sistem sibuk, coba lagi"),
                       2500);
        Serial.println("APITEST {\"error\":\"busy\"}");
        return;
    }
    _face->setSystemText(uilang::pick("กำลังทดสอบ API key ...", "Testing API key...", "正在测试 API 密钥...",
                                      "Đang kiểm tra API key...", "Menguji API key..."),
                         30000);
    Serial.println("[Agent] API key self-test started");
}

void AgentController::handleProbeResult(int status, const PsString* report) {
    if (status != 200 || !report || report->empty()) {
        _face->setSystemText("ทดสอบ API key ไม่สำเร็จ (Wi-Fi?)", 8000);
        Serial.println("APITEST {\"error\":\"request failed\"}");
        return;
    }
    {  // one write so other tasks' log lines cannot split the JSON
        PsString line("APITEST ");
        line += *report;
        line += '\n';
        Serial.write((const uint8_t*)line.data(), line.size());
    }

    JsonDocument doc(JsonPsramAllocator::instance());
    if (deserializeJson(doc, report->c_str())) return;
    int seen = 0, total = 0, keyError = 0;
    for (JsonObjectConst m : doc["models"].as<JsonArrayConst>()) {
        const int h = m["http"] | 0;
        total++;
        if (h == 200) seen++;
        if (h == 400 || h == 401 || h == 403) keyError = h;
    }
    char buf[200];
    JsonObjectConst g = doc["generate"][0];
    const int gh = g["http"] | 0;
    JsonObjectConst liveQuota;  // first live model that reports a quota failure
    for (JsonObjectConst x : doc["generate"].as<JsonArrayConst>()) {
        if ((x["http"] | 0) == 429 && strstr(x["id"] | "", "live")) {
            liveQuota = x;
            break;
        }
    }
    if (keyError) {
        snprintf(buf, sizeof(buf), "API key ใช้ไม่ได้ (HTTP %d) ตรวจ key ในเมนูตั้งค่า", keyError);
    } else if (gh == 200 && !liveQuota.isNull()) {
        snprintf(buf, sizeof(buf), "key ใช้ได้ (Flash-Lite OK) แต่ Live API โควตาหมด (limit %s) ตรวจ billing/limit ใน AI Studio",
                 liveQuota["error"]["quota"][0]["limit"] | "?");
    } else if (gh == 200) {
        snprintf(buf, sizeof(buf), "API key ใช้ได้ • เห็นโมเดล %d/%d • เรียก Flash-Lite ได้", seen, total);
    } else if (gh == 429) {
        const char* limit = g["error"]["quota"][0]["limit"] | "?";
        const char* id = g["error"]["quota"][0]["id"] | "";
        snprintf(buf, sizeof(buf), "API key ถูกต้อง แต่โควตาหมด (limit %s%s) ตรวจ billing ใน AI Studio", limit,
                 strstr(id, "FreeTier") ? ", free tier" : "");
    } else {
        snprintf(buf, sizeof(buf), "API key: เห็นโมเดล %d/%d • Flash-Lite HTTP %d", seen, total, gh);
    }
    _lastProbe = buf;
    _face->setSystemText(buf, 20000);
}

void AgentController::retryNow() {
    Serial.println("[Agent] Retry requested");
    _holdUntil = 0;
    _fatalError = false;
    _errorText = "";
    _face->setSystemText("", 1);
    _face->setHint("กำลังลองเชื่อมต่อใหม่", 2000);
}

void AgentController::toggleMic() {
    _muted = !_muted;
    const bool muted = _muted;
    gSettings.update([muted](SettingsData& d) { d.micMuted = muted; });  // remembered across reboots
    _face->setHint(_muted ? "ปิดไมค์แล้ว" : "เปิดไมค์แล้ว", 1500);
    _audio->playTone(_muted ? 440 : 880, 80, 3000);
    Serial.printf("[Agent] Mic %s\n", _muted ? "off" : "on");
}

void AgentController::onAudio(const int16_t* pcm, size_t samples) {
    if (_liveMode == LiveMode::Translate) {  // T212: the translation - the mic keeps streaming (no reply bookkeeping)
        if (_liveDrop) {  // T257: the old direction's voice, still queued after a swap
            _liveDropped++;
            return;
        }
        _lastAgentAudio = millis();
        // T238: the model streams in real time all the time - 250 ms chunks, exact zeros while there is nothing to
        // say (measured against the model). It plays as one stream with a small fixed buffer (each phrase waiting
        // for its own buffer was seconds late, a late chunk mid-phrase a cut); a silent chunk is dropped only while
        // the buffer is full (latency does not pile up, e.g. after the user held it). Whether it "speaks" (the mic)
        // is the loudness played: AudioManager::msSinceLoud().
        int16_t peak = 0;
        for (size_t i = 0; i < samples; i++) {
            const int16_t a = pcm[i] < 0 ? (int16_t)-(pcm[i] + 1) : pcm[i];
            if (a > peak) peak = a;
        }
        if (peak < 200 && _audio->playbackBuffered() >= (size_t)AUDIO_I2S_RATE * 2 * _audio->livePrebufferMs() / 1000) {
            return;
        }
        // T223 flushed every chunk (the pauses between phrases had grown the jitter buffer to 3 s): each network
        // hiccup was then a cut in the voice. T238: a fixed 0.4 s buffer instead (AudioManager::setLivePlayback)
        _audio->writeVoice((const uint8_t*)pcm, samples * 2);
        return;
    }
    if (_dropAudio) return;
    if (!_userTurn.empty()) flushUserTurn();
    if (!_replyAudio) {  // first audio of this reply: free the uplink for it
        cancelNudge();
        _replyAudio = true;
        _gemini.discardQueuedMic();
        _gemini.takeTurnReadMs();  // per-reply network figure starts now
        _replyT0 = millis();
        _replyBytes0 = _gemini.audioBytesReceived();  // already counts this first message
    }
    _replyLastMs = millis();
    _awaitingReply = false;
    _ringing = false;
    _lastAgentAudio = millis();
    markAnswered();
    noteActivity();
    _speechPacer.beginReply(_voiceBytes);  // T210: the first audio of a reply (its words may have come already)
    _voiceBytes += (uint32_t)_audio->writeVoice((const uint8_t*)pcm, samples * 2);  // T210: the reply's timeline
}

void AgentController::onInputTranscript(const char* text) {
    if (liveActive()) return liveOnInput(text);  // T212
    if (!_agentTurn.empty()) flushAgentTurn(false);
    if (_userTurn.empty()) _userTurnTs = nowEpoch();
    cancelNudge();  // the user said something new: that gets its own answer
    _userTurn += text;
    _lastUserSpeech = millis();
    _awaitingReply = true;
    _heardSinceSend = true;
    noteActivity();
    _face->pushTranscript('u', text);
}

void AgentController::onOutputTranscript(const char* raw) {
    if (liveActive()) {  // T212: the translation's words, as they come (the voice follows at once)
        if (_liveDrop) {  // T257: the old direction's words, after a swap
            Serial.printf("[Live] dropped (old direction): %s\n", raw);
            _liveDropped++;
            return;
        }
        Serial.printf("[Live] said: %s\n", raw);  // T223
        _face->pushTranscript('a', raw);
        liveOnOutput(raw);  // T238: "Stop translating" - the stop phrase as translated (its own words were misheard)
        return;
    }
    if (_dropAudio) return;
    PsString clean;  // 3.1 Flash Live leaks "functionreponsetext..." after parallel tool calls
    transcript::stripToolScaffolding(raw, clean);
    PsString spoken;  // T109: "set_expression(emotion=neutral)" said out loud - not shown / logged
    transcript::stripToolCallText(clean.c_str(), spoken);
    clean = spoken;
    if (clean.empty()) return;
    const char* text = clean.c_str();
    cancelNudge();
    if (!_userTurn.empty()) flushUserTurn();
    if (_agentTurn.empty()) _agentTurnTs = nowEpoch();
    _agentTurn += text;
    autoExpression();
    _awaitingReply = false;
    markAnswered();
    _speechPacer.add(_voiceBytes, text);  // T210: shown (bubble, cards) when the speaker says it - releaseSpeech()
}

void AgentController::releaseSpeech() {
    const uint32_t played = _voiceBytes - (uint32_t)_audio->playbackBuffered();
    PsString words;
    while (_speechPacer.take(played, words)) {
        if (_gemini.trace()) Serial.printf("[Say] %lu: %s\n", (unsigned long)played, words.c_str());  // T210: when shown
        if (!lessonHidesCaptions()) _face->pushTranscript('a', words.c_str());  // T214: listening practice
        gCard.hearSpeech(words.c_str());  // the card the words are about comes to the front
    }
}

// T140: the eyes follow what is said - the new words plus a little before them (a word split across chunks)
void AgentController::autoExpression() {
    if (_cueFrom > _agentTurn.size()) _cueFrom = 0;  // a new turn
    const size_t from = _cueFrom > 36 ? _cueFrom - 36 : 0;
    Emotion e;
    if (emotioncue::find(_agentTurn.c_str() + from, e)) _face->setExpression(e, AGENT_EXPRESSION_HOLD_MS);
    _cueFrom = _agentTurn.size();
}

// T111: the model went on by itself (speech, a tool call) or the user spoke again - the pending nudge is not needed
void AgentController::cancelNudge() {
    if (!_nudgeAt) return;
    _nudgeAt = 0;
    _nudgeText.clear();
    Serial.println("[Chat] the turn went on - no nudge needed");
}

void AgentController::onInterrupted() {
    if (liveActive()) return;  // T212: the interpreter keeps saying what it translated
    _audio->clearPlayback();
    _speechPacer.flush(_voiceBytes);  // T210: what was left of the words shows now
    flushAgentTurn(true);
    _dropAudio = false;
}

void AgentController::onGenerationComplete() {
    _audio->flushPlayback();
    if (liveActive()) return;  // T212
    _speechPacer.endReply(_voiceBytes);  // T210: all its audio and words are in - place the words by measure
    if (_speechPacer.pending()) Serial.printf("[Chat] words follow the voice: %lu B/char\n", (unsigned long)_speechPacer.bytesPerChar());
}

void AgentController::onTurnComplete() {
    // T108: Extended Thinking sends turnComplete with interactionStatus IN_PROGRESS while it keeps reasoning in the
    // background - more speech / tool calls follow. Not an end: no nudge (a text turn would interrupt it), and the
    // session stays awake for the rest (bounded in checkNoReply).
    if (liveActive()) {  // T212: a sentence of the interpreter / transcript done - no nudges, no reply report
        _audio->flushPlayback();
        return;
    }
    const bool reasoning = _gemini.interactionInProgress();
    Serial.printf("[Chat] turn complete (tokens/min %lu)%s\n", (unsigned long)tokensPerMinute(),
                  reasoning ? " - still reasoning" : "");
    _reasoningAt = reasoning ? millis() : 0;
    // T107: gemini-3.8-live sometimes ends the turn without a word right after a web tool result that took a few
    // seconds (the same result from the cache a minute later was answered). Ask once for the answer.
    // T110: an empty turn that started another lookup (the model chaining tools: gold price -> Thai gold news) is not
    // a missing answer - nudging it made the model fetch the same quote again and again (69k tokens / minute)
    // T111: none of them is sent at once - see kNudgeDelayMs
    bool nudged = false;
    if (!reasoning && _awaitToolAnswer && _webPending == 0 && !_replyAudio && _agentTurn.empty() && _gemini.isReady()) {
        _awaitToolAnswer = false;
        nudged = true;
        _nudgeWhy = "empty turn after a tool result - asking for the answer";
        _nudgeText = "(ระบบ: ผลของเครื่องมือมาถึงแล้ว ตอบคำถามล่าสุดของผู้ใช้จากผลนั้นด้วยน้ำเสียงและคำลงท้ายตามโปรไฟล์ที่ล็อกไว้เลย)";
        _nudgeAt = millis();
    } else if (_replyAudio || !_agentTurn.empty()) {
        // T110: a "let me check" that began before the result went out is not the answer to it
        if (!_replyAudio || (int32_t)(_replyT0 - _toolAnswerAt) >= 0) _awaitToolAnswer = false;
        if (!reasoning) checkInterpreterClaim();  // T251: "เปิดโหมดแปลให้แล้ว" without the tool
    } else if (!reasoning && _webPending == 0 && (_userTurn.size() >= 6 || !_textTurn.empty()) && _gemini.isReady() &&
               !gRadio.active() && !_sleepPending && !_mutePending) {
        // T109: the user was heard (transcript) but the turn ended empty (~12 reply tokens, no audio): a user had to
        // ask twice ("ราคาทองคำปัจจุบันเท่าไหร่" - the repeat was answered). Proactive audio judging it not meant
        // for the model, or a glitch. Hand it over once more as text. (Not with the radio on: that is not for it.
        // T110: not with a lookup still running in the background either - the answer is on its way. A typed message
        // or reminder can end the same way: "ระดับน้ำที่อุบลฯ" got only a set_expression.)
        nudged = true;
        if (_userTurn.size() >= 6) {
            _nudgeWhy = "heard the user but the turn ended without an answer - asking once";
            _nudgeText = "(ระบบ: ผู้ใช้เพิ่งพูดกับคุณว่า \"";
            _nudgeText += _userTurn;
            _nudgeText += "\" แต่คุณยังไม่ได้ตอบ ตอบด้วยน้ำเสียงและคำลงท้ายตามโปรไฟล์ที่ล็อกไว้เลย)";
        } else {
            _nudgeWhy = "text turn ended without an answer - asking once";
            _nudgeText = "(ระบบ: ข้อความนี้ยังไม่ได้รับคำตอบ ตอบด้วยน้ำเสียงและคำลงท้ายตามโปรไฟล์ที่ล็อกไว้เลย) ";
            _nudgeText += _textTurn;
        }
        _nudgeAt = millis();
    }
    _textTurn.clear();
    flushUserTurn();
    flushAgentTurn(_dropAudio);
    _audio->flushPlayback();
    _dropAudio = false;
    _awaitingReply = nudged || reasoning;  // the nudge is a question too / the reasoning model owes the rest
    if (_replyAudio) {
        // arrival rate: audio after the first message vs the time it took to come in (1.0 = real time)
        const uint32_t wall = _replyLastMs - _replyT0;
        const uint32_t audioMs = (_gemini.audioBytesReceived() - _replyBytes0) / (AUDIO_I2S_RATE * 2 / 1000);
        _replyRate = wall >= 1500 ? (float)audioMs / (float)wall : 0.0f;  // short replies say little
        _replyNeedMs = _replyRate > 0.0f && _replyRate < 1.0f ? (uint32_t)((float)audioMs * (1.0f - _replyRate)) : 0;
        _replyReportPending = true;  // one line once the reply has finished playing
    }
    _replyAudio = false;
}

// After each spoken reply: how smooth it was, so a user's log shows why it stuttered
void AgentController::reportReply() {
    if (!_replyReportPending || _audio->isPlaying()) return;
    _replyReportPending = false;
    const AudioManager::ReplyStats s = _audio->takeReplyStats();
    const uint32_t netMs = _gemini.takeTurnReadMs();
    const uint32_t stale = _gemini.takeMicDiscarded();
    const size_t dropped = _audio->takePlaybackDropped();
    // +20 % headroom: the next reply may be longer or the link a little slower
    if (_replyRate > 0.0f) _audio->tunePrebuffer(_replyNeedMs * 6 / 5, s.gaps > 0);
    char rate[48] = "-";
    if (_replyRate > 0.0f) snprintf(rate, sizeof(rate), "%d%%", (int)(_replyRate * 100.0f + 0.5f));
    Serial.printf("[Audio] จบคำตอบ: กระตุก %lu ครั้ง (นานสุด %lu ms) | บัฟเฟอร์ %lu -> %lu ms"
                  " | เน็ตส่งเสียงทัน %s ของเวลาจริง (ต่ำกว่า 100%% = เน็ตช้ากว่าเสียง)"
                  " | ก้อนหนึ่งมาช้าสุด %lu ms | ลำโพงรอนานสุด %lu ms | ทิ้งเสียงไมค์ค้างส่ง %lu ก้อน"
                  " | เสียงล้นบัฟเฟอร์ %u KB\n",
                  (unsigned long)s.gaps, (unsigned long)s.longestGapMs, (unsigned long)s.prebufferMs,
                  (unsigned long)_audio->prebufferMs(), rate, (unsigned long)netMs, (unsigned long)s.outGapMaxMs,
                  (unsigned long)stale, (unsigned)(dropped / 1024));
}

void AgentController::onToolCall(JsonArrayConst calls) {
    noteActivity();
    markAnswered();
    for (JsonObjectConst call : calls) {  // a set_expression alone is what the empty turn already had (T111)
        if (strcmp(call["name"] | "", "set_expression") != 0) {
            cancelNudge();
            break;
        }
    }
    gCard.newAnswer();  // T210: these lookups' cards are one answer (not queued behind the last answer's card)
    // T209 toolbox: a use_tool call runs the boxed tool it names like a direct call, answered as use_tool
    JsonDocument unboxed(JsonPsramAllocator::instance());
    JsonArray list = unboxed.to<JsonArray>();
    for (JsonObjectConst call : calls) {
        if (strcmp(call["name"] | "", AgentTools::kBoxTool) != 0) {
            list.add(call);
            continue;
        }
        JsonObject c = list.add<JsonObject>();
        if (!call["id"].isNull()) c["id"] = call["id"];
        c["boxed"] = true;
        if (const char* err = _tools->unbox(call["args"].as<JsonObjectConst>(), c)) {
            c["name"] = AgentTools::kBoxTool;
            c["box_error"] = err;
            String raw;  // what the model sent, to see what it got wrong
            serializeJson(call["args"], raw);
            Serial.printf("[Tool] use_tool %s -> %s\n", raw.c_str(), err);
        }
    }
    JsonDocument resp(JsonPsramAllocator::instance());
    JsonArray responses = resp["toolResponse"]["functionResponses"].to<JsonArray>();
    for (JsonObjectConst call : list) {
        const char* name = call["name"] | "";
        const bool boxed = call["boxed"] | false;
        const char* replyName = boxed ? AgentTools::kBoxTool : name;  // the name the model called
        if (call["box_error"].isNull() && webtools::isWebTool(name)) {  // HTTPS in the webTools task; answered later
            String args;
            serializeJson(call["args"], args);
            if (_web.submit(call["id"] | "", name, args.c_str(), _sessionGen)) {
                if (_webPending < 255) _webPending++;
                if (boxed) noteBoxedToolId(call["id"] | "");
                Serial.printf("[Tool] %s%s %s -> fetching...\n", boxed ? "use_tool " : "", name, args.c_str());
                _face->setHint("กำลังดึงข้อมูล...", 2500);
                _toolBusy.arm(millis(), 15000);
                continue;
            }
        }
        JsonObject fr = responses.add<JsonObject>();
        if (!call["id"].isNull()) fr["id"] = call["id"];
        fr["name"] = replyName;
        JsonObject response = fr["response"].to<JsonObject>();
        // gemini-3.8-live: set_expression is NON_BLOCKING - answered SILENT, or the model is prompted
        // again once its reply is done and says it a second time (T071); background lookups WHEN_IDLE (T110)
        if (const char* s = AgentTools::responseScheduling(replyName, behaviorFor(_activeModel))) fr["scheduling"] = s;
        if (!call["box_error"].isNull()) {
            response["error"] = call["box_error"];
            continue;
        }
        if (webtools::isWebTool(name)) {
            // its queue is full: AgentTools does not know web tools and answered "unknown function", after
            // which the model stopped using the tool for the whole session (T069)
            // T105: the model said "done, see the chart" and quoted older numbers after this - spell it out
            response["error"] =
                "busy: an earlier lookup is still running, so you got NO data now. Tell the user it is not ready / "
                "failed for now; never make up results, never reuse numbers from earlier, nothing new is on screen.";
            Serial.printf("[Tool] %s -> busy (web tool queue full)\n", name);
            continue;
        }
        const bool ok = _tools->execute(name, call["args"].as<JsonObjectConst>(), response);
        if (!ok && boxed) _tools->boxUsage(name, response);  // the model only had a one-line description
        if (strcmp(name, "set_expression") != 0) {
            String args;  // what the model asked for (e.g. which radio station) - memory tools stay private
            const bool privateArgs = !strncmp(name, "save_", 5) || !strcmp(name, "notes");
            if (!privateArgs && call["args"].is<JsonObjectConst>() && call["args"].size()) serializeJson(call["args"], args);
            Serial.printf("[Tool] %s%s %s-> %s\n", boxed ? "use_tool " : "", name, args.length() ? (args + " ").c_str() : "",
                          ok ? "ok" : (response["error"] | "error"));
        }
        if (!ok) continue;
        if (!strcmp(name, "save_memory") || !strcmp(name, "save_relation")) {
            _face->setHint("จำไว้แล้ว", 1500);
            _face->setExpression(Emotion::Happy, 1500);
            _turnsSinceConsolidation = 0;  // the live model is already saving
        } else if (!strcmp(name, "recall_memory") || !strcmp(name, "recall_conversation")) {
            _face->setHint("กำลังนึก...", 1200);
        } else if (!strcmp(name, "set_timer") || !strcmp(name, "set_reminder")) {
            _face->setHint("ตั้งแจ้งเตือนแล้ว", 1500);
        } else if (!strcmp(name, "add_task")) {
            _face->setHint("เพิ่มงานแล้ว", 1500);
        }
    }
    if (calls.size() == 1 && !strcmp(calls[0]["name"] | "", "set_expression")) {
        // purely cosmetic: does not count as "thinking"
    } else if (_toolBusy.remaining(millis()) < 600) {
        _toolBusy.arm(millis(), 600);
    }
    if (responses.size()) {
        if (!_gemini.sendJson(resp)) Serial.println("[Tool] ERROR: failed to send toolResponse");
        // the model answers after the toolResponse: a pending sleep (go_to_sleep, play_radio) must wait
        // for that reply instead of closing the session in the gap before its first audio
        else if (_sleepPending) _awaitingReply = true;
    }
}

// Finished web-tool calls: answer the model (same session only) or print for the console / PC app
void AgentController::handleWebResults() {
    // T105: a web job that stops moving (one froze the console - its task starves loopTask) - say where, from here
    static uint32_t lastStuckReport = 0;
    const uint32_t stuckFor = millis() - webtools::gStageAt;
    // ("idle" = the job was queued a moment ago and has not started: not stuck - a false report in a user's log)
    if (_web.busy() && strcmp(webtools::gStage, "idle") != 0 && stuckFor > 45000 && millis() - lastStuckReport > 15000) {
        lastStuckReport = millis();
        Serial.printf("[Web] job stuck? stage \"%s\" for %lu s\n", webtools::gStage, (unsigned long)(stuckFor / 1000));
    }
    // T204 stuck-job guard. A web job once sat in one stage for 35 min (XH-S3E-AI, "market_chart: yahoo", inside the
    // framework's HTTPS code): its task (priority 4) never yielded, so loopTask (1) starved - no console, no
    // Studio - and every later lookup queued behind it. After 60 s in one stage the task is put on loopTask's
    // priority (the console answers again; JobPriority restores it when the job ends); after 5 min the job is
    // not coming back and nothing can take its TLS session apart safely: the board restarts.
    static uint32_t demotedAt = 0;  // gStageAt of the stage whose task was slowed down
    if (_web.busy() && strcmp(webtools::gStage, "idle") != 0 && webtools::gTask) {
        if (stuckFor > 60000 && demotedAt != webtools::gStageAt) {
            demotedAt = webtools::gStageAt;
            vTaskPrioritySet(webtools::gTask, 1);
            Serial.printf("[Web] stuck job \"%s\": its task now runs at the console's priority\n", webtools::gStage);
        }
        if (stuckFor > 300000) {
            Serial.printf("[Web] job stuck in \"%s\" for %lu s - restarting the board\n", webtools::gStage,
                          (unsigned long)(stuckFor / 1000));
            Serial.flush();
            delay(200);
            ESP.restart();
        }
    }
    webtools::Result r;
    while (_web.poll(r)) {
        JsonDocument result(JsonPsramAllocator::instance());
        if (deserializeJson(result, r.json->c_str()) || !result.is<JsonObject>()) {
            // out of memory / cut short: answer with an error rather than an empty response
            result.clear();
            result["error"] = "tool result could not be read";
        }
        if (!strcmp(r.name, "price_alert") || !strcmp(r.name, "market_anticipation") || r.tag == webtools::kAlertTag) {
            _priceAlertsDirty = true;  // T141/T187
        }
        if (r.tag == webtools::kAlertTag) {  // a price alert fired in the background
            const char* m = result["message"] | "";
            if (!*m) {
                delete r.json;
                continue;
            }
            Serial.printf("[Alert] %s\n", m);
            // T211: a watched chart's new signal (market_signals watch) comes this way too
            const bool signal = !strcmp(result["kind"] | "", "signal");
            // T187: a chart watched ahead of a signal - the AI's view comes this way too
            const bool antic = !strcmp(result["kind"] | "", "anticipation");
            const bool anticResult = !strcmp(result["kind"] | "", "anticipation_result");  // T192: TP / SL reached
            PsString msg = antic ? "[แจ้งเตือนคาดการณ์ล่วงหน้าจากระบบ] "
                                 : (signal ? "[แจ้งเตือนสัญญาณกราฟจากระบบ] " : "[แจ้งเตือนราคาจากระบบ] ");
            msg += m;
            msg += antic ? " — บอกผู้ใช้สั้นๆ: สินทรัพย์ มุมมอง SL TP และเหตุผล 1 ประโยค" : " — บอกผู้ใช้สั้นๆ";
            if (anticResult) {
                msg = "[ผลคาดการณ์ล่วงหน้าจากระบบ] ";
                msg += m;
                msg += " — บอกผู้ใช้สั้นๆ 1 ประโยคว่าคาดการณ์ไหนถึง TP หรือชน SL";
            }
            announce(msg);
            if (!(result["card"] | false)) _face->setSystemText(m, 15000);  // T190: the signal card shows it instead
            _face->setExpression(Emotion::Surprised, 4000);
            _ringing = true;
            _ringUntil = millis() + 10000;
            _nextChime = millis();
            noteActivity();
            if (_sleeping) wake(false);
            delete r.json;
            continue;
        }
        const bool boxed = r.tag == _sessionGen && takeBoxedToolId(r.id);  // T209: the model called use_tool
        const char* replyName = boxed ? AgentTools::kBoxTool : r.name;
        if (r.cancelled || takeCancelledToolId(r.id)) {
            if (r.tag == _sessionGen && _webPending) _webPending--;
            Serial.printf("[Tool] %s -> cancelled (%.1f s)\n", r.name, r.elapsedMs / 1000.0f);
            delete r.json;
            continue;
        }
        const bool ok = result["error"].isNull();
        Serial.printf("[Tool] %s -> %s (%.1f s)\n", r.name, ok ? "ok" : (const char*)(result["error"] | "error"),
                      r.elapsedMs / 1000.0f);
        if (r.tag == kConsoleTag) {
            PsString line("TOOL ");
            line += r.name;
            line += ' ';
            line += *r.json;
            line += '\n';
            Serial.write((const uint8_t*)line.data(), line.size());
        } else if (r.tag == _sessionGen && _gemini.isReady()) {
            if (_webPending) _webPending--;
            if (!_toolBatch.size()) _toolBatchAt = millis();
            JsonObject fr = _toolBatch["toolResponse"]["functionResponses"].add<JsonObject>();
            if (r.id[0]) fr["id"] = r.id;
            fr["name"] = replyName;
            JsonObject response = fr["response"].to<JsonObject>();
            response.set(result.as<JsonObjectConst>());
            if (boxed && !ok) _tools->boxUsage(r.name, response);  // the model only had a one-line description
            // T110: a background lookup on gemini-3.8-live - told once the "let me check" has finished
            if (const char* s = AgentTools::responseScheduling(replyName, behaviorFor(_activeModel))) fr["scheduling"] = s;
        } else {
            Serial.printf("[Tool] %s result dropped (session changed)\n", r.name);
        }
        if (!ok) _face->setHint("ดึงข้อมูลไม่สำเร็จ", 2000);
        _toolBusy.arm(millis(), 600);
        delete r.json;
    }
    // the last running lookup is in (or one never came back: a result the web task could not queue)
    if (_toolBatch.size() && (_webPending == 0 || millis() - _toolBatchAt > 30000)) {
        _webPending = 0;
        if (!_gemini.isReady()) {
            Serial.println("[Tool] results dropped (session closed)");
        } else if (!_gemini.sendJson(_toolBatch)) {
            Serial.println("[Tool] ERROR: failed to send toolResponse");
        } else {
            _awaitToolAnswer = true;  // T107: an empty turn after this gets one nudge
            _toolAnswerAt = millis();
        }
        _toolBatch.clear();
    }
}

void AgentController::noteCancelledToolId(const char* id) {
    if (!id || !*id) return;
    strncpy(_cancelledToolIds[_cancelledToolPos], id, sizeof(_cancelledToolIds[0]) - 1);
    _cancelledToolIds[_cancelledToolPos][sizeof(_cancelledToolIds[0]) - 1] = '\0';
    _cancelledToolPos = (_cancelledToolPos + 1) & 7;
}

bool AgentController::takeCancelledToolId(const char* id) {
    if (!id || !*id) return false;
    for (auto& slot : _cancelledToolIds) {
        if (slot[0] && !strcmp(slot, id)) {
            slot[0] = '\0';
            return true;
        }
    }
    return false;
}

void AgentController::noteBoxedToolId(const char* id) {
    if (!id || !*id) return;
    strncpy(_boxedToolIds[_boxedToolPos], id, sizeof(_boxedToolIds[0]) - 1);
    _boxedToolIds[_boxedToolPos][sizeof(_boxedToolIds[0]) - 1] = '\0';
    _boxedToolPos = (_boxedToolPos + 1) & 7;
}

bool AgentController::takeBoxedToolId(const char* id) {
    if (!id || !*id) return false;
    for (auto& slot : _boxedToolIds) {
        if (slot[0] && !strcmp(slot, id)) {
            slot[0] = '\0';
            return true;
        }
    }
    return false;
}

void AgentController::onToolCallCancellation(JsonArrayConst ids) {
    Serial.printf("[Tool] %u call(s) cancelled by the server\n", (unsigned)ids.size());
    for (JsonVariantConst v : ids) {
        const char* id = v | "";
        if (!*id) continue;
        noteCancelledToolId(id);
        _web.cancelId(id);
    }
}

void AgentController::onSessionHandle(const char* handle, bool resumable) {
    if (liveActive()) return;  // T212: the assistant's conversation resumes after the mode
    // a "new session" was asked for: updates still queued from the old one (read before its close)
    // used to restore the handle, and the next setup resumed the old session after all
    if (_freshPending) return;
    if (resumable && handle && *handle) _resumeHandle = handle;
}

void AgentController::onGoAway(uint32_t msLeft) {
    Serial.printf("[Agent] goAway, %lu ms left - will resume\n", (unsigned long)msLeft);
    _reconnectPending = true;
}

void AgentController::onUsage(uint32_t totalTokens) {
    const uint32_t now = millis();
    const uint32_t slot = (now / 10000) % 6;
    if (now / 10000 != _tokBucketAt) {
        // clear the buckets we skipped
        const uint32_t steps = now / 10000 - _tokBucketAt;
        for (uint32_t i = 1; i <= steps && i <= 6; i++) _tokBucket[(_tokBucketAt + i) % 6] = 0;
        _tokBucketAt = now / 10000;
    }
    _tokBucket[slot] += totalTokens;
}

uint32_t AgentController::tokensPerMinute() const {
    if (millis() / 10000 - _tokBucketAt >= 6) return 0;
    uint32_t sum = 0;
    for (uint32_t v : _tokBucket) sum += v;
    return sum;
}
