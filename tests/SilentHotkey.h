#pragma once

#include "GlobalHotkey.h"

/// Der globale Hotkey ohne System: Tests melden so nie eine echte Taste an und geben Tastatur und Antwort selbst vor.
class SilentHotkey : public qtmux::GlobalHotkey {
public:
    qtmux::QuakeKeyboard board{true, {{0x0A, QStringLiteral("^")}, {0x32, QStringLiteral("<")}}};   // deutsch, ISO
    bool accepts = true;
    QList<int> registered;   ///< gerade angemeldete Tastencodes
    int attempts = 0;

protected:
    qtmux::QuakeKeyboard keyboard() const override { return board; }
    bool registerKey(int code) override
    {
        ++attempts;
        if (accepts) registered << code;
        return accepts;
    }
    void unregisterKey() override { registered.clear(); }
};
