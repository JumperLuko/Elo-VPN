// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: in Settings, General, how the windows look. Included by window.cpp.
#pragma once

// light or dark, and as the programs of which desktop, in one line
class LookRow : public QWidget {
public:
    Choice *theme = new Choice, *manner = new Choice;
    LookRow()
    {
        auto *h = new QHBoxLayout(this);
        auto *l = label(T("Look", "Aparência"), look::text, 1, true);
        l->setWordWrap(false), h->setContentsMargins(0, 0, 0, 0), h->setSpacing(8), h->addWidget(l), h->addStretch();
        theme->addItem(T("System", "Sistema"), ""), theme->addItem(T("Light", "Claro"), "light"), theme->addItem(T("Dark", "Escuro"), "dark");
        manner->addItem(T("Automatic", "Automático"), ""), manner->addItem("GNOME", "gnome"), manner->addItem("Plasma", "plasma");
        put(theme, "look/theme", T("Light or dark. System: as your desktop, also its accent colour.", "Claro ou escuro. Sistema: como o seu ambiente, também na cor de destaque."));
        put(manner, "look/manner", T("As the programs of which desktop. Automatic: of the one in use.", "Como os programas de qual ambiente. Automático: do que está em uso."));
        h->addWidget(theme), h->addWidget(manner);
    }

private:
    void put(Choice *c, const QString &key, const QString &what)
    {
        c->setSizeAdjustPolicy(QComboBox::AdjustToContents), c->setFixedHeight(32), c->setToolTip(what), c->setAccessibleName(what), c->setCurrentIndex(qMax(0, c->findData(look::file().value(key).toString())));
        connect(c, &QComboBox::activated, this, [c, key] { look::file().setValue(key, c->currentData()), look::wear(); });
    }
};
