#pragma once

#include "SftpRunner.h"

#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTemporaryDir>

#include <functional>
#include <memory>
#include <optional>

namespace qtmux {

/// Bilder zwischen diesem Rechner und dem anderen Ende einer SSH-Sitzung (QTMUX-171): eines einfügen,
/// eines zur Vorschau holen. Je Sitzung eine eigene `sftp`-Verbindung, beim ersten Gebrauch geöffnet,
/// nach fünf Minuten Ruhe geschlossen.
///
/// 🔑 Was drüben steht, ist fremd, auch die Antworten des Servers. Deshalb gilt ein Befehl erst als
/// gelungen, wenn das Ergebnis nachgesehen ist, und die Obergrenze beim Holen misst QTmux an der
/// eigenen Datei. Pfade in Befehlen bestehen nur aus Zeichen, die `core/ShellQuote` erlaubt: `sftp`
/// deutet `* ? [ \` und Anführungszeichen selbst.
class RemoteFiles : public QObject {
    Q_OBJECT
public:
    static constexpr qint64 kMaxBytes = 10 * 1024 * 1024;
    /// Unter Windows ist der Ablauf nicht belegt und darum aus.
    static bool supported();

    /// Eine Zeile aus `ls -l`.
    struct Row { QString mode; qint64 size = 0; QString name; QString raw; };
    static QList<Row> parseRows(const QString &listing);
    /// Gehört der Ordner dem Benutzer allein? Aus der Liste seines Inhalts: genau eine Zeile für ihn selbst, und die
    /// mit `drwx------`. Wer einen solchen Ordner auflisten kann, ist sein Eigentümer (oder root). Zwei Zeilen
    /// hieße, dass eine davon ein Dateiname vortäuscht.
    static bool isPrivateFolder(const QList<Row> &rows, const QString &folder);
    /// Welche Dateien drüben aufgeräumt werden dürfen: gewöhnliche mit genau dem eigenen Namensmuster,
    /// zu alt oder überzählig.
    static QStringList expired(const QList<Row> &rows, const QDateTime &now, const QString &keep);
    /// Bildpfad um das Zeichen `index` der Zeile: absolut, mit `~/`, oder relativ zu `dir` (leer = unbekannt, dann
    /// zählen relative nicht). Leer, wenn dort keiner steht oder er ein verbotenes Zeichen enthält.
    static QString imageAt(const QString &line, qsizetype index, const QString &dir);

    explicit RemoteFiles(const SftpRunner::Options &options, QObject *parent = nullptr);
    ~RemoteFiles() override;

    /// Wer beim Verbinden ein Passwort kennt (entsperrter Vault). Gefragt wird je Verbindung neu und nur beim Einfügen: Auf
    /// einen Pfad zu zeigen, soll niemanden anmelden, außer es geht ohne jede Rückfrage (Schlüssel, Agent). Ein
    /// abgelehntes Passwort schickt QTmux nicht noch einmal, bis der Eintrag im Vault neu gespeichert ist: Sonst sperrte ein Server mit
    /// Fehlversuchszähler das Konto. Gemerkt wird davon nur eine Prüfsumme.
    using PasswordSource = std::function<QString(const QString &host, int port, const QString &user)>;
    static void setPasswordSource(PasswordSource source);
    /// Der Mensch hat den Eintrag dieses Ziels neu gespeichert: Es darf wieder versucht werden, auch mit demselben Passwort.
    static void forgetRefusal(const QString &host, int port, const QString &user);
    static void forgetRefusalsForTest();

    QString host() const { return m_options.host; }
    bool isBusy() const { return m_job != Job::None; }
    bool isPasting() const { return m_job == Job::Paste; }

    /// Legt das PNG drüben unter `~/.cache/qtmux/paste/` ab. Endet mit `pasted` oder `pasteFailed`.
    void paste(const QByteArray &png, const QDateTime &now = QDateTime::currentDateTime());
    /// Holt ein Bild für die Vorschau. Endet mit `fetched` oder `fetchFailed`. Falsch, wenn gerade eingefügt wird:
    /// Die Vorschau unterbricht das nie. Nach einer gescheiterten Anmeldung zehn
    /// Minuten lang kein neuer Versuch, damit die Vorschau keine Sperre auslöst.
    bool fetch(const QString &path);
    /// Danach meldet sich der Auftrag nicht mehr.
    void cancel();

    SftpRunner *runnerForTest() { return &m_runner; }
    /// Ruhe bis zum Schließen, Stillstand einer Übertragung, Obergrenze eines Auftrags und des Aufräumens, Dauer gehaltener Bilder.
    /// Zu `keptMs`: `ls -l` nennt die Zeit nur auf die Minute, eine gleich große, eben ersetzte Datei sähe unverändert aus.
    struct Limits { int closeMs = 5 * 60 * 1000, stallMs = 60 * 1000, jobMs = 10 * 60 * 1000, tidyMs = 60 * 1000, keptMs = 30 * 1000; };
    void setLimitsForTest(const Limits &l) { m_limits = l; }
    int keptImages() const { return int(m_kept.size()); }
    bool hasLocalFolder() const { return m_local.has_value(); }

signals:
    void busyChanged();
    void progress(int percent);
    void pasted(const QString &remotePath);
    void fetched(const QString &path, const QByteArray &data);
    void pasteFailed(const QString &error);
    void fetchFailed(const QString &error);

private:
    enum class Job { None, Paste, Fetch };
    using Next = std::function<void(const QString &text)>;
    void begin(Job job);
    bool prepareLocalFolder();
    void connectThen(std::function<void()> next);
    void homeThen(std::function<void()> next);
    void step(const QString &command, Next next, int idleMs = 20000);
    void enterFolder(const QStringList &parts, const QString &at, std::function<void(const QString &)> next);
    void upload(const QString &folder);
    void tidy(const QString &folder, const QString &keep);
    void endTidying();
    void dropOldImages();
    void done();
    void fail(const QString &error);
    QString localFile(const QString &name) const { return m_local ? m_local->filePath(name) : QString(); }

    SftpRunner::Options m_options;
    SftpRunner m_runner;
    std::optional<QTemporaryDir> m_local;   // nur für den Benutzer lesbar; lebt so lange wie eine Übertragung
    Limits m_limits;
    QTimer m_close;               // läuft nur, solange kein Auftrag läuft
    QTimer m_watch, m_hard;
    QTimer m_forget;              // gibt gehaltene Bilder nach ihrer Frist frei
    Job m_job = Job::None;
    quint64 m_serial = 0;         // ein abgebrochener Auftrag erkennt daran, dass er es ist
    QString m_home, m_name;
    QByteArray m_png;
    QDateTime m_now;
    std::function<void()> m_waiting;   // wartet, bis eine abgebrochene Übertragung zurück ist
    struct Kept { QString path, row; QByteArray data; QElapsedTimer age; };
    QList<Kept> m_kept;
};

}  // namespace qtmux
