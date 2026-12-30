#pragma once

#include "ITerminalBackend.h"

/// Ein Backend ohne Programm: Was ankommt, gibt der Test vor; was hinausgeht, steht in `written`. Der Betrieb des Terminals ist
/// daran auf keinem System lesbar, so wie an einem echten Terminal unter Windows.
struct WireBackend : qtmux::ITerminalBackend {
    QByteArray written;
    bool start(int, int) override { setState(qtmux::BackendState::Running); return true; }
    void write(const QByteArray &data) override { written += data; }
    void resize(int, int) override {}
    void terminate() override {}
};
