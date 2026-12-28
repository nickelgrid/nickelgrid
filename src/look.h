#ifndef NHUI_LOOK_H
#define NHUI_LOOK_H

// The look settings that reach beyond Home (look.cc):
//
//   [look]
//   accent=red            ; replaces Nickel's red everywhere: a name from
//                         ; nhui_accents (red, black, blue, teal, green, purple,
//                         ; pink, orange, navy, sky, olive, brown, amber, wine,
//                         ; slate) or #rrggbb
//   text_size=100         ; the mod's widget text, in percent (100-150)
//   [statusbar]
//   hide=clock,light,wifi,bluetooth,battery,sync,search   ; any of these
//
// The accent is applied by rewriting Nickel's red (#bf0000) in every style
// sheet Nickel sets, and in the colours it makes from that name. Tolinos have
// a blue (#007dcb) in its place, which is the default there (accent=tolino).

#include <QColor>
#include <QFont>
#include <QString>
#include <QStringList>

class QWidget;

struct NHUIAccent { const char *name, *label, *hex; };
extern NHUIAccent nhui_accents[]; // the first is Nickel's own
extern const int nhui_accent_count;

struct NHUIStatusItem { const char *name, *label, *widget; };
extern const NHUIStatusItem nhui_status_items[];
extern const int nhui_status_item_count;

// Whether this Kobo has a colour screen: Nickel's Device::hasColorDisplay(),
// else the model id in .kobo/version (Libra and Clara Colour). [debug]
// screen=bw or screen=colour overrides it. On black-and-white Kobos the
// accent is always Nickel's own (no Accent row) and widgets have no colour.
bool nhui_colour_screen();

// Whether this is a Tolino: Nickel's Device::isTolino(). They have their own
// accent colour, and one font of their own where Kobo has a sans and a serif.
bool nhui_tolino();

// Nickel's own font: for plain text, and for titles.
QString nhui_kobo_family(bool serif);
inline QString nhui_sans_family() {
    return nhui_tolino() ? QStringLiteral("Bariol") : nhui_kobo_family(false);
}
inline QString nhui_title_family() {
    return nhui_tolino() ? QStringLiteral("Bariol") : nhui_kobo_family(true);
}

// The family for text: font is a widget's own choice ("serif", "sans" or a
// family), empty for Look's; serif says which of Kobo's two it is otherwise.
// Fonts from the Kobo's fonts folder are loaded when first used.
QString nhui_font_family(const QString &font, bool serif);
// The families to choose from: the ones Nickel offers for reading, and the
// fonts folder's.
QStringList nhui_font_choices();
// A font's name set in itself, or in Kobo's serif when it can't write it.
QFont nhui_font_sample(const QString &font, const QString &text, int px);
QString nhui_look_font(); // Look's choice; empty for Kobo's own mix

QColor nhui_accent();          // the accent colour (Nickel's own unless set)
// A colour by name: "accent", a name from nhui_accents, or #rrggbb. Invalid
// for anything else (and for "" or "none").
QColor nhui_named_colour(const QString &name);
QString nhui_accent_name();    // as in the config: a name from nhui_accents, or #rrggbb
qreal nhui_accessibility_scale();
int nhui_text_pct();           // 100 to 150
QStringList nhui_status_hidden(); // names from nhui_status_items

// Reads the settings again and applies them to everything on screen: style
// sheets, the status bar icons. Called after the editor changes them.
void nhui_look_reload();

// Once, when Home first appears: starts watching for status bars.
void nhui_look_install();

// Watches a home view: the chosen status bar parts are hidden only while a
// home view is on screen, and shown again everywhere else.
void nhui_look_watch_home(QWidget *home);

#endif
