#pragma once

#include <QByteArray>
#include <QString>

namespace qtmux {

/// Die Zeile, die gerade eingegeben wird, mitgeführt für die Erkennung eines Agentenstarts
/// (`Session::observeInput`). Gui-frei und rein.
///
/// 🔑 Hier geht alles hindurch, was der Mensch tippt. Darum hält sie so wenig wie möglich: eine
/// feste Längengrenze und nichts, solange das Terminal Eingaben verbirgt (Passwortabfrage). Fällt die
/// Zeile weg, wird dieser Puffer überschrieben statt nur freigegeben. Das gilt nur für ihn: Kopien auf
/// dem Weg ins Terminal (Schreibpuffer des PTY) und in der Erkennung überschreibt niemand.
class TypedLine {
public:
    /// Weit über jeder getippten Startzeile. Darüber gilt die Zeile nicht mehr als Agentenstart: Eine
    /// abgeschnittene Zeile wäre beim Wiederherstellen eine andere.
    static constexpr qsizetype kMaxLength = 8192;

    enum class Step { Editing, Submitted };

    ~TypedLine() { discard(); }

    /// Ein Zeichen der Eingabe. `Submitted` bei Enter; `text()` ist dann die ganze Zeile, bis der
    /// Aufrufer `discard` ruft.
    Step input(char c);
    /// Leer, wenn die Zeile zu lang war.
    const QString &text() const { return m_text; }
    /// Verwirft die Zeile und überschreibt sie dabei.
    void discard();

private:
    QString m_text;
    bool m_tooLong = false;   ///< bis zum Ende der Zeile nichts mehr mitführen
};

}  // namespace qtmux
