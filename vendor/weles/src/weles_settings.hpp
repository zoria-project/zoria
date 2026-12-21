// SPDX-License-Identifier: MPL-2.0
// weles_settings.hpp — Weles's categorized settings dialog: separates code & formatting options from appearance,
// ZORIA desktop panel integration, workspace/welcome preferences, assistant providers, forge accounts and TUI apps.
#pragma once
#include "weles_home.hpp"
#include "apptheme.hpp"
#include "weles_tapp.hpp"
#include <QtWidgets>
#include <functional>

class WelesSettingsDialog : public QDialog {
public:
    struct Choice {
        QString key, label;
    };
    struct Hooks {
        QSettings *settings = nullptr;
        // Live getters
        std::function<int()> fontSize;
        std::function<QString()> look;
        std::function<QList<Choice>()> looks;
        std::function<QString()> syntaxTheme;
        std::function<QStringList()> syntaxThemes;
        std::function<bool()> syntaxAvailable;
        std::function<QString()> aiModelLabel;
        std::function<QString()> aiEffort;
        std::function<QString()> aiOllama;
        std::function<bool()> hasPrimaryAiKey;
        std::function<QList<QPair<QString, QString>>()> shortcuts;

        // Live actions / setters
        std::function<void(int)> adjustZoom;
        std::function<void(const QString &)> setEditorFont;
        std::function<void(bool, int)> setDefaultIndent;
        std::function<void(bool)> setAutoDetectIndent;
        std::function<void(bool)> setFormatOnSave;
        std::function<void(bool)> setTrimOnSave;
        std::function<void(bool)> setAutoPairs;
        std::function<void(bool)> setVi;
        std::function<void(bool)> setWrap;
        std::function<void(bool)> setWhitespace;
        std::function<void(bool)> setGuides;
        std::function<void(bool, int)> setRuler;
        std::function<void(bool)> setHints;
        std::function<QList<Choice>()> styleLanguages;                                  // key, name
        std::function<QList<Choice>(const QString &)> styles;
        std::function<void(const QString &, const QString &)> setStyle;                 // language, convention

        std::function<void(const QString &)> setLook;
        std::function<void(const QString &)> setSyntaxTheme;
        std::function<void()> createJsonTheme;
        std::function<void()> openThemesFolder;
        std::function<void(bool)> setShowTrail;
        std::function<void(bool)> setShowStatusBar;

        std::function<void(bool)> setZoriaPanel;
        std::function<void(bool)> setFileServer;   // windows as files (ZORIA build)
        std::function<void(bool)> setRestoreSession;
        std::function<void(bool)> setRecover;
        std::function<void(bool)> setAutoGitRoot;
        std::function<void(bool)> setShowHidden;
        std::function<void(bool)> setShowWelcome;
        std::function<void(const QString &)> setNickname;
        std::function<void(const QString &)> setGitHubLogin;
        std::function<void(bool)> setWelcomeLocalOnly;

        std::function<void(bool)> setAiEnabled;
        std::function<void()> pickAiModel;
        std::function<void(const QString &)> setAiEffort;
        std::function<void(const QString &)> setAiOllama;
        std::function<void()> editPrimaryAiKey;
        std::function<void(const QString &, const QString &)> configureProvider;
        std::function<void(const QString &, const QString &)> removeProviderKey;

        std::function<void(bool)> openForgeAccount;
        std::function<void()> installWelesTui;
        std::function<void()> addTuiApp;
        std::function<void()> editKeys;
        std::function<void()> reloadKeys;
    };

private:
    Hooks h;
    QLineEdit *filterInput = new QLineEdit;
    QListWidget *nav = new QListWidget;
    QStackedWidget *pages = new QStackedWidget;
    struct RowEntry {
        int pageIndex;
        QWidget *row;
        QString searchKey;
    };
    QList<RowEntry> allRows;
    QList<QFrame *> allCards;

    // Controls kept synced when external actions toggle them
    QLabel *fontSizeLabel = nullptr;
    QComboBox *fontCombo = nullptr;
    QComboBox *indentModeCombo = nullptr, *indentWidthCombo = nullptr;
    QCheckBox *autoDetectCheck = nullptr, *formatSaveCheck = nullptr, *trimSaveCheck = nullptr;
    QCheckBox *pairsCheck = nullptr, *viCheck = nullptr, *wrapCheck = nullptr, *wsCheck = nullptr, *guidesCheck = nullptr;
    QCheckBox *rulerCheck = nullptr, *hintsCheck = nullptr;
    QHash<QString, QComboBox *> styleCombos;
    QSpinBox *rulerSpin = nullptr;
    QComboBox *lookCombo = nullptr, *syntaxCombo = nullptr;
    QCheckBox *trailCheck = nullptr, *statusCheck = nullptr;
    QCheckBox *fileServerCheck = nullptr;
    QCheckBox *zoriaPanelCheck = nullptr, *restoreCheck = nullptr, *recoverCheck = nullptr, *autoGitCheck = nullptr, *hiddenCheck = nullptr;
    QCheckBox *welcomeCheck = nullptr, *localOnlyCheck = nullptr;
    QLineEdit *nicknameEdit = nullptr, *ghLoginEdit = nullptr;
    QCheckBox *aiEnableCheck = nullptr;
    QLabel *aiModelValue = nullptr, *primaryKeyStatus = nullptr;
    QComboBox *effortCombo = nullptr;
    QLineEdit *ollamaEdit = nullptr;
    QLabel *ghAccountStatus = nullptr, *glAccountStatus = nullptr;
    QListWidget *tuiList = nullptr;
    QTableWidget *shortcutTable = nullptr;
    bool syncing = false;

