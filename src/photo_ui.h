/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

// Included by window.cpp. Only the file chosen here is decoded. All images
// received from the service are 96x96 RGB, without a file name or metadata.
static void draw_photo(QPainter &g, const QRectF &r, const QImage &img, const QString &name, const QFont &font, bool up = true)
{
    g.save();
    g.setRenderHint(QPainter::Antialiasing);
    if (!img.isNull()) {
        QPainterPath circle;
        circle.addEllipse(r);
        g.setClipPath(circle, Qt::IntersectClip);
        g.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!up) g.setOpacity(.58);
        g.drawImage(r, img);
    } else {
        g.setPen(Qt::NoPen), g.setBrush(up ? look::face : look::raised), g.drawEllipse(r);
        g.setPen(up ? look::text : look::faint), g.setFont(font);
        QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, name);
        g.drawText(r, Qt::AlignCenter, name.left(letters.toNextBoundary()).toUpper());
    }
    g.restore();
}

class Avatar : public QAbstractButton {
public:
    QImage image;
    QString name;
    bool edit, up = true;
    explicit Avatar(int side, bool editable = false) : edit(editable)
    {
        setFixedSize(side, side);
        if (edit) {
            setToolTip(T("Edit profile photo", "Editar foto do perfil")), setAccessibleName(toolTip());
            setCursor(Qt::PointingHandCursor), setFocusPolicy(Qt::TabFocus);
        } else setFocusPolicy(Qt::NoFocus), setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void showPeer(Service *s, const QJsonObject &o)
    {
        image = s->photo(o), name = o["name"].toString(), up = edit || o["up"].toBool();
        if (name.isEmpty()) name = o["ip"].toString();
        update();
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        bool hot = underMouse() || hasFocus();
        draw_photo(g, rect(), image, name, sized(font(), 1, true), up);
        if (edit && (image.isNull() || hot)) {
            QPointF c(width() - 6, height() - 6);
            g.setPen(QPen(look::back, 2)), g.setBrush(hot ? look::bright : look::text), g.drawEllipse(c, 6.7, 6.7);
            g.setPen(QPen(look::back, 1.5, Qt::SolidLine, Qt::RoundCap));
            g.drawLine(c - QPointF(2.5, 0), c + QPointF(2.5, 0)), g.drawLine(c - QPointF(0, 2.5), c + QPointF(0, 2.5));
        }
    }
};

static bool photo_size(qint64 w, qint64 h)
{
    return w > 0 && h > 0 && w <= 32768 && h <= 32768 && w * h <= 64000000;
}

#ifdef Q_OS_WIN
// The small static build of Qt has PNG and BMP. Use the Windows JPEG
// decoder for camera photos, including their EXIF orientation.
static QImage jpeg_photo(const QString &path)
{
    using Microsoft::WRL::ComPtr;
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    auto done = qScopeGuard([&] { if (SUCCEEDED(init)) CoUninitialize(); });
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> file;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT w, h;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &file)) ||
        FAILED(file->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !photo_size(w, h)) return {};
    ComPtr<IWICMetadataQueryReader> meta;
    int orientation = 1;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&meta))) {
        PROPVARIANT v{};
        if (SUCCEEDED(meta->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) orientation = v.uiVal;
        PropVariantClear(&v);
    }
    IWICBitmapSource *src = frame.Get();
    ComPtr<IWICBitmapScaler> scale;
    if (qMax(w, h) > 2048) {
        QSize sz = QSize(int(w), int(h)).scaled(2048, 2048, Qt::KeepAspectRatio);
        w = qMax(1, sz.width()), h = qMax(1, sz.height());
        if (FAILED(factory->CreateBitmapScaler(&scale)) || FAILED(scale->Initialize(src, w, h, WICBitmapInterpolationModeFant))) return {};
        src = scale.Get();
    }
    ComPtr<IWICFormatConverter> convert;
    QImage img(int(w), int(h), QImage::Format_RGB32);
    if (img.isNull() || FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(src, GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(convert->CopyPixels(nullptr, w * 4, w * h * 4, img.bits()))) return {};
    QTransform t;
    switch (orientation) {
    case 2: t.scale(-1, 1); break;
    case 3: t.rotate(180); break;
    case 4: t.scale(1, -1); break;
    case 5: t.rotate(90).scale(1, -1); break;
    case 6: t.rotate(90); break;
    case 7: t.rotate(90).scale(-1, 1); break;
    case 8: t.rotate(-90); break;
    }
    return img.transformed(t);
}
#endif

static QImage read_photo(const QString &path)
{
    QFileInfo f(path);
    if (!f.isFile() || f.size() > 32 * 1024 * 1024) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QByteArray header = file.peek(8);
    QByteArray type;
    if (header.startsWith("\xff\xd8")) {
#ifdef Q_OS_WIN
        return jpeg_photo(QDir::toNativeSeparators(path));
#else
        type = "jpeg";
#endif
    } else if (header.startsWith("\x89PNG")) type = "png";
    else if (header.startsWith("BM")) type = "bmp";
    else return {};
    QImageReader reader(&file, type);
    reader.setAutoDetectImageFormat(false), reader.setAutoTransform(true);
    QSize size = reader.size();
    if (!photo_size(size.width(), size.height())) return {};
    if (qMax(size.width(), size.height()) > 2048)
        reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    return reader.read();
}

class PhotoCrop : public QWidget {
public:
    QImage image;
    QString name;
    QPointF center, last;
    double zoom = 1;
    PhotoCrop() { setFixedSize(184, 184); }
    double side() const { return qMin(image.width(), image.height()) / zoom; }
    void moveTo(QPointF pos)
    {
        double r = side() / 2;
        center = {qBound(r, pos.x(), image.width() - r), qBound(r, pos.y(), image.height() - r)};
        update();
    }
    void set(const QImage &img)
    {
        image = img, zoom = 1;
        moveTo(QPointF(img.width() / 2., img.height() / 2.));
        setCursor(img.isNull() ? Qt::ArrowCursor : Qt::OpenHandCursor);
    }
    QImage cropped(int size) const
    {
        if (image.isNull()) return {};
        int n = qMax(1, qRound(side()));
        int x = qBound(0, qRound(center.x() - n * .5), image.width() - n);
        int y = qBound(0, qRound(center.y() - n * .5), image.height() - n);
        return image.copy(x, y, n, n).scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    QByteArray pixels() const
    {
        // Even the corners outside the circular preview stay on this PC.
        QImage out(PHOTO_SIDE, PHOTO_SIDE, QImage::Format_RGB32);
        out.fill(look::of(look::R_raised, true)); // the friends see this one
        QPainter g(&out);
        draw_photo(g, out.rect(), cropped(PHOTO_SIDE), {}, font());
        g.end();
        QImage rgb = out.convertToFormat(QImage::Format_RGB888);
        return QByteArray(reinterpret_cast<const char *>(rgb.constBits()), PHOTO_BYTES);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen), g.setBrush(look::raised), g.drawEllipse(rect());
        draw_photo(g, rect(), cropped(qRound(width() * devicePixelRatioF())), name, sized(font(), 4, true));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && !image.isNull()) last = e->position(), setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton) moveTo(center + (last - e->position()) * (side() / width())), last = e->position();
    }
    void mouseReleaseEvent(QMouseEvent *) override { if (!image.isNull()) setCursor(Qt::OpenHandCursor); }
};

