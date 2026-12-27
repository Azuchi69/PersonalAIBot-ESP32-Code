/**
 * @file UiLang.h
 * @brief 5-language UI localization (th / en / zh / vi / id) + AI Live language metadata
 * @see wiki/06-Avatar-and-Thai-UI.md
 *
 * Portable (no Arduino dependency, host-tested). All strings live in flash (.rodata), zero heap allocation.
 * Active UI language is stored in a lock-free atomic so UI, Agent and OTA tasks can read it safely.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <atomic>

namespace uilang {

enum class Lang : uint8_t { Th = 0, En = 1, Zh = 2, Vi = 3, Id = 4, Count = 5 };

/**
 * AI Live language enum values (kept aligned with Settings::AiLanguage).
 * Preserves legacy NVS indices: 0=th, 1=en, 2=auto; adds 3=zh, 4=vi, 5=id.
 */
enum class AiLang : uint8_t { Thai = 0, English = 1, Auto = 2, Chinese = 3, Vietnamese = 4, Indonesian = 5, Lao = 6, Count = 7 };

inline std::atomic<uint8_t>& currentStore() {
    static std::atomic<uint8_t> v{(uint8_t)Lang::Th};
    return v;
}

inline Lang current() {
    const uint8_t v = currentStore().load(std::memory_order_relaxed);
    return v < (uint8_t)Lang::Count ? (Lang)v : Lang::Th;
}

inline void set(Lang l) {
    const uint8_t v = (uint8_t)l < (uint8_t)Lang::Count ? (uint8_t)l : 0;
    currentStore().store(v, std::memory_order_relaxed);
}

inline void set(uint8_t l) { set(l < (uint8_t)Lang::Count ? (Lang)l : Lang::Th); }

/** Inline 5-way selector for board-specific strings (zero bloat in shared dictionary). */
inline const char* pick(Lang l, const char* th, const char* en, const char* zh, const char* vi, const char* id) {
    switch (l) {
        case Lang::En: return en;
        case Lang::Zh: return zh;
        case Lang::Vi: return vi;
        case Lang::Id: return id;
        default: return th;
    }
}

inline const char* pick(const char* th, const char* en, const char* zh, const char* vi, const char* id) {
    return pick(current(), th, en, zh, vi, id);
}

// ---- Language identifiers & conversion ----
const char* id(Lang l);                       // "th" / "en" / "zh" / "vi" / "id"
inline const char* id(uint8_t l) { return id(l < (uint8_t)Lang::Count ? (Lang)l : Lang::Th); }
const char* nativeName(Lang l);               // "ไทย (th)", "English (en)", "中文 (zh)", "Tiếng Việt (vi)", "Bahasa Indonesia (id)"
inline const char* nativeName(uint8_t l) { return nativeName(l < (uint8_t)Lang::Count ? (Lang)l : Lang::Th); }
const char* nativeShort(Lang l);              // "ไทย", "English", "中文", "Tiếng Việt", "Indonesia"
/** Parse code/name ("th", "en", "zh", "cn", "vi", "id", "0".."4", native/English name). -1 if unknown. */
int parseUiLang(const char* s);

const char* aiId(uint8_t aiLang);             // "th" / "en" / "auto" / "zh" / "vi" / "id"
const char* aiLabel(uint8_t aiLang, Lang ui); // Localized label for AiLanguage
inline const char* aiLabel(uint8_t aiLang) { return aiLabel(aiLang, current()); }
/** BCP-47 code for Gemini 4 Live speechConfig.languageCode ("" for Auto). */
const char* aiBcp47(uint8_t aiLang);
/** Display order for UI pickers: th, en, zh, vi, id, auto. */
const uint8_t* aiDisplayOrder(size_t& count);
/** Parse AI language code/name ("th", "en", "auto", "zh", "vi", "id", "0".."5", names). -1 if unknown. */
int parseAiLang(const char* s);

/** Map UI language -> matching locked AI Live language (used when switching UI language auto-syncs AI). */
uint8_t uiToAiLang(Lang l);
/** Map AI Live language -> concrete UI language (Auto falls back to `fallback`). */
Lang aiToUiLang(uint8_t aiLang, Lang fallback = Lang::Th);

