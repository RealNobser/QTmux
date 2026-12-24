#pragma once

#include <QList>
#include <QtGlobal>

namespace qtmux {

/// Drossel für die Ansagen des Vorleseprogramms (QTMUX-204): höchstens eine je fünf Sekunden und
/// nur, wenn eine Zahl STEIGT. Rein, ohne Uhr und Timer; die Zeit kommt als Argument (monoton).
///
/// 🔑 Ein Anstieg in der Sperrzeit geht nicht verloren: Er wird nachgeholt, sobald sie um ist
/// (`retryInMs` sagt wann), sofern die Zahl dann noch über ihrem Bezug liegt. Bezug ist der zuletzt
/// angesagte Stand oder, wenn sie seither gesunken ist, der tiefste danach: von 2 auf 1 und wieder
/// auf 2 ist ein Anstieg. Steigen mehrere, kommen sie nacheinander, die mit dem kleineren Index
/// zuerst; der Aufrufer legt die Zähler darum in der Reihenfolge ihrer Dringlichkeit hinein. Steigt
/// der dringlichste alle fünf Sekunden, warten die anderen so lange: Dringlichkeit geht vor.
/// Springt die Uhr zurück, beginnt die Sperrzeit neu, sie dauert also nie länger als fünf Sekunden.
class AnnounceThrottle {
public:
    static constexpr qint64 kIntervalMs = 5000;

    struct Result {
        int index = -1;          ///< diese Zahl jetzt ansagen (-1 = nichts)
        qint64 retryInMs = -1;   ///< nach dieser Zeit mit denselben Werten erneut fragen (-1 = nein)
    };

    /// Neuer Stand. Der erste Aufruf (und jeder mit anderer Anzahl) setzt nur den Bezug: Was beim
    /// Start schon da ist, ist nicht gestiegen.
    Result update(qint64 nowMs, const QList<int> &values)
    {
        if (values.size() != m_known.size()) {
            m_known = values;
            return {};
        }
        QList<int> risen;
        for (int i = 0; i < int(values.size()); ++i) {
            if (values.at(i) > m_known.at(i)) risen.append(i);
            else m_known[i] = values.at(i);      // Sinken senkt den Bezug, ohne Ansage
        }
        Result r;
        if (risen.isEmpty()) return r;
        if (nowMs < m_lastMs) m_lastMs = nowMs;
        const qint64 wait = m_spoken ? m_lastMs + kIntervalMs - nowMs : 0;
        if (wait > 0) {
            r.retryInMs = wait;
            return r;
        }
        r.index = risen.constFirst();
        m_known[r.index] = values.at(r.index);
        m_spoken = true;
        m_lastMs = nowMs;
        if (risen.size() > 1) r.retryInMs = kIntervalMs;
        return r;
    }

private:
    QList<int> m_known;
    bool m_spoken = false;
    qint64 m_lastMs = 0;
};

} // namespace qtmux