    QWidget *makePage(const QString &title, const QString &subtitle, QVBoxLayout *&outBody) {
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setObjectName("settingsScroll");
        auto host = new QWidget;
        host->setObjectName("settingsPage");
        auto v = new QVBoxLayout(host);
        v->setContentsMargins(24, 20, 24, 24);
        v->setSpacing(14);
        auto head = new QLabel(title);
        head->setObjectName("settingsTitle");
        auto sub = new QLabel(subtitle);
        sub->setObjectName("settingsSubtitle");
        sub->setWordWrap(true);
        v->addWidget(head);
        v->addWidget(sub);
        outBody = v;
        scroll->setWidget(host);
        return scroll;
    }

    QFrame *makeCard(QVBoxLayout *pageLayout, const QString &heading, QVBoxLayout *&cardBody) {
        auto card = new QFrame;
        card->setObjectName("settingsCard");
        auto v = new QVBoxLayout(card);
        v->setContentsMargins(16, 14, 16, 14);
        v->setSpacing(10);
        auto lbl = new QLabel(heading);
        lbl->setObjectName("settingsCardTitle");
        v->addWidget(lbl);
        cardBody = v;
        pageLayout->addWidget(card);
        allCards.append(card);
        return card;
    }

    QWidget *addRow(int pageIndex, QVBoxLayout *cardLayout, const QString &title, const QString &note, QWidget *control) {
        auto row = new QWidget;
        row->setObjectName("settingsRow");
        auto l = new QHBoxLayout(row);
        l->setContentsMargins(0, 4, 0, 4);
        l->setSpacing(16);
        auto textCol = new QVBoxLayout;
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(2);
        auto t = new QLabel(title);
        t->setObjectName("settingsRowTitle");
        textCol->addWidget(t);
        if (!note.isEmpty()) {
            auto n = new QLabel(note);
            n->setObjectName("settingsRowNote");
            n->setWordWrap(true);
            textCol->addWidget(n);
        }
        l->addLayout(textCol, 1);
        if (control)
            l->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
        cardLayout->addWidget(row);
        allRows.append({pageIndex, row, (title + " " + note).toLower()});
        return row;
    }

    void applyFilter(const QString &raw) {
        const auto q = raw.trimmed().toLower();
        if (q.isEmpty()) {
            for (const auto &entry : allRows)
                entry.row->setVisible(true);
            for (auto card : allCards)
                card->setVisible(true);
            for (int i = 0; i < nav->count(); ++i)
                nav->item(i)->setHidden(false);
            return;
        }
        QSet<int> matchingPages;
        for (const auto &entry : allRows) {
            const bool hit = entry.searchKey.contains(q);
            entry.row->setVisible(hit);
            if (hit)
                matchingPages.insert(entry.pageIndex);
        }
        if (qStringMatchesShortcuts(q))
            matchingPages.insert(5);
        for (auto card : allCards) {
            bool anyVisible = false;
            for (auto child : card->findChildren<QWidget *>("settingsRow", Qt::FindDirectChildrenOnly))
                if (!child->isHidden())
                    anyVisible = true;
            card->setVisible(anyVisible);
        }
        int firstMatch = -1;
        for (int i = 0; i < nav->count(); ++i) {
            const bool vis = matchingPages.contains(i);
            nav->item(i)->setHidden(!vis);
            if (vis && firstMatch < 0)
                firstMatch = i;
        }
        if (firstMatch >= 0 && !matchingPages.contains(nav->currentRow()))
            nav->setCurrentRow(firstMatch);
    }

    bool qStringMatchesShortcuts(const QString &q) {
        if (!shortcutTable)
            return false;
        bool any = false;
        for (int r = 0; r < shortcutTable->rowCount(); ++r) {
            const auto a = shortcutTable->item(r, 0) ? shortcutTable->item(r, 0)->text().toLower() : QString();
            const auto b = shortcutTable->item(r, 1) ? shortcutTable->item(r, 1)->text().toLower() : QString();
            const bool hit = q.isEmpty() || a.contains(q) || b.contains(q);
            shortcutTable->setRowHidden(r, !hit);
            any = any || hit;
        }
        return any;
    }