// ---- Date, time, weather ----
const char* weekdayName(int wday, bool shortForm, Lang l);
inline const char* weekdayName(int wday, bool shortForm = false) { return weekdayName(wday, shortForm, current()); }
const char* monthName(int mon0, bool shortForm, Lang l);
inline const char* monthName(int mon0, bool shortForm = false) { return monthName(mon0, shortForm, current()); }
void formatDateLong(char* out, size_t cap, int wday, int day, int mon0, int year, Lang l);
inline void formatDateLong(char* out, size_t cap, int wday, int day, int mon0, int year) {
    formatDateLong(out, cap, wday, day, mon0, year, current());
}
void formatDateShort(char* out, size_t cap, int wday, int day, int mon0, Lang l);
inline void formatDateShort(char* out, size_t cap, int wday, int day, int mon0) {
    formatDateShort(out, cap, wday, day, mon0, current());
}
void formatDayMonthTime(char* out, size_t cap, int day, int mon0, int hh, int mm, Lang l);
inline void formatDayMonthTime(char* out, size_t cap, int day, int mon0, int hh, int mm) {
    formatDayMonthTime(out, cap, day, mon0, hh, mm, current());
}
void formatClockHM(char* out, size_t cap, int hh, int mm, Lang l);
inline void formatClockHM(char* out, size_t cap, int hh, int mm) { formatClockHM(out, cap, hh, mm, current()); }

const char* wxDescribe(int code, Lang l);
inline const char* wxDescribe(int code) { return wxDescribe(code, current()); }

// ---- Shared UI string dictionary ----
enum class S : uint16_t {
    // Common
    On,
    Off,
    Cancel,
    Ok,
    Save,
    Delete,
    DeleteAll,
    Back,
    Next,
    Change,
    Close,
    Auto,
    Custom,
    NotSet,
    None,
    Unknown,
    Minutes,
    Hours,
    Seconds,
    Times,
    Items,
    Normal,
    Ready,
    Error,
    Failed,
    PageOf,

    // Face / Avatar states
    StateBoot,
    StateSetup,
    StateConnecting,
    StateListening,
    StateThinking,
    StateSpeaking,
    StateError,
    StateSleep,
    StateTapToTalk,
    StateMicMuted,
    StateReady,
    OledSetupHint,

    // Weather & Clock
    WeatherSyncing,
    CurrentLocation,
    HumidityFmt,
    WeatherTitle,
    ClockTheme0,
    ClockTheme1,
    ClockTheme2,
    ClockTheme3,
    ClockTheme4,
    ClockTheme5,
    ClockTheme6,
    ClockHint0,
    ClockHint1,
    ClockHint2,
    ClockHint3,
    ClockHint4,
    ClockHint5,
    ClockHint6,
    ClockColor0,
    ClockColor1,
    ClockColor2,
    ClockColor3,
    ClockColor4,
    ClockColor5,
    ClockColor6,
    ClockColor7,
    ClockColor8,
    ClockColorSameEye,
    BatMode0,
    BatMode1,
    BatMode2,
    BatHint0,
    BatHint1,
    BatHint2,
    FaceWave,
    FaceEyes,

    // Settings launcher & categories
    SettingsTitle,
    CatWifi,
    CatWifiShort,
    CatWifiAbout,
    CatPersona,
    CatPersonaShort,
    CatPersonaAbout,
    CatAi,
    CatAiAbout,
    CatAudio,
    CatAudioShort,
    CatAudioAbout,
    CatDisplay,
    CatDisplayShort,
    CatDisplayAbout,
    CatMedia,
    CatMediaShort,
    CatMediaAbout,
    CatMemory,
    CatMemoryAbout,
    CatSystem,
    CatSystemShort,
    CatSystemAbout,
    CatLang,
    CatLangShort,
    CatLangAbout,
    CatLangSub,
    CatMediaSubIdle,
    CatMediaSubPlaying,
    CatMemAutoOn,
    CatMemAutoOff,

    // Language settings
    UiLanguageTitle,
    UiLanguageHint,
    AiLanguageTitle,
    AiLanguageSubSync,

    // Persona settings
    ProfileTitle,
    AgentNameTitle,
    UserNameTitle,
    VoicesTitle,
    PersonalityTitle,
    GenderTitle,
    EyeColorTitle,
    GenderFemaleShort,
    GenderMaleShort,
    GenderNeutralShort,

    // AI settings
    AiModelTitle,
    ModelNote0,
    ModelNote1,
    ModelNote2,
    ModelNote3,
    ModelNote4,
    ThinkingTitle,
    ThinkLow,
    ThinkMed,
    ThinkHigh,
    GoogleSearchTitle,
    FinanceToolsTitle,
    WaterToolsTitle,
    ApiKeyTest,

    // Audio & Wake settings
    AiVolumeTitle,
    RadioVolumeTitle,
    MicGainTitle,
    MicGainLevelFmt,
    WakeModeTitle,
    WakeMode0,
    WakeMode1,
    WakeMode2,
    WakeWordTitle,
    WakeWordTts,
    WakeWordReal,
    WakeSensTitle,
    WakeSens0,
    WakeSens1,
    WakeSens2,
    WakeSens3,
    WakeSens4,
    WakeSens5,
    WakeSens6,

