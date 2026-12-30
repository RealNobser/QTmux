#include "GlobalHotkey.h"

#ifdef Q_OS_MACOS
#include <Carbon/Carbon.h>
#endif

namespace qtmux {

namespace {
constexpr int kIsoSection = 0x0A;   // ISO: links neben der 1; auf ANSI-Tastaturen nicht vorhanden
constexpr int kAnsiGrave = 0x32;    // ANSI: links neben der 1; ISO: neben dem linken Umschalter
constexpr int kLastTypingKey = 0x32;
} // namespace

QuakeKey quakeKeyFor(const QuakeKeyboard &kb) {
    const QString grave = QStringLiteral("`"), caret = QStringLiteral("^");
    const int leftOfOne = kb.iso ? kIsoSection : kAnsiGrave;
    const QList<int> pair = kb.iso ? QList<int>{kIsoSection, kAnsiGrave} : QList<int>{kAnsiGrave};
    for (int code : pair)
        if (const QString c = kb.keys.value(code); c == grave || c == caret) return {code, c};
    for (const QString &want : {grave, caret})
        for (int code = 0; code <= kLastTypingKey; ++code)
            if ((kb.iso || code != kIsoSection) && kb.keys.value(code) == want) return {code, want};
    return {leftOfOne, kb.keys.value(leftOfOne)};
}

#ifdef Q_OS_MACOS

namespace {
EventHotKeyRef g_hotKeyRef = nullptr;
EventHandlerRef g_handlerRef = nullptr;
GlobalHotkey *g_self = nullptr;

OSStatus hotKeyHandler(EventHandlerCallRef, EventRef, void *) {
    // Aus dem Carbon-Callback in den GUI-Thread (queued) zustellen.
    if (g_self) QMetaObject::invokeMethod(g_self, "activated", Qt::QueuedConnection);
    return noErr;
}
void layoutChanged(CFNotificationCenterRef, void *observer, CFNotificationName, const void *, CFDictionaryRef) {
    QMetaObject::invokeMethod(static_cast<GlobalHotkey *>(observer), "refresh", Qt::QueuedConnection);
}
} // namespace

GlobalHotkey::GlobalHotkey(QObject *parent) : QObject(parent) {
    CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(), this, &layoutChanged,
                                    kTISNotifySelectedKeyboardInputSourceChanged, nullptr,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
}

GlobalHotkey::~GlobalHotkey() {
    CFNotificationCenterRemoveEveryObserver(CFNotificationCenterGetDistributedCenter(), this);
    if (g_self == this) { GlobalHotkey::unregisterKey(); g_self = nullptr; }
}

QuakeKeyboard GlobalHotkey::keyboard() const {
    QuakeKeyboard kb;
    const UInt32 type = LMGetKbdType();   // die zuletzt benutzte Tastatur
    kb.iso = KBGetLayoutType(static_cast<SInt16>(type)) == kKeyboardISO;
    TISInputSourceRef source = TISCopyCurrentKeyboardLayoutInputSource();
    if (!source) return kb;
    if (const auto data = static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData))) {
        const auto *layout = reinterpret_cast<const UCKeyboardLayout *>(CFDataGetBytePtr(data));
        for (int code = 0; code <= kLastTypingKey; ++code) {
            UInt32 dead = 0;
            UniChar text[8];
            UniCharCount n = 0;
            if (UCKeyTranslate(layout, static_cast<UInt16>(code), kUCKeyActionDisplay, 0, type,
                               kUCKeyTranslateNoDeadKeysMask, &dead, 8, &n, text) != noErr || n == 0) continue;
            const QString s = QString::fromUtf16(reinterpret_cast<const char16_t *>(text), static_cast<qsizetype>(n));
            if (s.at(0).isPrint() && !s.at(0).isSpace()) kb.keys.insert(code, s);
        }
    }
    CFRelease(source);
    return kb;
}

bool GlobalHotkey::registerKey(int code) {
    g_self = this;
    if (!g_handlerRef) {
        EventTypeSpec evt{kEventClassKeyboard, kEventHotKeyPressed};
        InstallApplicationEventHandler(&hotKeyHandler, 1, &evt, nullptr, &g_handlerRef);
    }
    EventHotKeyID id;
    id.signature = 'qtmx';
    id.id = 1;
    return RegisterEventHotKey(static_cast<UInt32>(code), controlKey, id, GetApplicationEventTarget(), 0, &g_hotKeyRef) == noErr;
}

void GlobalHotkey::unregisterKey() {
    if (g_hotKeyRef) { UnregisterEventHotKey(g_hotKeyRef); g_hotKeyRef = nullptr; }
}

#else  // Windows/Linux: vorerst nicht implementiert (Feature dort deaktiviert).

GlobalHotkey::GlobalHotkey(QObject *parent) : QObject(parent) {}
GlobalHotkey::~GlobalHotkey() = default;
QuakeKeyboard GlobalHotkey::keyboard() const { return {}; }
bool GlobalHotkey::registerKey(int) { return false; }
void GlobalHotkey::unregisterKey() {}

#endif

void GlobalHotkey::readKey() {
    m_key = quakeKeyFor(keyboard());
    m_keyRead = true;
}

QString GlobalHotkey::keyName() {
    if (!m_keyRead) readKey();
    return m_key.name;
}

void GlobalHotkey::apply() {
    if (m_enabled) unregisterKey();
    m_enabled = m_wanted && registerKey(m_key.code);
    const bool failed = m_wanted && !m_enabled;
    if (failed == m_failed) return;
    m_failed = failed;
    emit failedChanged();
}

bool GlobalHotkey::setEnabled(bool on) {
    if (on == m_enabled && on == m_wanted) return true;
    m_wanted = on;
    if (!m_keyRead) readKey();
    apply();
    return m_enabled == on;
}

void GlobalHotkey::refresh() {
    const QuakeKey old = m_key;
    const bool known = m_keyRead;
    readKey();
    // Auch nach einem Fehlschlag neu versuchen: Die Kombination kann inzwischen frei sein.
    if (m_wanted && (old.code != m_key.code || !m_enabled)) apply();
    if (known && old.name != m_key.name) emit keyChanged();
}

} // namespace qtmux
