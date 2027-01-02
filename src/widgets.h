#ifndef NHUI_WIDGETS_H
#define NHUI_WIDGETS_H

// The mod's own Home widgets. Each one draws itself to whatever rectangle the
// grid gives it, so any widget can be placed at any size, in any look.

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QWidget>

struct NHUIBook {
    QString id, title, author, imageId;
    int     status = 0; // 0 unread, 1 reading, 2 finished
    int     percent = 0;
    int     words = 0; // the book's length; 0 when unknown (books() fills it)
    int     secondsLeft = 0; // Nickel's estimate for the rest; 0 when it has none (books() fills it)
    // When it arrived, was last open and was finished, as Nickel stores them
    // (nhui_nickel_date reads them). Not filled for a highlight, word or pick.
    QString added, lastRead, finishedAt;
};
QDate nhui_nickel_date(const QString &t); // in the Kobo's own time zone

// Books read on paper, which the Goal widget's options count: a line each in
// paper-books.txt, starting with the day it was finished.
int nhui_paper_books(const QDate &from); // finished since then; all with a null date
bool nhui_add_paper_book();              // finished today
bool nhui_drop_paper_book();             // the last one added this year

// The ways a widget type can be drawn ("variant" in home.json), the default
// first, with a short label for the editor. Empty for types with only one.
struct NHUIVariant { const char *value, *label; };
QList<NHUIVariant> nhui_variants(const QString &type);

struct NHUIReading {
    bool     ok = false;
    bool     hasCurrent = false;
    NHUIBook current;
    int      secondsLeft = 0;
    int      chapterSecondsLeft = 0;
    int      currentSpent = 0; // seconds spent in the current book
    int      finished = 0, inProgress = 0, library = 0;
};

struct NHUIHighlight {
    QString  text;
    NHUIBook book;
};

struct NHUISeriesNext {
    QString  series, number; // number as Nickel stores it ("3", "2.5")
    NHUIBook book;
};

// Where the current book is, by its table of contents.
struct NHUIChapter {
    NHUIBook book;
    QString  title;           // the chapter's name in the contents, if any
    int      index = 0;       // 1-based
    int      count = 0;
    int      percent = 0;     // through this chapter
    int      secondsLeft = 0; // Nickel's estimate for the chapter
    QList<qreal> starts;      // where each chapter starts, 0..100 of the book
};

// A book picked for you, with the date that explains why.
struct NHUIPick {
    NHUIBook  book;
    QDateTime when; // when it arrived (unread) or was last opened
};

struct NHUICollection {
    QString id; // Nickel's name for it, which a rename leaves alone
    QString name;
    int     count = 0;
    QList<NHUIBook> books; // the first few, for covers
};

struct NHUIWord {
    QString   text;
    QDateTime when;
    NHUIBook  book; // id empty when the book is gone
};

struct NHUIAuthor {
    QString name;
    int     total = 0, finished = 0, reading = 0;
};

// One short-lived, read-only session on Nickel's database, shared by every
// widget during a refresh. Nickel owns the database, and nothing on
// /mnt/onboard may stay open (USB mass storage), so it closes on destruction.
class NHUIData {
public:
    NHUIData();
    ~NHUIData();
    NHUIData(const NHUIData&) = delete;
    NHUIData &operator=(const NHUIData&) = delete;

    bool isOpen() const { return open; }
    const NHUIReading &reading();
    // All reading, as Nickel's own stats count it.
    qint64 secondsRead();
    // source: recent, reading, new, unread, finished, year (finished this
    // year), forgotten (in progress, untouched for a month), collection or
    // author; arg is the collection or author name. status keeps only a
    // collection's unread (0), current (1) or finished (2) books.
    QList<NHUIBook> books(const QString &source, const QString &arg, int limit, int status = -1);
    // A book's description as plain text, or empty.
    QString description(const QString &id);
    // The current book's chapter.
    bool chapter(NHUIChapter &out);
    // One book from source (unread, forgotten or unfinished); pick is daily,
    // random or oldest.
    bool pickBook(const QString &source, const QString &pick, NHUIPick &out);
    // The last opened first, or by name.
    QList<NHUICollection> collections(int limit, int coversEach, bool byName = false);
    // A word you looked up; pick is daily, random or latest.
    bool word(const QString &pick, NHUIWord &out);
    // name: an author, "current" (the current book's) or "top" (most books).
    bool author(const QString &name, NHUIAuthor &out);
    int  finishedSince(const QDate &from);
    // pick: daily (one per day), random, or latest.
    bool highlight(const QString &pick, int maxLength, NHUIHighlight &out);
    // The next unfinished book after the most recently read one in a series.
    bool seriesNext(NHUISeriesNext &out);
    // What to read next: the collection's unread books, the first one added
    // first. Without any (or a collection), the next book of your series and
    // then the unread books you have had longest; series is set if it leads.
    QList<NHUIBook> upNext(const QString &collection, int limit, QString &series);
    // Seconds read per day, kept by the mod itself (see recordHistory).
    const QMap<QDate, int> &history();
    // Seconds read per book on each day since from, by ContentID. Kept since 0.4.0.
    QMap<QDate, QMap<QString, int>> bookHistory(const QDate &from);
    // Those books; one that is gone keeps the title it had.
    QHash<QString, NHUIBook> booksById(const QStringList &ids);
    void keepCovers(const QStringList &ids);
    // Credits growth in Nickel's reading times since the last call to the days
    // the books were read. forWidgets: the widgets read the books next.
    void recordHistory(bool forWidgets = false);
    // Kobalt is installed, but its days could not be read yet.
    bool kobaltWaiting() const { return waiting; }