    // Display settings
    HomeFaceTitle,
    AutoRotateTitle,
    ClockThemeTitle,
    ClockColorTitle,
    WeatherCityTitle,
    WeatherCityAuto,
    WeatherCityAutoHint,
    WeatherCityCustom,
    WeatherCityPrompt,
    ClockPreviewTitle,
    ClockPreviewHint,
    ClockModeTitle,
    ClockModeTitleShort,
    ClockModeAfterFmt,
    ClockModeOff,
    ClockModeOnHint,
    ClockModeOffHint,
    SleepTitle,
    SleepNever,
    SleepSaveTokens,
    SleepAlwaysOn,
    BrightnessTitle,
    DimLevelTitle,
    DimScreenOff,
    BatteryModeTitle,
    Rotate180Title,
    InvertColorsTitle,
    InvertStyle1,
    InvertStyle2,
    TouchCalTitle,
    TouchCalDone,
    TouchCalNotDone,
    TouchCalPromptFmt,
    TouchCalHintOk,
    TouchCalHintBad,
    TouchCalFinished,

    // Wi-Fi settings & reasons
    WifiNotConnected,
    WifiConnectedTo,
    WifiPrimary,
    WifiRemembered,
    WifiRememberedTitle,
    WifiRememberedHint,
    WifiRememberedSub,
    WifiConnectingTo,
    WifiScanning,
    WifiScanFailed,
    WifiTapRetry,
    WifiSigStrong,
    WifiSigMed,
    WifiSigWeak,
    WifiOpen,
    WifiConnectedTag,
    WifiWrongPassTag,
    WifiPrimaryTapTag,
    WifiSavedTag,
    WifiTapForget,
    WifiForgetTitle,
    WifiForgetBtn,
    WifiForgetConfirmFmt,
    WifiRescan,
    WifiNetworksCountFmt,
    WifiManualSsid,
    WifiSsidPrompt,
    WifiPassPromptPrefix,
    WifiErrRefused,
    WifiErrAuth,
    WifiErrNotFound,
    WifiErrWeak,
    WifiErrFull,
    WifiErrNoReply,
    WifiErrGeneric,

    // Memory & System & OTA
    AlertsMenuTitle,
    AlertsMenuSub,
    AutoConsolidateTitle,
    NewSessionTitle,
    NewSessionHint,
    ClearMemoryTitle,
    ClearMemoryConfirm,
    ClearHistoryTitle,
    ClearHistoryConfirm,
    SystemInfoTitle,
    SystemInfoSub,
    OtaTitle,
    OtaSubTitle,
    OtaCurrentVer,
    OtaChecking,
    OtaUpToDate,
    OtaLatestFmt,
    OtaInstallFmt,
    OtaInstallHint,
    OtaInstallConfirm,
    OtaInstallBtn,
    OtaDownloadingFmt,
    OtaDoNotPowerOff,
    OtaInstalledRestart,
    OtaCheckNow,
    OtaFromGithub,
    OtaVerifying,
    OtaVerifyingHint,
    OtaHasUpdateFmt,
    RestartTitle,
    RestartConfirm,
    RestartBtn,

    // Radio & MP3
    RadioTab,
    MusicTab,
    RadioPlayerTitle,
    RadioPlaying,
    RadioOpenPlayer,
    RadioConnecting,
    MusicOpening,
    RadioOpenErrFmt,
    MusicNeedFiles,
    MusicNeedSd,
    MusicSwitchFromRadio,
    RadioSwitchFromMusic,
    RadioStoppedWatch,
    RadioStoppedTap,
    MusicNoneOnSd,
    NoSdCard,
    RadioNoStation,
    MusicTrackFmt,
    RadioOffBtn,
    RadioTapAiHint,
    RadioSwipeListHint,

    // LangScreen (Interpreter / Lessons / Meetings)
    LangScreenTitle,
    InterpTitle,
    InterpShort,
    LessonTitle,
    LessonShort,
    MeetingTitle,
    MeetingShort,
    InterpSub,
    LessonSub,
    MeetingSub,
    InterpStart,
    InterpStop,
    InterpSwap,
    InterpListening,
    InterpTranslating,
    InterpTapSwapHint,
    InterpMineLabel,
    InterpOtherLabel,
    LessonStart,
    LessonDrill,
    LessonReview,
    LessonEnd,
    LessonLangLabel,
    LessonWordsFmt,
    LessonDueFmt,
    LessonStreakFmt,
    LessonHint,
    MeetStart,
    MeetStop,
    MeetSummary,
    MeetSavedList,
    MeetRecording,
    MeetNoSaved,
    MeetDeleteConfirm,
    MeetLoading,
    MeetTapStopHint,
    PickLangTitle,
    RequestFailedToast,

