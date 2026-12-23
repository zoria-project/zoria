// foldericon.hpp — which icon a folder that names its own (Icon= in its .directory) is drawn with.
// A "-symbolic" name is a line drawing made for 16 to 24 pixels: in the big view it stood tiny among the other folders, and
// when the theme has none, it came from another theme altogether. Such a name means its full counterpart when the theme
// itself has one as large as its folders, and else nothing: the theme's plain folder, as its neighbours are.
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QSettings>
#include <algorithm>

namespace foldericon {

// how large the theme in use itself draws that name, in pixels: 0 when only the themes it inherits from have it
inline int reach(const QString& name) {
    static QHash<QString, int> known;
    const QString theme = QIcon::themeName(), key = theme + "/" + name;
    if (auto it = known.constFind(key); it != known.constEnd()) return *it;
    int most = 0;
    for (const QString& root : QIcon::themeSearchPaths()) {
        const QString base = root + "/" + theme;
        if (theme.isEmpty() || !QFileInfo(base).isDir()) continue;
        const QSettings index(base + "/index.theme", QSettings::IniFormat);
        for (const QString& entry : index.value("Icon Theme/Directories").toStringList()) {
            const QString dir = entry.trimmed();
            for (const char* ext : {".svg", ".png", ".svgz"}) {
                if (!QFileInfo::exists(base + "/" + dir + "/" + name + ext)) continue;
                const int size = std::max(1, index.value(dir + "/Size").toInt());
                most = std::max(most, index.value(dir + "/Type").toString() == "Scalable" ? std::max(size, index.value(dir + "/MaxSize").toInt()) : size);
            }
        }
        if (most) break;
    }
    return known[key] = most;
}
inline QString drawn(const QString& own) {
    if (own.startsWith('/') || !own.endsWith("-symbolic")) return own;
    const QString full = own.chopped(int(sizeof "-symbolic") - 1);
    // a theme may have the full name as a small drawing too (ColorFlow: 16 to 24 pixels, its plain folder up to 512)
    const int size = reach(full);
    return size && size >= std::min(48, reach("folder")) ? full : QString();
}

}  // namespace foldericon
