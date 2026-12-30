#pragma once

#include <QHash>
#include <QObject>
#include <QString>

namespace qtmux {

/// Was die Tastenwahl vom System wissen muss.
struct QuakeKeyboard {
    bool iso = false;             ///< Bauart mit einer Taste mehr neben dem linken Umschalter (ISO)
    QHash<int, QString> keys;     ///< Tastencode → Zeichen ohne Umschalttaste; eine Tottaste steht mit ihrem Akzent da
};
struct QuakeKey {
    int code = -1;
    QString name;                 ///< Zeichen der Taste; leer, wenn das System keines nennt
};
/// Welche Taste mit Control das Fenster holt. Regeln in dieser Folge:
/// 1. „^“ oder „`“ auf der Taste links neben der 1, sonst auf ihrer Tauschpartnerin neben dem linken Umschalter (nur ISO).
/// 2. „`“, sonst „^“ auf einer anderen Taste der Belegung.
/// 3. Rückfall: die Taste links neben der 1 mit dem Zeichen, das sie wirklich trägt.
/// 🔑 Eine ISO-Tastatur meldet links neben der 1 den Code 0x0A und neben dem Umschalter 0x32; auf einer ANSI-Tastatur gibt
/// es nur 0x32, und die liegt links neben der 1.
QuakeKey quakeKeyFor(const QuakeKeyboard &kb);

/// Systemweiter (globaler) Hotkey für den Quake-Modus: blendet das Fenster auch
/// dann ein/aus, wenn QTmux nicht im Vordergrund ist. Plattform-spezifisch:
/// macOS via Carbon `RegisterEventHotKey` (funktioniert ohne Bedienungshilfen-Rechte),
/// Windows/Linux vorerst Stub (Feature dort deaktiviert). Taste: `quakeKeyFor`.
class GlobalHotkey : public QObject {
    Q_OBJECT
    /// Zeichen der Taste, die mit Control gilt; leer auf Plattformen ohne diesen Hotkey.
    Q_PROPERTY(QString keyName READ keyName NOTIFY keyChanged)
    /// Eingeschaltet, aber das System hat die Kombination nicht angenommen.
    Q_PROPERTY(bool failed READ failed NOTIFY failedChanged)
public:
    explicit GlobalHotkey(QObject *parent = nullptr);
    ~GlobalHotkey() override;

    bool isEnabled() const { return m_enabled; }
    QString keyName();
    bool failed() const { return m_failed; }
    /// Hotkey (de)registrieren. Gibt true zurück, wenn der Zielzustand erreicht wurde
    /// (auf nicht unterstützten Plattformen liefert true nur für `false`).
    Q_INVOKABLE bool setEnabled(bool on);
    /// Tastatur neu lesen und, falls nötig, auf die andere Taste ummelden. Läuft von selbst, wenn die Belegung wechselt;
    /// den Wechsel der Tastatur meldet macOS nicht, darum ruft ihn das Fenster auch beim Aktivwerden.
    Q_INVOKABLE void refresh();

signals:
    /// Der globale Hotkey wurde gedrückt (im GUI-Thread zugestellt).
    void activated();
    void keyChanged();
    void failedChanged();

protected:
    // Die drei Berührungen mit dem System; Tests setzen eigene ein und melden so nie eine echte Taste an.
    virtual QuakeKeyboard keyboard() const;
    virtual bool registerKey(int code);
    virtual void unregisterKey();

private:
    void readKey();
    void apply();

    QuakeKey m_key;
    bool m_keyRead = false;
    bool m_wanted = false;
    bool m_enabled = false;
    bool m_failed = false;
};

} // namespace qtmux
