pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var available: []
    property var instances: ({})
    property var errors: ({})
    property string status: ""
    readonly property string helper: Quickshell.shellPath("bin/revish-helper")

    function refresh() { if (!scan.running) scan.running = true }
    function setError(id, message) {
        const next = Object.assign({}, errors)
        if (message) next[id] = message
        else delete next[id]
        errors = next
    }
    function enabled(id) { return Config.enabledPlugins.indexOf(id) >= 0 }
    function toggle(id) {
        const item = Settings.schema.find(i => i.key === "enabledPlugins")
        if (!item) return
        const ids = Config.enabledPlugins.filter(x => x !== id)
        if (!enabled(id)) ids.push(id)
        Settings.set(item, ids)
    }
    function unload(id) {
        const instance = instances[id]
        if (!instance) return
        try { if (typeof instance.stop === "function") instance.stop() }
        catch (e) { setError(id, String(e)) }
        instance.destroy()
        const next = Object.assign({}, instances)
        delete next[id]
        instances = next
    }
    function reconcile() {
        if (!Settings.loaded) return
        const allowed = available.filter(p => p.valid && enabled(p.id))
        for (const id of Object.keys(instances))
            if (!allowed.some(p => p.id === id)) unload(id)
        for (const p of allowed) {
            if (instances[p.id] || errors[p.id]) continue
            const component = Qt.createComponent(p.url, Component.PreferSynchronous)
            if (component.status !== Component.Ready) {
                setError(p.id, component.errorString() || "Plugin could not be loaded")
                component.destroy()
                continue
            }
            let instance = null
            try {
                instance = component.createObject(root, { pluginApi: api, pluginId: p.id })
                if (!instance) throw new Error(component.errorString())
                if (typeof instance.start === "function") instance.start()
                const next = Object.assign({}, instances)
                next[p.id] = instance
                instances = next
                setError(p.id, "")
            } catch (e) {
                if (instance) instance.destroy()
                setError(p.id, String(e))
            }
            component.destroy()
        }
    }
    function install(path) {
        if (operation.running || !path.trim()) return
        operation.command = [helper, "plugins", "install", path.trim()]
        operation.running = true
    }
    function remove(id) {
        if (operation.running) return
        if (enabled(id)) toggle(id)
        unload(id)
        operation.command = [helper, "plugins", "remove", id]
        operation.running = true
    }
    QtObject {
        id: api
        readonly property int version: 1
        readonly property var theme: Theme
        function openPanel(key) { Panels.setOpen(key, true) }
        function closePanel(key) { Panels.setOpen(key, false) }
    }
    Connections {
        target: Config
        function onEnabledPluginsChanged() {
            root.errors = ({})
            root.reconcile()
        }
    }
    Connections {
        target: Settings
        function onLoadedChanged() { root.reconcile() }
    }
    Process {
        id: scan
        command: [root.helper, "plugins", "list"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.available = JSON.parse(text); root.reconcile() }
                catch (e) { root.status = "Could not read plugin catalogue: " + e }
            }
        }
    }
    Process {
        id: operation
        stdout: StdioCollector { onStreamFinished: if (text.trim()) root.status = text.trim() }
        stderr: StdioCollector { onStreamFinished: if (text.trim()) root.status = text.trim() }
        onExited: root.refresh()
    }
    Component.onCompleted: refresh()
    Component.onDestruction: { for (const id of Object.keys(instances)) unload(id) }
}
