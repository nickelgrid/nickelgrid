// The on-device Home editor.
//
// A cog sits first in the status bar's icons while Home is showing. Tapping it
// starts editing:
//  - an overlay over Home shows free cells as dashed boxes and takes every
//    tap, so nothing underneath opens;
//  - tap a widget to select it: a heavy outline, a small toolbar (style,
//    options, remove), a corner handle and its size in cells;
//  - tap a free cell to move the selected widget there, or drag it; drag the
//    handle to resize, or tap the handle and then the cell for the new
//    corner. While dragging, only the target outline is redrawn, which suits
//    e-ink;
//  - with nothing selected, tapping a free cell opens the widget picker for
//    that spot;
//  - swiping turns the page, past the last one to a new page; a selected
//    widget comes along, and a tap on a free cell puts it down;
//  - a bar over the tab bar holds Add, Page, Undo and Done.
// Sheets slide over the bottom of the screen: Add (live previews of every
// widget), Style (the widget in each look), Options (each widget's few
// choices, as rows like the ones in Nickel's Settings) and Page (wallpaper, its strength, and
// whether it runs under the bars).
//
// Done (or the cog again) writes home.json and switches the config to it.
// Leaving with nothing changed writes nothing; editing that began from
// Nickel's classic Home and changed nothing puts Nickel's Home back.
//
// Everything is drawn with QPainter at the scale of the mockup (a 536 px wide
// screen), multiplied up to the real width.

#include "common.h"
#include "overlay.h"
#include "bar.h"

// Nickel's own text dialog and keyboard (the one NickelDBus uses too).
QDialog   *(*NHUI_CfmFactory_showTextEditDialog)(const QString &) = nullptr;
void       (*NHUI_TextEditField_ctor)(void *self, QDialog *dlg, int keyboardScript) = nullptr;
QLineEdit *(*NHUI_TextEditField_textEdit)(void *self) = nullptr;
void       (*NHUI_Cfm_setTitle)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_Cfm_setAcceptButtonText)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_Cfm_setRejectButtonText)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_TextEditField_onLoadKeyboard)(void *self, int keyboardScript) = nullptr;

void NHUICog::mouseReleaseEvent(QMouseEvent *ev) {
    ev->accept();
    if (rect().contains(ev->position().toPoint()))
        QTimer::singleShot(0, ed, [e = ed] { e->cogTapped(); });
}

void NHUIEditor::begin() {
    if (editing) return;
    editing = true;
    wasClassic = !home->applied();
    originalConfig = nhui_config_read();
    if (wasClassic)
        home->build(NHUIHome::preset(QStringLiteral("classic")));
    original = home->whole();
    home->setEditing(true);
    undo.clear();
    sel = -1;
    resizeArmed = false;
    overlay = new NHUIOverlay(this);
    bar = new NHUIEditBar(this);
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setActive(true);
    nh_log("editor: editing Home (%s)", wasClassic ? "from Nickel's" : "custom grid");
}

void NHUIEditor::finish() {
    if (!editing) return;
    closeSheet();
    delete overlay;
    overlay = nullptr;
    delete bar;
    bar = nullptr;
    editing = false;
    sel = carried = -1;
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setActive(false);

    home->setEditing(false);
    if (resetting) {
        resetting = false;
        home->reset();
        undo.clear();
        return;
    }
    home->dropEmptyPages();
    if (home->whole() != original) {
        home->save();
    } else if (wasClassic) {
        // Nothing changed: Nickel's Home as it was, and no file written.
        home->unbuild();
    }
    undo.clear();
    home->refresh(true);
    nh_log("editor: done");
}

bool NHUIEditor::sheetOpen() const { return sheet; }

void NHUIEditor::openSheet(int kind, const QPoint &hint) {
    closeSheet();
    if ((kind == 1 || kind == 2) && sel < 0)
        return;
    switch (kind) {
    case 0: sheet = nhui_new_add_sheet(this, hint); break;
    case 1: sheet = nhui_new_style_sheet(this); break;
    case 2: sheet = nhui_new_options_sheet(this); break;
    case 4: sheet = nhui_new_look_sheet(this); break;
    default: sheet = nhui_new_page_sheet(this); break;
    }
    sheet->open();
}

