#pragma once

#include "SavedView.h"

/// Ablage der gespeicherten Sichten (QTMUX-210): eine Datei je Sicht in einem Ordner des Profils.
namespace qtmux::savedview {

/// Mehr Sichten legt QTmux nicht an, und so viele Dateien liest das Auflisten höchstens (es liest jede ganz).
inline constexpr int kMaxViews = 200;

struct StoreResult {
    enum class Error {
        None,
        NotFound,
        BadName,         ///< der Dateiname ist keine Kennung
        NotRegular,      ///< Verzeichnis, FIFO, Gerät, Verweis
        Unreadable,      ///< zu groß oder nicht zu öffnen
        BadContent,      ///< `view` sagt, was daran nicht stimmt
        WrongId,         ///< in der Datei steht eine andere Kennung als im Namen
        PartlyReadable,  ///< Umbenennen schriebe die Datei neu und verlöre, was `view.omitted` nennt
        TooManyViews,
        BadRequest,      ///< unzulässiger Name oder eine Sicht, die sich nicht schreiben lässt
        WriteFailed
    };
    Error error = Error::None;
    QString message;     ///< Satz für den Menschen; leer bei Erfolg
    Result view;         ///< Ergebnis des Formats, soweit es so weit kam
    bool ok() const { return error == Error::None; }
};

/// Eine Zeile der Liste.
struct ViewInfo {
    QString fileName;    ///< Name im Ordner, für `remove`
    StoreResult status;  ///< nicht `ok`: Die Datei ist nicht lesbar, die Felder darunter sind leer
    QString id;
    QString name;
    qint64 createdMs = 0;
    QString installation;
    int windows = 0;
    int sessions = 0;
    bool hasHistory = false;
};

struct ViewList {
    QList<ViewInfo> views;   ///< neueste zuerst, nicht lesbare am Ende
    int skipped = 0;         ///< Dateien über `kMaxViews` hinaus, nicht gelesen
};

/// 🔑 Eine Datei, die sich nicht lesen lässt, wird nie überschrieben und nur gelöscht, wenn der Aufrufer genau sie
/// nennt. Der Dateiname entsteht allein aus der geprüften Kennung (`isId`).
class SavedViewStore {
public:
    explicit SavedViewStore(const QString &folder) : m_folder(folder) {}

    /// Ordner des laufenden Profils, neben `hierarchy.json`.
    static QString profileFolder();
    /// Dateiname zu einer Kennung; leer, wenn sie keine ist.
    static QString fileNameFor(const QString &id);

    QString folder() const { return m_folder; }

    ViewList list() const;
    /// Bei einem Fehler bleibt `*out` unverändert.
    StoreResult load(const QString &id, SavedView *out) const;
    /// Legt an oder ersetzt die lesbare Sicht mit derselben Kennung. Atomar, nur für den Benutzer lesbar. Was dabei
    /// wegfiel, steht auch bei Erfolg in `view.omitted`.
    StoreResult save(const SavedView &view) const;
    /// Ändert nur den Namen. Eine Datei, aus der beim Lesen etwas wegfiel, bleibt, wie sie ist.
    StoreResult rename(const QString &id, const QString &name) const;
    /// Löscht genau diese Datei (`ViewInfo::fileName`), auch eine nicht lesbare; ein Verzeichnis nie.
    StoreResult remove(const QString &fileName) const;

private:
    QString pathOf(const QString &fileName) const;
    StoreResult read(const QString &fileName, SavedView *out) const;

    QString m_folder;
};

}  // namespace qtmux::savedview
