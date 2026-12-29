// Creates a widget of a type from its home.json entry.

#include "common.h"

// --- factory

NHUIWidget *nhui_create_widget(const QString &type, const QJsonObject &o, QWidget *parent) {
    NHUIWidget *w = nullptr;
    NHUILook::Kind look = NHUILook::Card; // each type's default style
    if      (type == QLatin1String("clock"))     { w = nhui_new_clock(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("stats"))     { w = nhui_new_stats(parent, o); }
    else if (type == QLatin1String("current"))   { w = nhui_new_current(parent, o);
                                                   if (nhui_variant(o) == QLatin1String("cover")) look = NHUILook::Bare; }
    else if (type == QLatin1String("shelf"))     { w = nhui_new_shelf(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("label"))     { w = nhui_new_label(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("highlight")) { w = nhui_new_highlight(parent, o); look = NHUILook::Paper; }
    else if (type == QLatin1String("goal"))      { w = nhui_new_goal(parent, o); }
    else if (type == QLatin1String("week"))      { w = nhui_new_week(parent, o); }
    else if (type == QLatin1String("series"))    { w = nhui_new_series(parent, o); }
    else if (type == QLatin1String("upnext"))    { w = nhui_new_upnext(parent, o); }
    else if (type == QLatin1String("chapter"))   { w = nhui_new_chapter(parent, o); }
    else if (type == QLatin1String("pace"))      { w = nhui_new_pace(parent, o); }
    else if (type == QLatin1String("mosaic"))    { w = nhui_new_mosaic(parent, o);          look = NHUILook::Bare; }
    else if (type == QLatin1String("rediscover")){ w = nhui_new_rediscover(parent, o); }
    else if (type == QLatin1String("collections")){ w = nhui_new_collections(parent, o); }
    else if (type == QLatin1String("word"))      { w = nhui_new_word(parent, o);      look = NHUILook::Paper; }
    else if (type == QLatin1String("author"))    { w = nhui_new_author(parent, o); }
    else if (type == QLatin1String("battery"))   { w = nhui_new_battery(parent, o); }
    else if (type == QLatin1String("calendar"))  { w = nhui_new_calendar(parent, o); }
    else if (type == QLatin1String("quote"))     { w = nhui_new_quote(parent, o);           look = NHUILook::Paper; }
    else if (type == QLatin1String("actions"))   { w = nhui_new_actions(parent, o); }
    else if (type == QLatin1String("image"))     { w = nhui_new_image(parent, o);           look = NHUILook::Bare; }
    else if (const NHUIUserWidget *u = nhui_user_widget(type)) {
        w = nhui_new_script(parent, o);
        const QString st = QString::fromUtf8(u->style);
        look = st == QLatin1String("bare") ? NHUILook::Bare : st == QLatin1String("inverted") ? NHUILook::Inverted
             : st == QLatin1String("outline") ? NHUILook::Outline : st == QLatin1String("paper") ? NHUILook::Paper
             : st == QLatin1String("badge") ? NHUILook::Badge : NHUILook::Card;
    }
    if (w) {
        w->setVariant(nhui_variant(o));
        NHUIText t;
        t.font = o.value(QStringLiteral("font")).toString();
        const int pct = o.value(QStringLiteral("text_size")).toInt(0);
        t.pct = pct > 0 ? qBound(50, pct, 200) : 0;
        t.align = int(nhui_align(o, Qt::Alignment()));
        w->setText(t);
        w->setLook(nhui_look(o, look));
    }
    return w;
}