void NHUIEditor::closeSheet() {
    if (sheet) {
        sheet->hide();
        sheet->deleteLater();
        sheet = nullptr;
    }
}

void NHUIEditor::raiseUi() {
    if (overlay) { overlay->raise(); overlay->update(); }
    if (bar) bar->raise();
    if (sheet) sheet->raiseAll();
}

QList<QWidget*> NHUIEditor::uiWidgets() const {
    QList<QWidget*> l;
    if (overlay) l << static_cast<QWidget*>(overlay);
    if (bar) l << static_cast<QWidget*>(bar);
    if (sheet) l << static_cast<QWidget*>(sheet);
    return l;
}

// Nickel replaces Home after a USB connection but keeps the window and its
// status bar, so what this put there has to go with it.
NHUIEditor::~NHUIEditor() {
    for (const QPointer<NHUICog> &c : cogs) delete c.data();
    delete sheet.data();
    delete bar.data();
}

void NHUIEditor::updateUi() {
    raiseUi();
    if (bar) bar->update();
    if (sheet) sheet->update();
}

// Puts a cog before the brightness icon in every status bar in the window.
// Nickel makes a second status bar a moment after Home first shows.
void NHUIEditor::ensureCogs() {
    QWidget *win = window();
    if (!win || win == view) return;
    if (win != watchedWindow) {
        if (watchedWindow) watchedWindow->removeEventFilter(this);
        watchedWindow = win;
        win->installEventFilter(this);
    }
    for (QWidget *sb : win->findChildren<QWidget*>()) {
        if (qstrcmp(sb->metaObject()->className(), "StatusBarView") != 0)
            continue;
        QWidget *icons = sb->findChild<QWidget*>(QStringLiteral("iconContainer"));
        QBoxLayout *layout = icons ? qobject_cast<QBoxLayout*>(icons->layout()) : nullptr;
        if (!layout)
            continue;
        if (NHUICog *old = static_cast<NHUICog*>(icons->findChild<QWidget*>(QStringLiteral("nhuiCog"), Qt::FindDirectChildrenOnly))) {
            if (old->isFor(this))
                continue;
            delete old; // the Home before this one's
        }
        // Before brightness, or before Wi-Fi on Kobos without a light.
        int at = -1;
        for (const char *name : { "lightIcon", "wifiIcon" })
            if (QWidget *w = at < 0 ? icons->findChild<QWidget*>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr)
                at = layout->indexOf(w);
        NHUICog *cog = new NHUICog(icons, this);
        cog->setActive(editing);
        layout->insertWidget(qMax(0, at), cog);
        cogs.append(cog);
        nh_log("editor: cog added to status bar %p", (void*)sb);
    }
}

void NHUIEditor::showCogs(bool shown) {
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setVisible(shown);
}

bool NHUIEditor::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == view) {
        if (ev->type() == QEvent::Show) {
            QTimer::singleShot(0, this, [this] {
                if (!view->isVisible()) return;
                ensureCogs();
                showCogs(true);
                if (bar) { bar->place(); bar->show(); }
                raiseUi();
            });
        } else if (ev->type() == QEvent::Hide) {
            showCogs(false);
            if (bar) bar->hide();
            closeSheet();
        }
    } else if (obj == watchedWindow && ev->type() == QEvent::Resize && editing) {
        // Nickel lays out MainNavView after the window receives its resize.
        QTimer::singleShot(0, this, [this] {
            if (!editing || !view->isVisible()) return;
            if (bar) bar->place();
            if (sheet) sheet->reflow();
            updateUi();
        });
    } else if (obj == watchedWindow && ev->type() == QEvent::ChildAdded) {
        QTimer::singleShot(0, this, [this] {
            if (view->isVisible()) { ensureCogs(); showCogs(true); raiseUi(); }
        });
    }
    return false;
}