    // Alerts & Anticipation
    AlertsHubTitle,
    AlertAnticTitle,
    AlertWatchTitle,
    AlertPriceTitle,
    AlertRemTitle,
    AlertNoHistory,
    AlertNoWatches,
    AlertNoItems,
    AlertItemsStatsFmt,
    AlertWatchesActiveFmt,
    AlertItemsSetFmt,
    AnticDashTitle,
    AnticPeriodTitle,
    AnticPeriodToday,
    AnticPeriod7d,
    AnticPeriod30d,
    AnticPeriodAll,
    AnticTabAll,
    AnticTabNotify,
    AnticTabSkip,
    AnticWin,
    AnticLoss,
    AnticPL,
    AnticPLShort,
    AnticNotify,
    AnticSkip,
    AnticOpen,
    AnticExpired,
    AnticSwipeHint,
    AnticClearTitle,
    AnticClearConfirm,
    AnticCardFmt,
    AnticSignalTitle,
    AnticPinned,
    AnticConfidence,
    AnticEntryAt,
    AnticEntryShort,
    AnticNotifyListTitle,
    AnticSkipListTitle,
    AnticNoNotify,
    AnticNoSkip,
    AnticDetailTitle,
    AnticNoData,
    AnticEvalTime,
    AnticDecision,
    AnticBiasPrice,
    AnticActualResult,
    AnticReasonPrefix,
    AnticStatusSkip,
    AnticStatusWaiting,
    AnticStatusTracking,
    AnticStatusWait12,
    AnticWatchListTitle,
    AnticNoWatch,
    AnticWatchHint,
    AnticWatchPrefix,
    AnticStopWatch,
    AnticStopWatchTitle,
    AnticStopWatchConfirm,
    AnticStopWatchBtn,
    AssetLabel,
    SymbolLabel,
    StatusLabel,
    WatchActiveStatus,
    DetectionLabel,
    LastEvalLabel,
    WaitNextBar,
    LastSignalLabel,
    LastResultLabel,
    PriceAlertListTitle,
    PriceAbovePrefix,
    PriceBelowPrefix,
    NoPriceAlerts,
    PriceAlertHint,
    ConditionLabel,
    RsiLevelLabel,
    CheckEvery2mBar,
    NotifyAbove,
    NotifyBelow,
    PriceTargetPrompt,
    PriceCheckLabel,
    Every2Min,
    RemindersListTitle,
    TimerTitle,
    ReminderTitle,
    NoReminders,
    ReminderHint,
    AlertGone,
    AlertGoneSub,
    RingsAt,
    TimeLeft,
    TimeUp,
    MessageLabel,
    MessagePrompt,
    DayLabel,
    PickDayTitle,
    TimeLabel,
    HourLabel,
    MinuteLabel,
    RepeatLabel,
    RepeatOnce,
    RepeatDaily,
    RepeatWeekdays,
    RepeatWeekly,
    Today,
    Tomorrow,
    UnknownTime,
    InSecFmt,
    InMinFmt,
    InHrMinFmt,

    // Navigation screen
    NavTitle,
    NavPhoneOff,
    NavPhoneWifi,
    NavPhoneUsb,
    NavIdle,
    NavSayHint,
    NavOrMapsHint,
    NavArrivePrefix,
    NavLeftKmFmt,
    NavGpsGood,
    NavGpsWeak,

    // Keyboard & KeySettings
    KeySpace,
    KeySpaceShort,
    KeyOk,
    KeySetTitleFmt,
    KeyNextHint1,
    KeyNextHint2Fmt,
    KeyHoldExitHint,
    KeyVolNext1,
    KeyVolNext2Fmt,
    KeyBootExitHint,

    // System info labels
    InfoVersionFmt,
    InfoFallbackTag,
    InfoSessionFmt,
    InfoSessionSleep,
    InfoSessionReady,
    InfoSessionConn,
    InfoSessionOff,
    InfoMemSummaryFmt,
    InfoBatUptimeFmt,
    InfoUsbUptimeFmt,

    Count
};

const char* tr(S id, Lang l);
inline const char* tr(S id) { return tr(id, current()); }

/** Localized Wi-Fi disconnect reason (ESP-IDF wifi_err_reason_t numeric value). */
const char* wifiReason(uint8_t reason, Lang l);
inline const char* wifiReason(uint8_t reason) { return wifiReason(reason, current()); }

}  // namespace uilang