    void buildEditorPage() {
        QVBoxLayout *page = nullptr, *typo = nullptr, *indent = nullptr, *disp = nullptr, *styles = nullptr;
        pages->addWidget(makePage("Editor & Formatting",
                                  "Code typography, indentation defaults, on-save formatting and buffer visuals.", page));
        makeCard(page, "Typography", typo);
        fontCombo = new QComboBox;
        fontCombo->setMinimumWidth(210);
        fontCombo->addItem("Follow desktop / system monospace", QString());
        for (const auto &fam : QFontDatabase::families())
            if (QFontDatabase::isFixedPitch(fam))
                fontCombo->addItem(fam, fam);
        connect(fontCombo, &QComboBox::currentIndexChanged, this, [this] {
            if (!syncing && h.setEditorFont)
                h.setEditorFont(fontCombo->currentData().toString());
        });
        addRow(0, typo, "Editor font family", "Monospace font used in code buffers and inline completions.", fontCombo);

        auto zoomBox = new QWidget;
        auto zl = new QHBoxLayout(zoomBox);
        zl->setContentsMargins(0, 0, 0, 0);
        zl->setSpacing(6);
        auto minus = new QPushButton("−");
        minus->setFixedWidth(30);
        fontSizeLabel = new QLabel("16 px");
        fontSizeLabel->setAlignment(Qt::AlignCenter);
        fontSizeLabel->setMinimumWidth(54);
        auto plus = new QPushButton("+");
        plus->setFixedWidth(30);
        auto resetZoom = new QPushButton("Reset");
        connect(minus, &QPushButton::clicked, this, [this] {
            if (h.adjustZoom) h.adjustZoom(-1);
            refreshValues();
        });
        connect(plus, &QPushButton::clicked, this, [this] {
            if (h.adjustZoom) h.adjustZoom(1);
            refreshValues();
        });
        connect(resetZoom, &QPushButton::clicked, this, [this] {
            if (h.adjustZoom) h.adjustZoom(0);
            refreshValues();
        });
        zl->addWidget(minus);
        zl->addWidget(fontSizeLabel);
        zl->addWidget(plus);
        zl->addWidget(resetZoom);
        addRow(0, typo, "Font size", "Adjust buffer text size relative to the active theme.", zoomBox);

        makeCard(page, "Indentation & Saving", indent);
        indentModeCombo = new QComboBox;
        indentModeCombo->addItem("Spaces", false);
        indentModeCombo->addItem("Tabs", true);
        indentWidthCombo = new QComboBox;
        for (int w : {2, 3, 4, 8})
            indentWidthCombo->addItem(QString::number(w) + " columns", w);
        auto emitIndent = [this] {
            if (!syncing && h.setDefaultIndent)
                h.setDefaultIndent(indentModeCombo->currentData().toBool(), indentWidthCombo->currentData().toInt());
        };
        connect(indentModeCombo, &QComboBox::currentIndexChanged, this, emitIndent);
        connect(indentWidthCombo, &QComboBox::currentIndexChanged, this, emitIndent);
        addRow(0, indent, "Default indentation style", "Used for new buffers and when auto-detection finds no indentation.", indentModeCombo);
        addRow(0, indent, "Default indent width", "Number of spaces per indent step and tab stop width.", indentWidthCombo);

        autoDetectCheck = new QCheckBox;
        connect(autoDetectCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setAutoDetectIndent) h.setAutoDetectIndent(on);
        });
        addRow(0, indent, "Detect indentation from file content", "Inspect existing lines when opening a file.", autoDetectCheck);

        formatSaveCheck = new QCheckBox;
        connect(formatSaveCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setFormatOnSave) h.setFormatOnSave(on);
        });
        addRow(0, indent, "Format on save", "By the file's writing convention, or its language server, before writing to disk.", formatSaveCheck);

        trimSaveCheck = new QCheckBox;
        connect(trimSaveCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setTrimOnSave) h.setTrimOnSave(on);
        });
        addRow(0, indent, "Trim trailing whitespace on save", "Strip trailing spaces and tabs from modified files when saving.", trimSaveCheck);

        makeCard(page, "Editing & Visual Aids", disp);
        pairsCheck = new QCheckBox;
        connect(pairsCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setAutoPairs) h.setAutoPairs(on);
        });
        addRow(0, disp, "Auto-close brackets and quotes", "Insert matching closing delimiters automatically while typing.", pairsCheck);

        viCheck = new QCheckBox;
        connect(viCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setVi) h.setVi(on);
        });
        addRow(0, disp, "Vi modal editing", "Enable normal, insert, visual and :ex commands in all buffers.", viCheck);

        wrapCheck = new QCheckBox;
        connect(wrapCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setWrap) h.setWrap(on);
        });
        addRow(0, disp, "Word wrap", "Wrap long lines at the viewport edge.", wrapCheck);

        wsCheck = new QCheckBox;
        connect(wsCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setWhitespace) h.setWhitespace(on);
        });
        addRow(0, disp, "Show whitespace markers", "Render visible glyphs for spaces and tabs.", wsCheck);

        guidesCheck = new QCheckBox;
        connect(guidesCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setGuides) h.setGuides(on);
        });
        addRow(0, disp, "Show indent guides", "Draw vertical alignment lines across leading indentation.", guidesCheck);

        auto rulerBox = new QWidget;
        auto rl = new QHBoxLayout(rulerBox);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(8);
        rulerCheck = new QCheckBox;
        rulerSpin = new QSpinBox;
        rulerSpin->setRange(40, 200);
        rulerSpin->setSuffix(" col");
        auto emitRuler = [this] {
            rulerSpin->setEnabled(rulerCheck->isChecked());
            if (!syncing && h.setRuler)
                h.setRuler(rulerCheck->isChecked(), rulerSpin->value());
        };
        connect(rulerCheck, &QCheckBox::toggled, this, emitRuler);
        connect(rulerSpin, &QSpinBox::valueChanged, this, emitRuler);
        rl->addWidget(rulerCheck);
        rl->addWidget(rulerSpin);
        addRow(0, disp, "Column ruler", "Draw a vertical line length guide at the chosen column.", rulerBox);

        hintsCheck = new QCheckBox;
        connect(hintsCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setHints) h.setHints(on);
        });
        addRow(0, disp, "Hints and first steps", "One hint at a time in the status bar, gone once its shortcut is a habit, and a short practice file.", hintsCheck);

        makeCard(page, "Writing Conventions", styles);
        if (h.styleLanguages && h.styles)
            for (const auto &language : h.styleLanguages()) {
                auto combo = new QComboBox;
                combo->addItem("None", QString());
                QStringList names;
                for (const auto &c : h.styles(language.key)) {
                    combo->addItem(c.label, c.key);
                    names << c.label;
                }
                const auto key = language.key;
                connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, key] {
                    if (!syncing && h.setStyle) h.setStyle(key, combo->currentData().toString());
                });
                styleCombos.insert(key, combo);
                addRow(0, styles, language.label, key == "c" ? "Weles marks what the convention does otherwise and says why; indentation and Format Document follow it."
                                                             : names.join(", "), combo);
            }
        page->addStretch();
    }

    void buildAppearancePage() {
        QVBoxLayout *page = nullptr, *themes = nullptr, *chrome = nullptr;
        pages->addWidget(makePage("Appearance",
                                  "Editor colour schemes, syntax highlighting palettes and window chrome.", page));
        makeCard(page, "Themes", themes);
        lookCombo = new QComboBox;
        lookCombo->setMinimumWidth(220);
        connect(lookCombo, &QComboBox::currentIndexChanged, this, [this] {
            if (!syncing && h.setLook) {
                h.setLook(lookCombo->currentData().toString());
                refreshValues();
            }
        });
        addRow(1, themes, "Colour theme", "Follow ZORIA's active desktop preset live, or pick an independent editor look.", lookCombo);

        syntaxCombo = new QComboBox;
        syntaxCombo->setMinimumWidth(220);
        connect(syntaxCombo, &QComboBox::currentIndexChanged, this, [this] {
            if (!syncing && h.setSyntaxTheme)
                h.setSyntaxTheme(syntaxCombo->currentData().toString());
        });
        addRow(1, themes, "Syntax highlighting theme", "Override token colours independently of the window palette.", syntaxCombo);

        auto customBox = new QWidget;
        auto cl = new QHBoxLayout(customBox);
        cl->setContentsMargins(0, 0, 0, 0);
        cl->setSpacing(8);
        auto makeThemeBtn = new QPushButton("New JSON Theme…");
        auto openDirBtn = new QPushButton("Open Themes Folder");
        connect(makeThemeBtn, &QPushButton::clicked, this, [this] {
            if (h.createJsonTheme) h.createJsonTheme();
            refreshValues();
        });
        connect(openDirBtn, &QPushButton::clicked, this, [this] {
            if (h.openThemesFolder) h.openThemesFolder();
        });
        cl->addWidget(makeThemeBtn);
        cl->addWidget(openDirBtn);
        addRow(1, themes, "Custom JSON themes", "Create or edit custom theme files in ~/.config/" WELES_DIR "/themes.", customBox);

        makeCard(page, "Window Chrome", chrome);
        trailCheck = new QCheckBox;
        connect(trailCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setShowTrail) h.setShowTrail(on);
        });
        addRow(1, chrome, "Show file & symbol breadcrumb bar", "Display the relative file path and active function/symbol above the buffer.", trailCheck);

        statusCheck = new QCheckBox;
        connect(statusCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setShowStatusBar) h.setShowStatusBar(on);
        });
        addRow(1, chrome, "Show status bar", "Display diagnostics count, language server, cursor position and encoding at the bottom.", statusCheck);
        page->addStretch();
    }

    void buildWorkspacePage() {
        QVBoxLayout *page = nullptr, *zoriaCard = nullptr, *projCard = nullptr, *welcomeCard = nullptr;
        pages->addWidget(makePage(welesZoria ? "ZORIA & Workspace" : "Workspace",
                                  welesZoria ? "Control ZORIA desktop shell integration, project behaviour and the start screen."
                                             : "Project behaviour and the start screen.", page));
        if (welesZoria) buildZoriaCard(page, zoriaCard);
        buildProjectCards(page, projCard, welcomeCard);
    }
    void buildZoriaCard(QVBoxLayout *page, QVBoxLayout *&zoriaCard) {
        makeCard(page, "ZORIA Desktop Integration", zoriaCard);
        zoriaPanelCheck = new QCheckBox;
        zoriaPanelCheck->setObjectName("zoriaPanelToggle");
        connect(zoriaPanelCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setZoriaPanel) h.setZoriaPanel(on);
        });
        addRow(2, zoriaCard, "Show ZORIA panel & desktop actions",
               "Display the ZORIA workspace button in the header bar and the ZORIA menu (INDEX reveal, STRATA tasks, STYX actions). Switch off for a pure standalone editor.",
               zoriaPanelCheck);
        fileServerCheck = new QCheckBox;
        fileServerCheck->setObjectName("fileServerToggle");
        connect(fileServerCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setFileServer) h.setFileServer(on);
        });
        addRow(2, zoriaCard, "Serve windows as files",
               "Like acme: each tab is a folder under $WELES_FS (body, addr, data, ctl, event) that scripts and the shell "
               "can read and write. While a program reads a window's events, STYX hands it Ctrl+Enter.",
               fileServerCheck);
    }
    void buildProjectCards(QVBoxLayout *page, QVBoxLayout *&projCard, QVBoxLayout *&welcomeCard) {
        makeCard(page, "Project & Session", projCard);
        restoreCheck = new QCheckBox;
        connect(restoreCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setRestoreSession) h.setRestoreSession(on);
        });
        addRow(2, projCard, "Restore previous session on startup", "Reopen your last project folder and open tabs when launched without file arguments.", restoreCheck);

        recoverCheck = new QCheckBox;
        recoverCheck->setObjectName("recoverToggle");
        connect(recoverCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setRecover) h.setRecover(on);
        });
        addRow(2, projCard, "Keep copies of unsaved changes", "Saved every few seconds in a private folder and offered again if Weles did not close properly.", recoverCheck);

        autoGitCheck = new QCheckBox;
        connect(autoGitCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setAutoGitRoot) h.setAutoGitRoot(on);
        });
        addRow(2, projCard, "Automatically open Git repository root", "Set the project root when opening a file inside a Git worktree.", autoGitCheck);

        hiddenCheck = new QCheckBox;
        connect(hiddenCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setShowHidden) h.setShowHidden(on);
        });
        addRow(2, projCard, "Show hidden files in sidebar", "Include dotfiles and hidden folders in the project file tree.", hiddenCheck);

        makeCard(page, "Welcome Screen", welcomeCard);
        welcomeCheck = new QCheckBox;
        connect(welcomeCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setShowWelcome) h.setShowWelcome(on);
        });
        addRow(2, welcomeCard, "Show Welcome page when no files are open", "Display greeting, contribution calendar and recent projects on an empty window.", welcomeCheck);

        auto nickBox = new QWidget;
        auto nl = new QHBoxLayout(nickBox);
        nl->setContentsMargins(0, 0, 0, 0);
        nl->setSpacing(6);
        nicknameEdit = new QLineEdit;
        nicknameEdit->setPlaceholderText("Git or system name");
        nicknameEdit->setMinimumWidth(180);
        auto saveNick = new QPushButton("Apply");
        auto applyNick = [this] {
            if (h.setNickname) h.setNickname(nicknameEdit->text());
        };
        connect(saveNick, &QPushButton::clicked, this, applyNick);
        connect(nicknameEdit, &QLineEdit::returnPressed, this, applyNick);
        nl->addWidget(nicknameEdit);
        nl->addWidget(saveNick);
        addRow(2, welcomeCard, "Display name", "Shown in the Welcome page greeting.", nickBox);

        auto ghBox = new QWidget;
        auto gl = new QHBoxLayout(ghBox);
        gl->setContentsMargins(0, 0, 0, 0);
        gl->setSpacing(6);
        ghLoginEdit = new QLineEdit;
        ghLoginEdit->setPlaceholderText("username (empty = local Git)");
        ghLoginEdit->setMinimumWidth(180);
        auto saveGh = new QPushButton("Apply");
        auto applyGh = [this] {
            if (h.setGitHubLogin) h.setGitHubLogin(ghLoginEdit->text().trimmed().remove('@'));
        };
        connect(saveGh, &QPushButton::clicked, this, applyGh);
        connect(ghLoginEdit, &QLineEdit::returnPressed, this, applyGh);
        gl->addWidget(ghLoginEdit);
        gl->addWidget(saveGh);
        addRow(2, welcomeCard, "GitHub handle for contributions", "Fetches public contribution calendar when online; leave blank to count local commits.", ghBox);

        localOnlyCheck = new QCheckBox;
        connect(localOnlyCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setWelcomeLocalOnly) h.setWelcomeLocalOnly(on);
        });
        addRow(2, welcomeCard, "Offline Welcome page (local commits only)", "Never contact GitHub for avatars or contribution squares.", localOnlyCheck);
        page->addStretch();
    }

    void buildAssistantPage() {
        QVBoxLayout *page = nullptr, *genCard = nullptr, *localCard = nullptr, *keysCard = nullptr;
        pages->addWidget(makePage("Assistant",
                                  "Configure local inference servers, external model profiles and keyring credentials.", page));
        makeCard(page, "Assistant Behaviour", genCard);
        aiEnableCheck = new QCheckBox;
        connect(aiEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
            if (!syncing && h.setAiEnabled) h.setAiEnabled(on);
        });
        addRow(3, genCard, "Enable Assistant sidebar tab & menu", "Turn off to hide all in-editor assistant controls.", aiEnableCheck);

        auto modelBox = new QWidget;
        auto ml = new QHBoxLayout(modelBox);
        ml->setContentsMargins(0, 0, 0, 0);
        ml->setSpacing(8);
        aiModelValue = new QLabel;
        auto pickBtn = new QPushButton("Choose Model…");
        connect(pickBtn, &QPushButton::clicked, this, [this] {
            if (h.pickAiModel) h.pickAiModel();
        });
        ml->addWidget(aiModelValue);
        ml->addWidget(pickBtn);
        addRow(3, genCard, "Active model", "Current local or remote model answering code questions.", modelBox);

        effortCombo = new QComboBox;
        for (const auto &lv : QStringList{"low", "medium", "high", "xhigh", "max"})
            effortCombo->addItem(lv, lv);
        connect(effortCombo, &QComboBox::currentIndexChanged, this, [this] {
            if (!syncing && h.setAiEffort) h.setAiEffort(effortCombo->currentData().toString());
        });
        addRow(3, genCard, "Reasoning effort", "Thinking budget sent to models that support effort levels.", effortCombo);

        makeCard(page, "Local Inference", localCard);
        auto ollamaBox = new QWidget;
        auto ol = new QHBoxLayout(ollamaBox);
        ol->setContentsMargins(0, 0, 0, 0);
        ol->setSpacing(6);
        ollamaEdit = new QLineEdit;
        ollamaEdit->setPlaceholderText("http://127.0.0.1:11434");
        ollamaEdit->setMinimumWidth(210);
        auto saveOllama = new QPushButton("Save");
        auto applyOllama = [this] {
            if (h.setAiOllama) h.setAiOllama(ollamaEdit->text());
            refreshValues();
        };
        connect(saveOllama, &QPushButton::clicked, this, applyOllama);
        connect(ollamaEdit, &QLineEdit::returnPressed, this, applyOllama);
        ol->addWidget(ollamaEdit);
        ol->addWidget(saveOllama);
        addRow(3, localCard, "Local server URL", "Address of your local Ollama-compatible inference server.", ollamaBox);

        makeCard(page, "API Credentials (Stored Outside Settings)", keysCard);
        auto primaryBox = new QWidget;
        auto pl = new QHBoxLayout(primaryBox);
        pl->setContentsMargins(0, 0, 0, 0);
        pl->setSpacing(8);
        primaryKeyStatus = new QLabel;
        auto primaryBtn = new QPushButton("Set / Clear Key…");
        connect(primaryBtn, &QPushButton::clicked, this, [this] {
            if (h.editPrimaryAiKey) h.editPrimaryAiKey();
            refreshValues();
        });
        pl->addWidget(primaryKeyStatus);
        pl->addWidget(primaryBtn);
        addRow(3, keysCard, "Anthropic API key", "Stored in a 0600 key file; falls back to $ANTHROPIC_API_KEY.", primaryBox);

        for (const auto &[profile, label] : QList<QPair<QString, QString>>{
                 {"openai", "OpenAI"}, {"google-free", "Gemini (Free tier)"}, {"google-paid", "Gemini (Paid project)"}}) {
            auto box = new QWidget;
            auto bl = new QHBoxLayout(box);
            bl->setContentsMargins(0, 0, 0, 0);
            bl->setSpacing(6);
            auto cfg = new QPushButton("Configure…");
            auto rm = new QPushButton("Remove Key");
            const QString prof = profile, lbl = label;
            connect(cfg, &QPushButton::clicked, this, [this, prof, lbl] {
                if (h.configureProvider) h.configureProvider(prof, lbl);
                refreshValues();
            });
            connect(rm, &QPushButton::clicked, this, [this, prof, lbl] {
                if (h.removeProviderKey) h.removeProviderKey(prof, lbl);
                refreshValues();
            });
            bl->addWidget(cfg);
            bl->addWidget(rm);
            addRow(3, keysCard, label, "Model ID and Secret Service keyring entry.", box);
        }
        page->addStretch();
    }

    void buildAccountsAndTuiPage() {
        QVBoxLayout *page = nullptr, *forges = nullptr, *tuiCard = nullptr;
        pages->addWidget(makePage("Accounts & TUI Apps",
                                  "Git forge device-flow sessions and terminal applications exposed in the desktop launcher.", page));
        makeCard(page, "Git Forges", forges);
        auto ghBox = new QWidget;
        auto ghl = new QHBoxLayout(ghBox);
        ghl->setContentsMargins(0, 0, 0, 0);
        ghl->setSpacing(8);
        ghAccountStatus = new QLabel;
        auto ghBtn = new QPushButton("Manage GitHub…");
        connect(ghBtn, &QPushButton::clicked, this, [this] {
            if (h.openForgeAccount) h.openForgeAccount(true);
            refreshValues();
        });
        ghl->addWidget(ghAccountStatus);
        ghl->addWidget(ghBtn);
        addRow(4, forges, "GitHub account", "Device-flow OAuth verification stored in Secret Service.", ghBox);

        auto glBox = new QWidget;
        auto gll = new QHBoxLayout(glBox);
        gll->setContentsMargins(0, 0, 0, 0);
        gll->setSpacing(8);
        glAccountStatus = new QLabel;
        auto glBtn = new QPushButton("Manage GitLab…");
        connect(glBtn, &QPushButton::clicked, this, [this] {
            if (h.openForgeAccount) h.openForgeAccount(false);
            refreshValues();
        });
        gll->addWidget(glAccountStatus);
        gll->addWidget(glBtn);
        addRow(4, forges, "GitLab account", "Device-flow OAuth verification stored in Secret Service.", glBox);

        makeCard(page, "Terminal & TUI Launcher Entries", tuiCard);
        auto welesTuiBtn = new QPushButton("Add Weles TUI to Launcher");
        connect(welesTuiBtn, &QPushButton::clicked, this, [this] {
            if (h.installWelesTui) h.installWelesTui();
            refreshTuiList();
        });
        addRow(4, tuiCard, "Weles terminal mode", "Create a desktop entry that opens `weles --tui` in a terminal window.", welesTuiBtn);

        auto tuiWrap = new QWidget;
        auto tl = new QVBoxLayout(tuiWrap);
        tl->setContentsMargins(0, 4, 0, 0);
        tl->setSpacing(6);
        tuiList = new QListWidget;
        tuiList->setMaximumHeight(130);
        auto tuiBtns = new QHBoxLayout;
        auto addBtn = new QPushButton("Add TUI App…");
        auto rmBtn = new QPushButton("Remove Selected");
        connect(addBtn, &QPushButton::clicked, this, [this] {
            if (h.addTuiApp) h.addTuiApp();
            refreshTuiList();
        });
        connect(rmBtn, &QPushButton::clicked, this, [this] {
            auto item = tuiList->currentItem();
            if (!item || item->data(Qt::UserRole).toString().isEmpty())
                return;
            tapp::remove(item->data(Qt::UserRole).toString());
            refreshTuiList();
        });
        tuiBtns->addWidget(addBtn);
        tuiBtns->addWidget(rmBtn);
        tuiBtns->addStretch();
        tl->addWidget(tuiList);
        tl->addLayout(tuiBtns);
        tuiCard->addWidget(tuiWrap);
        allRows.append({4, tuiWrap, "tui terminal launcher apps add remove"});
        page->addStretch();
    }

    void buildShortcutsPage() {
        QVBoxLayout *page = nullptr, *scriptsCard = nullptr, *card = nullptr;
        pages->addWidget(makePage("Keyboard Shortcuts",
                                  "All editor commands, custom sequences and their active key bindings (also searchable via Ctrl+Shift+P).", page));
        makeCard(page, "Custom & Scriptable Shortcuts", scriptsCard);
        auto keysBox = new QWidget;
        auto kl = new QHBoxLayout(keysBox);
        kl->setContentsMargins(0, 0, 0, 0);
        kl->setSpacing(8);
        auto editKeysBtn = new QPushButton("Edit keys.json…");
        editKeysBtn->setObjectName("editKeysButton");
        auto reloadKeysBtn = new QPushButton("Reload");
        connect(editKeysBtn, &QPushButton::clicked, this, [this] {
            if (h.editKeys) h.editKeys();
            accept();
        });
        connect(reloadKeysBtn, &QPushButton::clicked, this, [this] {
            if (h.reloadKeys) h.reloadKeys();
            refreshValues();
        });
        kl->addWidget(editKeysBtn);
        kl->addWidget(reloadKeysBtn);
        addRow(5, scriptsCard, "Scriptable bindings & text filters",
               "Rebind commands, chain command sequences or bind external shell filters in ~/.config/" WELES_DIR "/keys.json.",
               keysBox);

        makeCard(page, "Command Reference", card);
        shortcutTable = new QTableWidget(0, 2);
        shortcutTable->setHorizontalHeaderLabels({"Command", "Shortcut"});
        shortcutTable->horizontalHeader()->setStretchLastSection(true);
        shortcutTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        shortcutTable->verticalHeader()->setVisible(false);
        shortcutTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        shortcutTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        shortcutTable->setSelectionMode(QAbstractItemView::SingleSelection);
        shortcutTable->setShowGrid(false);
        shortcutTable->setMinimumHeight(380);
        card->addWidget(shortcutTable);
    }

    void refreshTuiList() {
        if (!tuiList) return;
        tuiList->clear();
        const auto names = tapp::names();
        if (names.isEmpty()) {
            auto empty = new QListWidgetItem("No custom TUI launcher entries registered");
            empty->setFlags(Qt::NoItemFlags);
            tuiList->addItem(empty);
            return;
        }
        for (const auto &n : names) {
            auto it = new QListWidgetItem(n);
            it->setData(Qt::UserRole, n);
            tuiList->addItem(it);
        }
    }

