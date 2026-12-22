// The record and the window, used as a person does, off the screen, with days written here. STRATA_PICTURES=FOLDER keeps pictures.
#include "window.hpp"
#include <QTest>
#include <cstdio>
using namespace strata;
static int bad = 0;
#define OK(x) do { if (!(x)) { ++bad; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static void file(const QString& p, const QByteArray& b) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); if (!f.open(QIODevice::WriteOnly)) { puts("cannot write"); exit(2); } f.write(b); }
static QString read(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
static QString span(const char* a, int s, int e) { return QString(R"({"a":"%1","s":%2,"e":%3})").arg(a).arg(s).arg(e); }
static void click(ui::Drawn& w, int i) { QTest::mouseClick(&w, Qt::LeftButton, {}, w.parts[i].at.center().toPoint()); QTest::qWait(20); }

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QString state = qEnvironmentVariable("XDG_STATE_HOME") + "/zoria/strata/", words = qEnvironmentVariable("ZORIA_JOURNAL_DIR") + "/", pictures = qEnvironmentVariable("STRATA_PICTURES");
    const QDate t = QDate::currentDate();
    const QString today = keyOf(t), before = keyOf(t.addDays(-1));
    const int H = 3600;
    QStringList apps{span("firefox", 8 * H, 10 * H), span("org.kde.kate", 10 * H, 12 * H), span("foot", 12 * H + 1800, 14 * H), span("gimp", 14 * H, 15 * H), span("mpv", 15 * H, 15 * H + 1500), span("one", 15 * H + 1500, 15 * H + 1700), span("two", 15 * H + 1700, 15 * H + 1800), span("firefox", 16 * H, 18 * H)};
    file(state + before + ".json", QString(R"({"date":"%1","apps":[%2],"music":[{"t":"Ala — One <b>song</b>","s":30000,"e":30200},{"t":"Ala — Two","s":30200,"e":30400},{"t":"Ola — Three","s":40000,"e":40030}],"notes":[{"n":"ideas.md","s":45000}]})").arg(before, apps.join(',')).toUtf8());
    for (int i = 2; i < 24; ++i) file(state + keyOf(t.addDays(-i)) + ".json", QString(R"({"apps":[%1],"music":[],"notes":[]})").arg(span("firefox", 9 * H, 9 * H + i * 1500 % (9 * H)) + "," + span("foot", 19 * H, 19 * H + i * 300)).toUtf8());
    file(words + before + ".md", "A quiet day.\n");
    file(state + "duties.json", QString(R"({"tasks":[{"id":"a","text":"Write to the printer","day":"%1","at":"14:30","done":"","made":"%1"},{"id":"b","text":"Water","day":"%1","at":"","done":"%1","made":"%1"}],"habits":[{"id":"h","text":"Read","at":"","since":"%2","checks":{"%3":true}}],"reminded":{},"other":7})").arg(before, keyOf(t.addDays(-9)), keyOf(t.addDays(-2))).toUtf8());

    Journal j;
    ui::Window w(j);
    w.show();
    auto picture = [&](const char* n) { if (pictures.isEmpty()) return; QTest::qWait(60); w.grab().save(pictures + "/" + n + ".png"); };
    OK(QTest::qWaitForWindowExposed(&w));
    OK(j.shown == today && w.pages->currentIndex() == 0 && j.day.active() == 0);
    OK(j.duties(today).size() == 2);                                  // the task still owed, and the habit
    OK(j.duties(today)[0].late && !j.duties(today)[1].done);
    picture("empty");

    j.events << Event{"Meeting", "Room 2", dateOf(before).startOfDay().addSecs(11 * H), dateOf(before).startOfDay().addSecs(12 * H), false};
    j.step(-1);
    QTest::qWait(30);
    w.repaint();
    OK(j.day.active() == 9 * H);
    OK(w.time->text().startsWith("9 h"));
    OK(w.entry->toPlainText() == "A quiet day.\n");
    OK(j.duties(before).size() == 3 && j.duties(before).last().note == "1 d");
    w.day->repaint();
    OK(w.day->parts.size() > 12);
    bool said = false;
    for (const auto& p : w.day->parts) said = said || p.says.contains("<b>song</b>");
    OK(said);                                                         // the title is the title, never markup
    picture("day");

    // the checklist: added, with its time taken off the end; ticked; a reminder; a file; off the list
    w.list->add->setText("Call the bank 9:05");
    QTest::keyClick(w.list->add, Qt::Key_Return);
    OK(w.list->add->text().isEmpty());
    auto row = [&](const QString& text) { for (auto* r : w.list->findChildren<QWidget*>()) if (auto* d = dynamic_cast<ui::DutyRow*>(r); d && !d->isHidden() && d->d.text == text) return d; return static_cast<ui::DutyRow*>(nullptr); };
    OK(row("Call the bank") && row("Call the bank")->d.at == "09:05");
    if (auto* r = row("Call the bank")) { r->setFocus(); QTest::keyClick(r, Qt::Key_Space); QTest::qWait(30); }
    OK(row("Call the bank") && row("Call the bank")->d.done);
    if (auto* r = row("Write to the printer")) click(*r, 2);
    OK(w.list->time && w.list->time->text() == "14:30");
    picture("reminder");
    if (w.list->time) { w.list->time->setText("22:40"); QTest::keyClick(w.list->time, Qt::Key_Return); QTest::qWait(40); }
    OK(row("Write to the printer") && row("Write to the printer")->d.at == "22:40" && !w.list->time);
    if (auto* r = row("Call the bank")) { r->setFocus(); QTest::keyClick(r, Qt::Key_Delete); QTest::qWait(30); }
    OK(!row("Call the bank"));
    OK(read(state + "duties.json").contains("\"other\": 7"));         // what it does not know, it keeps
    file(state + "duties.json", "{ broken");
    QTest::qWait(150);
    w.list->add->setText("Lost?");
    QTest::keyClick(w.list->add, Qt::Key_Return);
    OK(read(state + "duties.json") == "{ broken" && !w.word->text().isEmpty() && w.list->add->text() == "Lost?");
    w.say({}), w.list->add->clear();
    QFile::remove(state + "duties.json");
    QTest::qWait(150);

    // words: kept a moment after; another program's edit is shown; leaving the day keeps them
    w.entry->setPlainText("Rain.");
    j.step(-1);
    OK(read(words + before + ".md") == "Rain." && w.entry->toPlainText().isEmpty());
    j.step(1);
    file(words + before + ".md", "Rain, then sun.");
    QTest::qWait(200);
    OK(w.entry->toPlainText() == "Rain, then sun.");

    // what played: looked through, one forgotten
    w.page(2);
    OK(w.plays->list->rows.size() >= 3);
    w.plays->find->setText("ola");
    int found = 0;
    for (const auto& r : w.plays->list->rows) found += r.kind == PlayRow::One;
    OK(found == 1);
    w.plays->list->repaint();
    picture("plays");
    OK(!w.plays->list->parts.isEmpty());
    if (!w.plays->list->parts.isEmpty()) click(*w.plays->list, 0);
    QTest::qWait(50);
    OK(j.day.music.size() == 2 && j.day.active() == 9 * H);
    OK(!read(state + before + ".json").contains("Ola"));

    // the week, and a click on a day of it
    w.asWeek->click();
    w.week->repaint();
    picture("week");
    OK(w.week->parts.size() > 7);
    click(*w.week, 0);
    OK(w.pages->currentIndex() == 0 && j.shown == j.week()[0]);
    j.show(before);
    w.month->repaint();
    click(*w.month, 0);
    OK(dateOf(j.shown).month() == dateOf(before).addMonths(-1).month());
    j.show("nonsense");
    OK(isDay(j.shown));

    // the least it can be, and forgetting the whole day: your words stay
    j.show(before);
    w.resize(w.minimumSize());
    QTest::qWait(40);
    picture("small");
    for (auto* b : w.findChildren<QPushButton*>()) if (b->isVisible() && !b->text().isEmpty()) OK(b->width() >= b->minimumSizeHint().width() && w.rect().contains(QRect(b->mapTo(&w, QPoint(0, 0)), b->size())));
    w.forget("all");
    OK(!QFile::exists(state + before + ".json") && QFile::exists(words + before + ".md"));
    OK(!j.forget("../x", "all") && !j.forget(before, "play:x"));
    puts(bad ? "bad" : "good");
    return bad ? 1 : 0;
}