    // What every JavaScript widget is given, built by the first one to refresh.
    QJsonObject scriptData;

private:
    QString booksFrom(); // " FROM .. WHERE .." for the books, to add conditions to
    bool triedCopy = false, haveCopy = false;
    QSqlDatabase db;
    bool open = false;
    bool haveReading = false, haveHistory = false, waiting = false;
    NHUIReading r;
    QMap<QDate, int> days;
    QJsonObject hist; // history.json, once haveHistory
};

// How a widget is framed. Every widget accepts "style" (bare, card, inverted,
// outline, paper, badge), "radius" and "border"; each type has its own default.
struct NHUILook {
    enum Kind { Bare, Card, Inverted, Outline, Paper, Badge } kind = Card;
    int radius = 14;
    int border = 2;
    bool pillShape = false;    // an inverted Badge, which stays a pill
    // "color": the widget's own colour: "accent", a palette name or #rrggbb;
    // empty for none (black and white). "color_on": "card" fills the card
    // with it (not for Bare, which has none); otherwise the marks take it.
    QString tint;
    bool tintCard = false;

    QColor tintColour() const; // invalid when none
    bool   cardTinted() const { return tintCard && kind != Bare && tintColour().isValid(); }
    QColor fg() const;   // text and lines: white on dark cards
    QColor bg() const;   // the fill, or transparent
    // The marks: big numbers, rings, bars, filled boxes, progress. The colour
    // unless it fills the card, else fg().
    QColor mark() const;
    bool   framed() const { return kind != Bare; }
    bool   pill() const { return kind == Badge || pillShape; }
    NHUILook inverted() const;
};

// A widget's own font, text size and alignment ("font", "text_size" and
// "align" in home.json). Unset ones follow the Look sheet, or the widget.
struct NHUIText {
    QString font;  // "serif", "sans" or a family; empty for Look's
    int pct = 0;   // 50 to 200; 0 for Look's
    int align = 0; // Qt::AlignLeft, AlignHCenter or AlignRight; 0 for the widget's own

    // Those of the widget being drawn or refreshed, which nhui_font() and the
    // sizes in widgets/common.h go by.
    static NHUIText &now() { static NHUIText t; return t; }
};
class NHUITextScope {
public:
    explicit NHUITextScope(const NHUIText &t) : was(NHUIText::now()) { NHUIText::now() = t; }
    ~NHUITextScope() { NHUIText::now() = was; }
private:
    const NHUIText was;
};

class NHUIWidget : public QWidget {
public:
    explicit NHUIWidget(QWidget *parent) : QWidget(parent) {}
    // Called each time Home is shown (at most every few seconds).
    void load(NHUIData &data) { NHUITextScope scope(type); refresh(data); }
    void setText(const NHUIText &t) { type = t; update(); }
    const NHUIText &textStyle() const { return type; }
    void setLook(const NHUILook &l) { look = l; update(); }
    // How the widget draws itself ("variant" in home.json); empty for its usual look.
    void setVariant(const QString &v) { variant = v; update(); }

protected:
    virtual void refresh(NHUIData &) {}
    bool event(QEvent *ev) override { NHUITextScope scope(type); return QWidget::event(ev); }
    // Draws the frame for look into r and returns the area inside it,
    // inset by pad when framed.
    // Draws the frame and returns the content box. Framed widgets all get the
    // same inset (tighter in small boxes); exact keeps pad as given.
    static QRect paintFrame(class QPainter &p, const QRect &r, const NHUILook &look, int pad, bool exact = false);
    NHUILook look;
    QString variant;
private:
    NHUIText type;
};

// The largest picture of the current book's cover (of the book read last when
// none is in progress), with its date after a line break; empty without one.
QString nhui_book_cover(NHUIData &data);

// Creates a widget of the given type, configured from its home.json entry.
// Returns null for an unknown type.
NHUIWidget *nhui_create_widget(const QString &type, const QJsonObject &options, QWidget *parent);

#endif
