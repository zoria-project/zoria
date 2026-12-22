// Exercise the engine and its actual approval loop without a model, socket or FUSE.
#include "../src/engine.hpp"
#include <QTemporaryDir>
#include <cassert>

using namespace engine;
namespace engine {
struct NoxFsTest {
    static void run(const QString& base) {
        const auto mount = base + "/desktop";
        QDir dir(base);
        for (auto path : {"work", "desktop/win/2", "desktop/clip", "desktop/pins", "desktop/tasks"})
            assert(dir.mkpath(path));
        auto put = [&](QString path, QByteArray bytes) {
            QFile f(mount + "/" + path);
            assert(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size());
        };
        put("workspace", "2\n");
        put("win/2/app", "weles\n");
        put("clip/now", "private-clipboard\n");
        put("tasks/example", "test\n");
        assert(QFile::link(mount + "/win/2", mount + "/win/current"));
        Agent agent("", base + "/work", "");
        agent.polOutside = "allow";
        auto attach = [&](QString path) {
            agent.command({{"cmd","zoriafs"}, {"path",path}, {"quiet",true}});
        };
        attach(mount);
        QStringList recent;
        auto call = [&](QString name, QJsonObject args) { return agent.runTool(name, args, recent); };
        auto answer = [&](QString choice) {
            agent.command({{"cmd","approve"}, {"id",QString("c%1").arg(agent.seq+1)}, {"answer",choice}});
        };
        assert(call("read", {{"path","/zoria/win/current/app"}}).text.contains("weles"));
        assert(!call("ls", {{"path","/zoria"}}).text.contains("clip"));
        assert(!call("read", {{"path",mount+"/clip/now"}}).ok);
        assert(!call("write", {{"path","/zoria/workspace"},{"content","8"}}).ok);
        assert(!call("zoria", {{"path","clip/now"},{"value","x"}}).ok);
        assert(call("grep", {{"path","/zoria"},{"pattern","private-clipboard"}}).text == "(no matches)");
        auto change = [&](QString value) { return call("zoria", {{"path","workspace"},{"value",value}}); };
        answer("deny");
        assert(!change("4").ok);
        answer("always");
        assert(change("3").ok);
        assert(change("4").ok);
        attach("");
        assert(!call("read", {{"path","/zoria/workspace"}}).ok);
        attach(mount);
        answer("deny");
        assert(!change("5").ok);
        QTimer::singleShot(0, [&] {
            attach("");
            attach(mount);
            agent.command({{"cmd","approve"},{"id",QString("c%1").arg(agent.seq)},{"answer","always"}});
        });
        assert(!change("6").ok);
        QFile ws(mount+"/workspace");
        assert(ws.open(QIODevice::ReadOnly) && ws.readAll()=="4\n");
        answer("once");
        assert(call("zoria", {{"op","touch"},{"path","pins/weles"}}).ok);
        answer("once");
        assert(call("zoria", {{"op","rm"},{"path","tasks/example"}}).ok);
        assert(dir.exists("desktop/pins/weles") && !dir.exists("desktop/tasks/example"));
    }
};
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    assert(tmp.isValid());
    NoxFsTest::run(tmp.path());
}
