// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: a window comes to the front, with what is open over it.
#pragma once

// On Wayland only a new surface comes to the front, so the window is hidden and
// shown again. That takes the dialogs over it from the screen too, while Qt
// still waits for them: the window below did not react to anything, not even to
// its close button. They are hidden first and shown again after it.
static void to_front(QWidget *w)
{
    if (QWidget *menu = QApplication::activePopupWidget()) menu->close();
    QWidgetList over{w};
    bool files = false; // the file dialog of the desktop stays by itself, and asking for another one would lose its place
    for (int i = 0; i < over.size(); i++)
        for (QWidget *t : QApplication::topLevelWidgets()) {
            if (!t->isVisible() || t->windowType() != Qt::Dialog || !t->parentWidget() || t->parentWidget()->window() != over[i] || over.contains(t)) continue;
            over << t, files |= qobject_cast<QFileDialog *>(t) != nullptr;
        }
    if (!files) {
        QSet<QWidget *> waits;
        for (int i = int(over.size()); i-- > 0; over[i]->hide()) if (over[i]->isModal()) waits << over[i];
        for (QWidget *t : over) if (auto *d = qobject_cast<QDialog *>(t); d && waits.contains(t)) d->open(); else t->show();
    }
    over.last()->raise(), over.last()->activateWindow();
}
