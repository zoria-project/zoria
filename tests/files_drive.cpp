// SPDX-License-Identifier: MPL-2.0
#include "files_drive.hpp"    // INDEX's source (the project, or vendor/index), on the include path
#include <QTest>

static void check(bool result, const char *why) { if (!result) qFatal("%s",why); }
static void writeFile(QString name, QByteArray contents) {
    QFile f(name);
    check(f.open(QIODevice::WriteOnly) && f.write(contents)==contents.size(),"write fixture");
}
static QByteArray readFile(QString name) {
    QFile f(name);
    check(f.open(QIODevice::ReadOnly),"read copy");
    return f.readAll();
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QString dir = QDir::homePath(), root = dir+"/share", bin = QDir::current().filePath("bin/zoriafs");
    check(QDir().mkpath(root+"/Zażółć 1"),"create share");
    qputenv("ZORIA_DRIVE",root.toUtf8());
    qputenv("TEST_BIN",bin.toUtf8());
    qputenv("PATH",dir.toUtf8()+":"+qgetenv("PATH"));
    writeFile(dir+"/ssh",R"(#!/bin/sh
echo "$3" > "$HOME/target"
if [ "$3" = slow ]; then exec sleep 60; fi
exec "$TEST_BIN" drive serve
)");
    QFile::setPermissions(dir+"/ssh",QFile::ReadOwner|QFile::ExeOwner);
    QByteArray payload(512*1024,'x');
    payload[17]='\0';
    QString name = "a b;test.dat";
    writeFile(root+"/Zażółć 1/"+name,payload);
    check(QFile::link(dir+"/ssh",root+"/unlisted"),"create symlink");
    QJsonObject peer{{"name","Laptop"},{"fp","test-key"},{"known",true}};
    SharedDrive drive(nullptr,bin,peer);
    QString revealed;
    drive.reveal = [&](QString file){revealed=file;};
    drive.show();
    auto host=drive.findChild<QLineEdit*>();
    auto items=drive.findChild<QListWidget*>();
    auto button=[&](QString text) -> QPushButton* {
        for (auto b:drive.findChildren<QPushButton*>()) if (b->text()==text) return b;
        qFatal("missing button");
    };
    auto done=[&] {
        for(int i=0; i<200 && !host->isEnabled(); ++i) QTest::qWait(15);
        check(host->isEnabled(),"request completed");
    };
    button("Browse")->click(); done();
    check(items->count()==1 && items->item(0)->text()=="Zażółć 1","local folder only");
    host->setText("-V");
    button("Browse")->click(); done();
    check(!QFile::exists(dir+"/target") && !items->count(),"reject invalid host");
    host->setText("user@home");
    drive.findChild<QCheckBox*>()->setChecked(true);
    button("Browse")->click(); done();
    check(items->count()==1 && readFile(dir+"/target")=="user@home\n","explicit remote host");
    items->itemActivated(items->item(0)); done();
    check(items->count()==1 && items->item(0)->text()==name,"enter remote directory");
    auto dest=dir+"/copy";
    drive.download(name,dest); done();
    check(readFile(dest)==payload,"binary copy");
    button("Show in INDEX")->click();
    check(revealed==dest,"reveal local copy");
    drive.show();
    writeFile(dest,"keep");
    drive.download(name,dest); done();
    check(readFile(dest)=="keep","existing destination");
    drive.download("missing",dir+"/failed"); done();
    check(!QFile::exists(dir+"/failed"),"no partial file");
    button("Up")->click(); done();
    check(items->count()==1 && items->item(0)->text()=="Zażółć 1","parent navigation");
    SharedDrive restored(nullptr,bin,peer);
    check(restored.findChild<QLineEdit*>()->text()=="user@home","remember paired alias");
    restored.findChild<QCheckBox*>()->setChecked(false);
    SharedDrive forgotten(nullptr,bin,peer);
    check(forgotten.findChild<QLineEdit*>()->text().isEmpty(),"forget paired alias");
    peer["known"]=false;
    SharedDrive unknown(nullptr,bin,peer);
    check(unknown.findChild<QLineEdit*>()->text().isEmpty(),"no alias for unknown peer");
    host->setText("slow");
    button("Browse")->click();
    QTest::qWait(100);
    check(!host->isEnabled(),"pending request");
    button("Cancel")->click(); done();
    QTest::qWait(100);
    check(!items->count(),"cancelled");
    qInfo()<<"INDEX shared drive OK";
}
