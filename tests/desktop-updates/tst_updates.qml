import QtQuick
import QtTest
import "../../services/PresetMemory.js" as Memory
import "../../modules/desktop"

TestCase {
    name: "DesktopUpdates"
    when: windowShown
    visible: true
    width: 200
    height: 200
    HareSprite { id: rabbit }
    function test_rabbit() {
        rabbit.play("dance")
        compare(rabbit.pose, "dance")
        tryVerify(() => rabbit.frame >= 2, 1500)
        rabbit.sleeping = true
        compare(rabbit.pose, "settle")
        rabbit.play("walk")
        compare(rabbit.pose, "settle")
        rabbit.still = true
        compare(rabbit.pose, "rest")
        compare(rabbit.recline, 10)
    }
    function test_presets() {
        const a = { name: "A", values: { "config.barHeight": 38 } }
        const b = { name: "B", values: { "config.barHeight": 50 } }
        function change(n) {
            return [{ id: "config.barHeight", item: {target:"config"}, now:n },
                    { id: "config.dockPins", item: {target:"config",noPreset:true}, now:["app"] }]
        }
        let m = Memory.remember({}, "A", change(44))
        compare(Memory.resolve(m,b)["config.barHeight"], 50)
        m = JSON.parse(JSON.stringify(Memory.remember(m, "B", change(52))))
        compare(Memory.resolve(m,a)["config.barHeight"], 44)
        verify(!("config.dockPins" in Memory.resolve(m,a)))
        m = Memory.remember(m, "A", [])
        compare(Memory.resolve(m,a)["config.barHeight"], 38)
        compare(Memory.resolve(m,b)["config.barHeight"], 52)
    }
}
