// foldericon.hpp — which icon a folder that names its own (Icon= in its .directory) is drawn with.
// A "-symbolic" name is a line drawing made for 16 to 24 pixels: in the big view it stood tiny among the other folders, and
// when the theme has none, it came from another theme altogether. Such a name means its full counterpart when the theme
// itself has one, and else nothing: the theme's plain folder, as its neighbours are.
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QSettings>

namespace foldericon {

// has the theme in use a file of that name, not one of the themes it inherits from?
inline bool ownInTheme(const QString& name) {
    static QHash<QString, bool> known;
    const QString theme = QIcon::themeName(), key = theme + "/" + name;
    if (auto it = known.constFind(key); it != known.constEnd()) return *it;
    bool found = false;
    for (const QString& root : QIcon::themeSearchPaths()) {
        const QString base = root + "/" + theme;
        if (theme.isEmpty() || !QFileInfo(base).isDir()) continue;
        for (const QString& dir : QSettings(base + "/index.theme", QSettings::IniFormat).value("Icon Theme/Directories").toStringList())
            for (const char* ext : {".svg", ".png", ".svgz"})
                found = found || QFileInfo::exists(base + "/" + dir.trimmed() + "/" + name + ext);
        if (found) break;
    }
    return known[key] = found;
}
inline QString drawn(const QString& own) {
    if (own.startsWith('/') || !own.endsWith("-symbolic")) return own;
    const QString full = own.chopped(int(sizeof "-symbolic") - 1);
    return ownInTheme(full) ? full : QString();
}

}  // namespace foldericon