public:
    explicit WelesSettingsDialog(Hooks hooks, QWidget *parent = nullptr) : QDialog(parent), h(std::move(hooks)) {
        setObjectName("welesSettings");
        setWindowTitle("Preferences — Weles");
        resize(880, 620);

        auto root = new QHBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        auto rail = new QFrame;
        rail->setObjectName("settingsRail");
        rail->setFixedWidth(220);
        auto rl = new QVBoxLayout(rail);
        rl->setContentsMargins(12, 14, 12, 14);
        rl->setSpacing(8);
        filterInput->setPlaceholderText("Search settings…");
        filterInput->setClearButtonEnabled(true);
        filterInput->setObjectName("settingsSearch");
        nav->setObjectName("settingsNav");
        for (const auto &label : QStringList{"Editor & Formatting", "Appearance", welesZoria ? "ZORIA & Workspace" : "Workspace",
                                             "Assistant", "Accounts & TUI", "Keyboard Shortcuts"})
            nav->addItem(label);
        rl->addWidget(filterInput);
        rl->addWidget(nav, 1);
        auto closeBtn = new QPushButton("Done");
        connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
        rl->addWidget(closeBtn);

        buildEditorPage();
        buildAppearancePage();
        buildWorkspacePage();
        buildAssistantPage();
        buildAccountsAndTuiPage();
        buildShortcutsPage();

        root->addWidget(rail);
        root->addWidget(pages, 1);

        connect(nav, &QListWidget::currentRowChanged, pages, [this](int row) {
            if (row >= 0 && row < pages->count())
                pages->setCurrentIndex(row);
        });
        connect(filterInput, &QLineEdit::textChanged, this, [this](const QString &q) { applyFilter(q); });
        nav->setCurrentRow(0);
        refreshValues();
    }

    void selectCategory(int index) {
        if (index >= 0 && index < nav->count())
            nav->setCurrentRow(index);
    }

    void setTheme(const apptheme::Theme &t) {
        const QHash<QString, QString> v{
            {"bg", t.bg}, {"chrome", t.bgAlt}, {"raised", t.bgRaised}, {"fg", t.fg}, {"dim", t.fgDim},
            {"faint", t.fgFaint}, {"rule", t.lineDim}, {"line", t.line}, {"accent", t.accent}, {"onAccent", t.onAccent},
            {"hover", apptheme::rgba(t.fg, t.dark ? 0.07 : 0.05)},
            {"soft", apptheme::rgba(t.accent, t.dark ? 0.22 : 0.14)},
            {"field", t.dark ? apptheme::mix(t.bg, t.fg, 0.04) : t.bg},
        };
        QString css = R"(
            QDialog#welesSettings, #settingsPage, #settingsScroll { background: @bg; color: @fg; }
            #settingsRail { background: @chrome; border-right: 1px solid @rule; }
            #settingsNav { background: transparent; border: 0; outline: 0; }
            #settingsNav::item { padding: 8px 10px; border-radius: 7px; color: @fg; margin: 1px 0; }
            #settingsNav::item:hover { background: @hover; }
            #settingsNav::item:selected { background: @soft; color: @fg; font-weight: 600; }
            #settingsTitle { color: @fg; font-size: 20px; font-weight: 600; }
            #settingsSubtitle { color: @dim; font-size: 12px; }
            #settingsCard { background: @chrome; border: 1px solid @rule; border-radius: 11px; }
            #settingsCardTitle { color: @accent; font-size: 12px; font-weight: 600; letter-spacing: 0.4px; }
            #settingsRowTitle { color: @fg; font-weight: 500; }
            #settingsRowNote { color: @dim; font-size: 12px; }
            #welesSettings QPushButton, #welesSettings QComboBox, #welesSettings QSpinBox {
                background: @raised; color: @fg; border: 1px solid @rule; border-radius: 7px; padding: 5px 12px;
            }
            #welesSettings QPushButton:hover, #welesSettings QComboBox:hover { background: @hover; border-color: @line; }
            #welesSettings QComboBox QAbstractItemView { background: @raised; color: @fg; selection-background-color: @accent; selection-color: @onAccent; }
            #welesSettings QLineEdit { background: @field; color: @fg; border: 1px solid @rule; border-radius: 7px; padding: 5px 9px; }
            #welesSettings QLineEdit:focus { border: 1px solid @accent; }
            #welesSettings QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; border: 1px solid @line; background: @field; }
            #welesSettings QCheckBox::indicator:checked { background: @accent; border-color: @accent; }
            #welesSettings QTableWidget, #welesSettings QListWidget { background: @field; color: @fg; border: 1px solid @rule; border-radius: 7px; }
            #welesSettings QHeaderView::section { background: @chrome; color: @dim; border: 0; border-bottom: 1px solid @rule; padding: 5px 8px; font-weight: 600; }
        )";
        for (auto it = v.cbegin(); it != v.cend(); ++it)
            css.replace(QRegularExpression("@" + it.key() + "\\b"), it.value());
        setStyleSheet(css);
    }

    void refreshValues() {
        if (!h.settings) return;
        syncing = true;
        auto &s = *h.settings;
        if (fontSizeLabel && h.fontSize)
            fontSizeLabel->setText(QString("%1 px").arg(h.fontSize()));
        if (fontCombo) {
            const auto fam = s.value("editor/fontFamily").toString();
            const int idx = fontCombo->findData(fam);
            fontCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        if (indentModeCombo)
            indentModeCombo->setCurrentIndex(s.value("editor/useTabs", false).toBool() ? 1 : 0);
        if (indentWidthCombo) {
            const int idx = indentWidthCombo->findData(s.value("editor/indentWidth", 4).toInt());
            indentWidthCombo->setCurrentIndex(idx >= 0 ? idx : 2);
        }
        if (autoDetectCheck) autoDetectCheck->setChecked(s.value("editor/autoDetectIndent", true).toBool());
        if (formatSaveCheck) formatSaveCheck->setChecked(s.value("editor/formatOnSave", false).toBool());
        if (trimSaveCheck) trimSaveCheck->setChecked(s.value("editor/trimOnSave", false).toBool());
        if (pairsCheck) pairsCheck->setChecked(s.value("autoPairs", true).toBool());
        if (viCheck) viCheck->setChecked(s.value("vi", false).toBool());
        if (wrapCheck) wrapCheck->setChecked(s.value("wrap", false).toBool());
        if (wsCheck) wsCheck->setChecked(s.value("whitespace", false).toBool());
        if (guidesCheck) guidesCheck->setChecked(s.value("guides", true).toBool());
        if (hintsCheck) hintsCheck->setChecked(s.value("learn/on", true).toBool());
        for (auto it = styleCombos.cbegin(); it != styleCombos.cend(); ++it)
            it.value()->setCurrentIndex(qMax(0, it.value()->findData(s.value("convention/" + it.key()).toString())));
        if (rulerCheck && rulerSpin) {
            const bool on = s.value("ruler", false).toBool();
            rulerCheck->setChecked(on);
            rulerSpin->setValue(qBound(40, s.value("rulerColumn", 100).toInt(), 200));
            rulerSpin->setEnabled(on);
        }

        if (lookCombo && h.looks && h.look) {
            lookCombo->clear();
            lookCombo->addItem("Follow ZORIA (desktop preset)", QString());
            for (const auto &c : h.looks())
                lookCombo->addItem(c.label, c.key);
            const int idx = lookCombo->findData(h.look());
            lookCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        if (syntaxCombo && h.syntaxThemes) {
            syntaxCombo->clear();
            const bool avail = !h.syntaxAvailable || h.syntaxAvailable();
            syntaxCombo->setEnabled(avail);
            syntaxCombo->addItem(avail ? "Follow colour theme" : "Unavailable (built without syntax library)", QString());
            for (const auto &name : h.syntaxThemes())
                syntaxCombo->addItem(name, name);
            const auto saved = s.value("syntaxTheme").toString();
            const int idx = syntaxCombo->findData(saved);
            syntaxCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        if (trailCheck) trailCheck->setChecked(s.value("ui/showTrail", true).toBool());
        if (statusCheck) statusCheck->setChecked(s.value("ui/showStatusBar", true).toBool());

        if (zoriaPanelCheck) zoriaPanelCheck->setChecked(s.value("ui/zoriaPanel", s.value("ui/zaiacPanel", true)).toBool());
        if (fileServerCheck) fileServerCheck->setChecked(s.value("zoria/fileServer", s.value("zaiac/fileServer", true)).toBool());
        if (restoreCheck) restoreCheck->setChecked(s.value("session/restore", true).toBool());
        if (recoverCheck) recoverCheck->setChecked(s.value("session/recover", true).toBool());
        if (autoGitCheck) autoGitCheck->setChecked(s.value("workspace/autoGitRoot", true).toBool());
        if (hiddenCheck) hiddenCheck->setChecked(s.value("workspace/showHidden", false).toBool());
        if (welcomeCheck) welcomeCheck->setChecked(s.value("welcome/enabled", true).toBool());
        if (nicknameEdit) nicknameEdit->setText(s.value("welcome/nickname").toString());
        if (ghLoginEdit) ghLoginEdit->setText(s.value("welcome/login").toString());
        if (localOnlyCheck) localOnlyCheck->setChecked(s.value("welcome/localOnly", false).toBool());

        if (aiEnableCheck) aiEnableCheck->setChecked(s.value("ai/enabled", true).toBool());
        if (aiModelValue && h.aiModelLabel) aiModelValue->setText(h.aiModelLabel());
        if (effortCombo && h.aiEffort) {
            const int idx = effortCombo->findData(h.aiEffort());
            effortCombo->setCurrentIndex(idx >= 0 ? idx : 1);
        }
        if (ollamaEdit && h.aiOllama) ollamaEdit->setText(h.aiOllama());
        if (primaryKeyStatus && h.hasPrimaryAiKey)
            primaryKeyStatus->setText(h.hasPrimaryAiKey() ? "Saved on disk" : "Not saved (uses env)");

        if (ghAccountStatus) {
            const auto u = s.value("oauth-github/user").toString();
            ghAccountStatus->setText(u.isEmpty() ? "Not signed in" : "@" + u);
        }
        if (glAccountStatus) {
            const auto u = s.value("oauth-gitlab/user").toString();
            glAccountStatus->setText(u.isEmpty() ? "Not signed in" : "@" + u);
        }
        refreshTuiList();
        if (shortcutTable && h.shortcuts) {
            const auto rows = h.shortcuts();
            shortcutTable->setRowCount(rows.size());
            for (int i = 0; i < rows.size(); ++i) {
                shortcutTable->setItem(i, 0, new QTableWidgetItem(rows[i].first));
                shortcutTable->setItem(i, 1, new QTableWidgetItem(rows[i].second));
            }
        }
        syncing = false;
    }
};
