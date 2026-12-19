// SPDX-License-Identifier: MPL-2.0
#define main indexApplication
#include "index.cpp"          // INDEX's source (the project, or vendor/index), on the include path
#undef main
#include <QTest>

static void require(bool ok, const char* message) { if (!ok) qFatal("%s",message); }
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    FileManagerWindow win(QDir::homePath(),{});
    win.show();
    win.ready();
    auto clip=QApplication::clipboard();
    const QString link = "https://example.org/a,b?x=1&y=%2B#here";
    for (auto text : {"file:///etc/hosts","https://","ftp://server/a","https://host/a b","https://a\nhttps://b","https://user:pass@host"}) {
        clip->setText(text);
        require(!win.runAction("siphon"),"reject non-link or credentials");
    }
    auto sent = [&] {
        win.settle();
        QFile f(QDir::homePath()+"/sent");
        require(f.open(QIODevice::ReadOnly),"IPC recorded");
        auto data=f.readAll();
        require(data=="-p\n"+qgetenv("ZORIA_FILES_ROOT")+"\nipc\ncall\ndownload\nprepare\n"+link.toUtf8()+"\n","exact link in one argument");
        f.remove();
    };
    clip->setText(link);
    require(win.runAction("siphon"),"menu offers link");
    sent();
    QTest::keyClick(&win,Qt::Key_V,Qt::ControlModifier|Qt::ShiftModifier);
    sent();
    clip->clear();
    QTest::keyClick(&win,Qt::Key_L,Qt::ControlModifier);
    auto field=win.findChild<QLineEdit*>("fmPathEdit");
    require(field && field->isVisible(),"path bar");
    field->setText(link);
    QTest::keyClick(field,Qt::Key_Return);
    sent();
    require(win.dumpState()["path"].toString()==QDir::homePath(),"keep current folder");
    qInfo()<<"INDEX SIPHON OK";
}
