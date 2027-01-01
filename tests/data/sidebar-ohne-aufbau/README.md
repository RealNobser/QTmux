# Referenz: Seitenleiste ohne Aufbau

Kopien aus `9953b8b` (Stand vor QTMUX-168). `test_overviewmain`
(`withoutStructureTheSidebarIsUnchanged`) zeichnet sie und die heutige Leiste im selben Prozess mit
denselben Daten und vergleicht jedes Pixel: Ohne Familie und Projekt ändert der Aufbau kein Bild.

Wer die Leiste **absichtlich** für alle ändert, zieht die Referenz im selben Commit nach und nennt
den Grund. Sonst werden diese Dateien nicht bearbeitet.

Nachgezogen:

- QTMUX-257: Das Zeichen zum Auf- und Zuklappen einer Gruppe ist gezeichnet und größer (`FoldTriangle`), auch ohne
  Aufbau.
