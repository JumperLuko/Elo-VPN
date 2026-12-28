/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

// Included by window.cpp. No timers or devices belong to this widget.
class CallBar : public QFrame {
public:
    VoiceCall *voice;
    QString peer;
    QLabel *state = label("", look::text, .96, true);
    QLabel *error = label("", look::trouble, .88);
    Glyph *mic = new Glyph(Glyph::Mic, T("Mute microphone", "Silenciar microfone"));
    Glyph *speaker = new Glyph(Glyph::Speaker, T("Mute sound", "Silenciar som"));
    Glyph *options = new Glyph(Glyph::Tune, T("Audio settings", "Configurar áudio"));
    QPushButton *accept = button(T("Answer", "Atender"), true, true);
    QPushButton *end = button("", false, true);
    QPushButton *hold = button(T("Hold to talk", "Segure para falar"), false, true);
    CallBar(VoiceCall *call, const QString &id) : voice(call), peer(id)
    {
        setObjectName("call");
        setStyleSheet("QFrame#call { background: #212327; border-radius: 10px; }");
        auto *layout = new QVBoxLayout(this);
        auto *row = new QHBoxLayout;
        layout->setContentsMargins(9, 6, 9, 6), layout->setSpacing(4);
        layout->addLayout(row), layout->addWidget(error), layout->addWidget(hold);
        row->setSpacing(4), row->addWidget(state, 1), row->addWidget(mic), row->addWidget(speaker);
        row->addWidget(options), row->addWidget(accept), row->addWidget(end);
        for (Glyph *g : {mic, speaker, options}) g->setFocusPolicy(Qt::TabFocus);
        mic->setCheckable(true), speaker->setCheckable(true);
        hold->setStyleSheet("QPushButton:pressed { background: #386551; }");
        end->setStyleSheet("QPushButton { color: #ffb7b8; background: #4e2c32; padding: 5px 9px; } QPushButton:hover { background: #67343c; }");
        connect(accept, &QPushButton::clicked, voice, &VoiceCall::answer);
        connect(end, &QPushButton::clicked, voice, &VoiceCall::end);
        connect(mic, &QAbstractButton::clicked, this, [this](bool on) { voice->muted = on, voice->levels(), fill(); });
        connect(speaker, &QAbstractButton::clicked, this, [this](bool on) { voice->deaf = on, voice->levels(), fill(); });
        connect(hold, &QPushButton::pressed, this, [this] { voice->hold(true); });
        connect(hold, &QPushButton::released, this, [this] { voice->hold(false); });
        connect(options, &QAbstractButton::clicked, this, &CallBar::settings);
        connect(voice, &VoiceCall::changed, this, &CallBar::fill);
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState st) {
            if (st != Qt::ApplicationActive && voice->peer == peer) voice->hold(false);
        });
        fill();
    }
    void hideEvent(QHideEvent *e) override
    {
        if (voice->peer == peer) voice->hold(false);
        QFrame::hideEvent(e);
    }
    void fill()
    {
        setVisible(voice->peer == peer);
        if (voice->peer != peer) return;
        state->setText(voice->summary());
        bool active = voice->live();
        accept->setVisible(voice->incoming());
        end->setText(voice->incoming() ? T("Decline", "Recusar") : active ? T("Hang up", "Desligar") : T("Cancel", "Cancelar"));
        for (Glyph *g : {mic, speaker, options}) g->setVisible(active);
        mic->setChecked(voice->muted), speaker->setChecked(voice->deaf);
        mic->setToolTip(voice->muted ? T("Unmute microphone", "Ativar microfone") : T("Mute microphone", "Silenciar microfone"));
        speaker->setToolTip(voice->deaf ? T("Unmute sound", "Ativar som") : T("Mute sound", "Silenciar som"));
        mic->setAccessibleName(mic->toolTip()), speaker->setAccessibleName(speaker->toolTip());
        hold->setVisible(active && voice->push), hold->setEnabled(!voice->muted && voice->inputOk);
        error->setVisible(active && (!voice->inputOk || !voice->outputOk));
        error->setText(!voice->inputOk ? T("Microphone unavailable. Check audio settings.", "Microfone indisponível. Confira o áudio.")
                                       : T("Output unavailable. Check audio settings.", "Saída indisponível. Confira o áudio."));
    }
    void settings()
    {
        auto *v = voice;
        if (!v->audio) return;
        auto *d = new QDialog(this);
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle(T("Call audio", "Áudio da chamada"));
        auto *box = new QVBoxLayout(d);
        box->setContentsMargins(18, 18, 18, 16), box->setSpacing(10);
        for (bool input : {true, false}) {
            QString title = input ? T("Microphone", "Microfone") : T("Speakers or headphones", "Alto-falantes ou fones");
            auto *pick = new Choice;
            pick->setAccessibleName(title);
            pick->addItem(T("System default", "Padrão do sistema"), QByteArray());
            for (const auto &dev : v->audio->devices(input))
                pick->addItem(QString::fromStdString(dev.name), QByteArray::fromStdString(dev.id));
            int current = pick->findData(v->device(input));
            if (current < 0) pick->setPlaceholderText(T("Device unavailable", "Dispositivo indisponível"));
            pick->setCurrentIndex(current);
            box->addWidget(label(title, look::soft)), box->addWidget(pick);
            connect(pick, &QComboBox::activated, d, [v, pick, input](int) { v->select(input, pick->currentData().toByteArray()); });
        }
        auto *level = new QSlider(Qt::Horizontal);
        auto *vol = label("", look::soft);
        auto showVolume = [vol](int n) { vol->setText(QString("Volume  ·  %1%").arg(n)); };
        level->setAccessibleName("Volume"), level->setRange(0, 100), level->setValue(v->volume), showVolume(v->volume);
        box->addWidget(vol), box->addWidget(level);
        connect(level, &QSlider::valueChanged, d, [v, showVolume](int n) { v->setVolume(n), showVolume(n); });
        auto *push = new QCheckBox(T("Hold button to talk", "Segurar botão para falar"));
        push->setChecked(v->push), box->addWidget(push);
        connect(push, &QCheckBox::toggled, v, &VoiceCall::setPush);
        auto *quiet = new QCheckBox(T("Reduce the noise around me", "Reduzir o ruído em volta"));
        quiet->setChecked(v->quiet), box->addWidget(quiet);
        connect(quiet, &QCheckBox::toggled, v, &VoiceCall::setQuiet);
        box->addWidget(label(T("Use headphones to prevent echo.", "Use fones de ouvido para evitar eco."), look::soft, .91));
        auto *done = button(T("Done", "Pronto"), true);
        box->addWidget(done);
        connect(done, &QPushButton::clicked, d, &QDialog::accept);
        connect(v, &VoiceCall::changed, d, [d, v] { if (!v->live()) d->reject(); });
        d->resize(340, 10), d->open();
    }
};