static void fit_to(QWidget *w);
class PhotoDialog : public QDialog {
public:
    Service *s;
    PhotoCrop *crop = new PhotoCrop;
    QSlider *zoom = new QSlider(Qt::Horizontal);
    QPushButton *choose = button(T("Choose photo…", "Escolher foto…"));
    QPushButton *remove = button(T("Remove", "Remover"));
    QPushButton *save = button(T("Save", "Salvar"), true);
    QLabel *msg = label("", look::trouble, .95);
    bool changed = false, saving = false;
    static void edit(Service *s, QWidget *parent)
    {
        auto *d = new PhotoDialog(s, parent);
        d->setAttribute(Qt::WA_DeleteOnClose), d->open();
    }
    PhotoDialog(Service *sv, QWidget *parent) : QDialog(parent), s(sv)
    {
        setWindowTitle(T("Profile photo", "Foto do perfil"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(20, 20, 20, 20), v->setSpacing(12);
        v->addWidget(crop, 0, Qt::AlignHCenter);
        auto *z = new QHBoxLayout;
        zoom->setRange(100, 400), zoom->setAccessibleName("Zoom");
        z->addWidget(label("−", look::soft)), z->addWidget(zoom, 1), z->addWidget(label("+", look::soft));
        z->setContentsMargins(27, 0, 27, 0), v->addLayout(z);
        auto *pick = new QHBoxLayout;
        pick->addWidget(choose, 1), pick->addWidget(remove), v->addLayout(pick);
        auto *hint = label(T("Drag to position your photo. Friends in all your networks will see this crop.",
                             "Arraste para ajustar a foto. Os amigos de todas as suas redes verão este recorte."), look::soft, .94);
        hint->setAlignment(Qt::AlignCenter), v->addWidget(hint);
        msg->hide(), v->addWidget(msg);
        auto *h = new QHBoxLayout;
        auto *cancel = button(T("Cancel", "Cancelar"));
        h->addWidget(cancel, 1), h->addWidget(save, 1), v->addLayout(h);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(choose, &QPushButton::clicked, this, [this] {
            auto *d = new QFileDialog(this, T("Choose a photo", "Escolher uma foto"),
                                      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                      T("Images (*.jpg *.jpeg *.png *.bmp)", "Imagens (*.jpg *.jpeg *.png *.bmp)"));
            d->setAttribute(Qt::WA_DeleteOnClose), d->setFileMode(QFileDialog::ExistingFile);
            connect(d, &QFileDialog::fileSelected, this, &PhotoDialog::load);
            d->open();
        });
        connect(remove, &QPushButton::clicked, this, [this] { setImage({}); });
        connect(zoom, &QSlider::valueChanged, this, [this](int value) {
            crop->zoom = value / 100., crop->moveTo(crop->center);
            if (value != 100) changed = true;
            buttons();
        });
        connect(save, &QPushButton::clicked, this, [this] {
            saving = true, buttons();
            s->send(crop->image.isNull() ? QString("photo clear") : "photo set " + QString::fromLatin1(crop->pixels().toHex()),
                    [d = QPointer<PhotoDialog>(this)](const QString &err) {
                if (!d) return;
                if (err.isEmpty()) return d->accept();
                d->saving = false, d->buttons();
                d->error(T("Could not save your photo.", "Não foi possível salvar a foto."));
            });
        });
        connect(s, &Service::changed, this, [this] {
            if (!s->alive) reject();
            else if (!changed) refresh();
        });
        connect(s, &Service::photoReady, this, [this] { if (!changed) refresh(); });
        refresh(), resize(350, 10), fit_to(this), choose->setFocus();
    }
    void refresh()
    {
        crop->name = s->now["name"].toString();
        QImage current = s->photo(s->now);
        if (current.cacheKey() != crop->image.cacheKey()) crop->set(current), zoom->setValue(100);
        buttons();
    }
    void buttons()
    {
        choose->setEnabled(!saving), save->setEnabled(changed && !saving);
        remove->setEnabled(!saving && !crop->image.isNull()), zoom->setEnabled(remove->isEnabled());
        crop->setEnabled(changed && !saving);
    }
    void setImage(const QImage &img)
    {
        changed = true, crop->set(img), zoom->setValue(100), msg->hide(), buttons(), fit_to(this);
    }
    void error(const QString &why) { msg->setText(why), msg->show(), fit_to(this); }
    void load(const QString &path)
    {
        QImage img = read_photo(path);
        if (img.isNull()) return error(T("Choose a valid JPG, PNG or BMP up to 32 MB and 64 megapixels.",
                                         "Escolha um JPG, PNG ou BMP válido de até 32 MB e 64 megapixels."));
        setImage(img);
    }
};
