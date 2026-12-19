// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <QtWidgets>
#ifndef INDEX_ORG
#ifdef INDEX_ZORIA
#define INDEX_ORG "zoria"
#else
#define INDEX_ORG "index"
#endif
#endif
#include <csignal>
#include <functional>
#include <memory>
#include <unistd.h>

// Keep 9P paths out of the local file manager's writable operations.
class SharedDrive final : public QDialog {
    QString binary, binding, folder, source;
    QSettings settings{INDEX_ORG, "index-drives"};
    QLineEdit *host = new QLineEdit;
    QLabel *location = new QLabel, *status = new QLabel;
    QListWidget *items = new QListWidget;
    QPushButton *browse = new QPushButton("Browse"), *up = new QPushButton("Up"),
                *save = new QPushButton("Save a copy…"), *cancel = new QPushButton("Cancel");
    QCheckBox *remember = new QCheckBox("Remember SSH host for this paired device");
    QProcess *active = nullptr;
    QTimer timeout;
    std::unique_ptr<QTemporaryFile> output;
    QByteArray listing, errors;
    QString destination;
    QPushButton *showCopy = new QPushButton("Show in INDEX");
    void controls() {
        host->setEnabled(!active);
        browse->setEnabled(!active);
        remember->setEnabled(!active);
        cancel->setEnabled(active);
        items->setEnabled(!active);
        up->setEnabled(!active && !folder.isEmpty());
        auto row = items->currentItem();
        save->setEnabled(!active && row && !row->data(Qt::UserRole).toBool());
    }
    void stop(const QString& reason) {
        timeout.stop();
        if (auto p = active) {
            active = nullptr;
            p->disconnect(this);
            if (p->processId()>0) ::kill(-p->processId(), SIGKILL);
            p->kill();
            p->deleteLater();
        }
        output.reset();
        status->setText(reason);
        controls();
    }
    void consume() {
        auto bytes = active->readAllStandardOutput();
        if (bytes.isEmpty()) return;
        timeout.start();
        if (output) {
            if (output->write(bytes)!=bytes.size()) return stop(output->errorString());
            status->setText("Received " + QLocale().formattedDataSize(output->size()));
        } else {
            listing += bytes;
            if (listing.size()>4*1024*1024) stop("Folder listing exceeds 4 MiB");
        }
    }
    void populate(const QString& path) {
        const auto lines = listing.split('\n');
        if (lines.size()>20001) return stop("Folder exceeds 20,000 entries");
        items->clear();
        folder = path;
        source = host->text().trimmed();
        if (!binding.isEmpty()) {
            if (remember->isChecked() && !source.isEmpty()) settings.setValue(binding,source);
            else settings.remove(binding);
            settings.sync();
        }
        location->setText((source.isEmpty() ? QString("This computer") : source) + "   /" + folder);
        int omitted = 0;
        for (auto line : lines) {
            if (line.isEmpty()) continue;
            bool dir = line.endsWith('/');
            if (dir) line.chop(1);
            auto name = QString::fromUtf8(line);
            // The CLI replaces control characters with '?'. Never fetch an ambiguous name.
            if (name.isEmpty() || name=="." || name==".." || name.contains('/') || name.contains('?') ||
                name.toUtf8()!=line || name.contains(QChar::Null)) { ++omitted; continue; }
            auto row = new QListWidgetItem(style()->standardIcon(dir ? QStyle::SP_DirIcon : QStyle::SP_FileIcon),name,items);
            row->setData(Qt::UserRole,dir);
        }
        stop(QString("%1 entries · read only").arg(items->count()) +
             (omitted ? QString(" · %1 unsupported names hidden").arg(omitted) : QString()));
    }
    void run(const QString& path) {
        QString target = host->text().trimmed();
        static const QRegularExpression valid("^[a-zA-Z0-9_.:][a-zA-Z0-9_.:@-]*$");
        if (!target.isEmpty() && !valid.match(target).hasMatch()) return stop("Enter an SSH alias or user@host");
        QStringList args{"drive"};
        if (!target.isEmpty()) args << "--host" << target;
        args << (output ? "cat" : "ls");
        if (!path.isEmpty()) args << path;
        showCopy->hide();
        listing.clear();
        errors.clear();
        auto p = active = new QProcess(this);
        p->setStandardInputFile(QProcess::nullDevice());
        p->setChildProcessModifier([] { if (::setsid()<0) ::_exit(125); });
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("SSH_ASKPASS_REQUIRE","never");
        p->setProcessEnvironment(env);
        connect(p,&QProcess::readyReadStandardOutput,this,[this]{consume();});
        connect(p,&QProcess::readyReadStandardError,this,[this,p] {
            errors = (errors+p->readAllStandardError()).right(1024);
        });
        connect(p,&QProcess::errorOccurred,this,[this,p](auto error) {
            if (error==QProcess::FailedToStart) stop(p->errorString());
        });
        connect(p,&QProcess::finished,this,[this,p,path](int code,QProcess::ExitStatus exit) {
            consume();
            if (!active) return;
            active = nullptr;
            p->deleteLater();
            if (code || exit!=QProcess::NormalExit)
                return stop(errors.isEmpty() ? QString("Drive unavailable · check your SSH login and shared folder") :
                            QString::fromUtf8(errors).simplified());
            if (!output) return populate(path);
            if (!output->flush()) return stop(output->errorString());
            if (!output->rename(destination)) return stop("Cannot save copy · choose a new file name");
            output->setAutoRemove(false);
            stop("Saved " + destination);
            showCopy->setVisible(bool(reveal));
        });
        controls();
        status->setText(output ? "Receiving…" : "Reading folder…");
        timeout.start();
        p->start(binary,args);
    }
    QString child(const QString& name) const { return folder.isEmpty() ? name : folder + "/" + name; }
    void saveCopy() {
        auto row = items->currentItem();
        if (!row || row->data(Qt::UserRole).toBool() || active) return;
        auto name = row->text();
        auto dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        auto file = QFileDialog::getSaveFileName(this,"Save a new copy",QDir(dir).filePath(name),{},nullptr,
                                                 QFileDialog::DontConfirmOverwrite);
        if (!file.isEmpty()) download(name,file);
    }
public:
    std::function<void(QString)> reveal;
    void download(const QString& name,const QString& file) {
        if (active || source!=host->text().trimmed()) return;
        showCopy->hide();
        if (QFileInfo::exists(file) || QFileInfo(file).isSymLink()) return stop("Choose a new file name · existing files are kept");
        destination = file;
        output = std::make_unique<QTemporaryFile>(QFileInfo(file).absolutePath()+"/.index-XXXXXX");
        if (!output->open()) return stop(output->errorString());
        run(child(name));
    }
    SharedDrive(QWidget *parent, QString program, const QJsonObject& peer = {}) : QDialog(parent), binary(program) {
        setWindowTitle("INDEX · Shared drive");
        resize(620,460);
        timeout.setSingleShot(true);
        timeout.setInterval(30000);
        connect(&timeout,&QTimer::timeout,this,[this]{stop("Drive timed out");});
        auto layout = new QVBoxLayout(this);
        auto label = new QLabel(peer.isEmpty() ? "Shared drive · read only" : "RAVEN · "+peer["name"].toString()+" · read only");
        label->setTextFormat(Qt::PlainText);
        layout->addWidget(label);
        auto bar = new QHBoxLayout;
        layout->addLayout(bar);
        host->setPlaceholderText("SSH host or user@host · leave empty for local drive");
        host->setObjectName("driveHost");
        browse->setObjectName("driveBrowse");
        connect(host,&QLineEdit::returnPressed,browse,&QPushButton::click);
        for (auto button : {up,save,cancel,browse,showCopy}) button->setAutoDefault(false);
        bar->addWidget(host,1);
        bar->addWidget(browse);
        auto fp = peer["fp"].toString();
        if (peer["known"].toBool() && !fp.isEmpty()) {
            binding = "hosts/"+QString::fromLatin1(fp.toUtf8().toHex());
            host->setText(settings.value(binding).toString());
            remember->setChecked(!host->text().isEmpty());
        }
        remember->setVisible(!binding.isEmpty());
        connect(remember,&QCheckBox::toggled,this,[this](bool on) {
            if (!on && !binding.isEmpty()) { settings.remove(binding); settings.sync(); }
        });
        layout->addWidget(remember);
        auto nav = new QHBoxLayout;
        layout->addLayout(nav);
        nav->addWidget(up);
        nav->addWidget(location,1);
        for (auto l : {location,status}) {
            l->setTextFormat(Qt::PlainText);
            l->setWordWrap(true);
            l->setMaximumHeight(fontMetrics().height()*3+8);
        }
        location->setText("Use an existing SSH login to browse ~/Public/ZORIA");
        layout->addWidget(items,1);
        layout->addWidget(status);
        auto actions = new QHBoxLayout;
        layout->addLayout(actions);
        showCopy->hide();
        actions->addWidget(showCopy);
        connect(showCopy,&QPushButton::clicked,this,[this] {
            if (reveal) reveal(destination);
            accept();
        });
        actions->addStretch();
        actions->addWidget(cancel);
        actions->addWidget(save);
        connect(host,&QLineEdit::textChanged,this,[this] {
            showCopy->hide(); items->clear(); folder.clear(); source.clear(); location->clear(); status->clear(); controls();
        });
        connect(browse,&QPushButton::clicked,this,[this]{if (!active) run({});});
        connect(up,&QPushButton::clicked,this,[this]{run(folder.section('/',0,-2));});
        connect(cancel,&QPushButton::clicked,this,[this]{stop("Cancelled");});
        connect(save,&QPushButton::clicked,this,[this]{saveCopy();});
        connect(items,&QListWidget::currentRowChanged,this,[this]{controls();});
        connect(items,&QListWidget::itemSelectionChanged,this,[this]{controls();});
        connect(items,&QListWidget::itemActivated,this,[this](QListWidgetItem* row) {
            if (row->data(Qt::UserRole).toBool()) run(child(row->text()));
            else saveCopy();
        });
        controls();
    }
    void reject() override { if (active) stop("Cancelled"); QDialog::reject(); }
    ~SharedDrive() override { if (active) stop({}); }
};
