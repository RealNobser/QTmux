// Agenten-Attrappe für tst_mcphttp (Umstiegs-Skript): tut nichts und endet nach der
// genannten Zahl von Sekunden. Ein eigenes Programm, weil macOS die Umgebung seiner
// Systemprogramme (/bin/sleep, /bin/sh) über `ps` nicht herausgibt — genau die liest das
// Skript aber, um einen Agenten seiner QTmux-Sitzung zuzuordnen. Unter Windows liest die
// .ps1-Fassung die Umgebung aus dem Prozessspeicher; ein eigenes Programm hält auch dort
// Startzeit und Umgebung unter der Kontrolle des Tests.
#include <chrono>
#include <cstdlib>
#include <thread>

int main(int argc, char **argv) {
    const int seconds = argc > 1 ? std::atoi(argv[1]) : 60;
    std::this_thread::sleep_for(std::chrono::seconds(seconds > 0 ? seconds : 60));
    return 0;
}