// [debug] gallery=true: renders every widget of the mod at the common grid
// sizes into .adds/nickelgrid/gallery/<type>.png, to check how each looks
// when small, wide or tall.
static void nhui_render_gallery(NHUIHome *home) {
    NHUIGrid *grid = home->grid();
    if (!grid) {
        nh_log("gallery: no grid (use a custom layout)");
        return;
    }
    static const int cells[][2] = { {1,1}, {2,1}, {3,1}, {4,1}, {1,2}, {2,2}, {4,2}, {1,3}, {2,3} };
    const QString dir = QStringLiteral(NHUI_HOME_DIR "/gallery");
    QDir().mkpath(dir);
    NHUIData data;
    int n = 0;
    // gallery=true renders every widget; a list of types ("shelf, clock")
    // only those. Each variant gets its own sheet, <type>-<variant>.png.
    const QString want = nhui_config_get(QStringLiteral("debug"), QStringLiteral("gallery")).toLower();
    QStringList only;
    if (want != QLatin1String("true"))
        for (const QString &t : want.split(QLatin1Char(','), Qt::SkipEmptyParts)) only << t.trimmed();
    for (const NHUIKind &k : nhui_all_kinds()) {
        if (k.group == NHUI_NICKEL) continue;
        if (!only.isEmpty() && !only.contains(QLatin1String(k.type))) continue;
        QList<NHUIVariant> variants = nhui_variants(QLatin1String(k.type));
        if (variants.isEmpty()) variants.append(NHUIVariant{ "", "" });
        for (const NHUIVariant &v : variants) {
        const QString type = QLatin1String(k.type);
        const QString variant = QLatin1String(v.value);
        const int gap = 40, label = 44, maxW = 2000;
        QList<QPair<QString, QRect>> placed;
        int x = gap, y = gap, rowH = 0, W = 0;
        for (const auto &c : cells) {
            const QSize sz = grid->geometryOf(QRect(0, 0, c[0], c[1])).size();
            if (x > gap && x + sz.width() + gap > maxW) { x = gap; y += rowH + gap; rowH = 0; }
            placed.append({ QStringLiteral("%1 \u00d7 %2").arg(c[0]).arg(c[1]), QRect(x, y + label, sz.width(), sz.height()) });
            x += sz.width() + gap;
            rowH = qMax(rowH, sz.height() + label);
            W = qMax(W, x);
        }
        QImage img(W, y + rowH + gap, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(200, 200, 208));
        QPainter p(&img);
        for (const auto &pc : placed) {
            QJsonObject o { { QStringLiteral("type"), type }, { QStringLiteral("text"), nhui_tr("Home") },
                            { QStringLiteral("file"), QStringLiteral("image.png") } };
            if (!variant.isEmpty()) o[QStringLiteral("variant")] = variant;
            const QPixmap pm = nhui_render(home->view(), o, pc.second.size(), data);
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(26, true));
            p.drawText(QRect(pc.second.left(), pc.second.top() - label, pc.second.width(), label),
                       Qt::AlignLeft | Qt::AlignVCenter, pc.first);
            p.setPen(QPen(QColor(120, 120, 130), 1, Qt::DashLine));
            p.drawRect(pc.second.adjusted(-1, -1, 0, 0));
            p.drawPixmap(pc.second.topLeft(), pm);
        }
        p.end();
        if (img.save(dir + QLatin1Char('/') + QString(type).replace(QLatin1Char(':'), QLatin1Char('-')) + (variant.isEmpty() ? QString() : QLatin1Char('-') + variant)
                     + QStringLiteral(".png")))
            n++;
        }
    }
    nh_log("gallery: wrote %d sheets to %s", n, qPrintable(dir));
}

void nhui_editor_attach(NHUIHome *home) {
    new NHUIEditor(home);
    const QString gallery = nhui_config_get(QStringLiteral("debug"), QStringLiteral("gallery")).toLower();
    if (!gallery.isEmpty() && gallery != QLatin1String("false")) {
        QPointer<NHUIHome> h = home;
        QTimer::singleShot(8000, home, [h] { if (h) nhui_render_gallery(h); });
    }
}
