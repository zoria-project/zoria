import QtQuick
import QtTest
import "../../components"

TestCase {
    name: "SceneDetails"
    when: windowShown
    width: 640; height: 360
    visible: true

    SceneDetails {
        id: scene
        width: 640; height: 360
        picture: "vesper-supper-quiet.png"
        animate: true
    }
    function init() {
        scene.width = 640
        scene.height = 360
        scene.picture = "vesper-supper-quiet.png"
        scene.animate = true
    }
    function test_crop() {
        compare(scene.scene, "candles")
        const plane = scene.children[0]
        const centre = plane.children[1]
        compare(centre.mapToItem(scene, 0, 0), Qt.point(206,262))
        scene.width = 360
        compare(centre.mapToItem(scene, 0, 0), Qt.point(66,262))
        scene.width = 640
        scene.height = 300
        compare(centre.mapToItem(scene, 0, 0), Qt.point(206,232))
    }
    function test_presets() {
        for (const suffix of [".png","-quiet.png"]) {
            for (const name of ["vesper","ashen","lantern"]) {
                scene.picture = name+"-supper"+suffix
                compare(scene.scene, "candles")
            }
            scene.picture = "carbon-servers"+suffix
            compare(scene.scene, "servers")
            scene.picture = "ghost-neon"+suffix
            compare(scene.scene, "neon")
        }
        scene.picture = "custom-supper.png"
        verify(!scene.visible)
    }
    function test_pause() {
        const first = scene.tick
        tryVerify(() => scene.tick !== first)
        scene.animate = false
        verify(!scene.visible)
        const paused = scene.tick
        wait(360)
        compare(scene.tick, paused)
        scene.animate = true
        tryVerify(() => scene.tick !== paused)
    }
}
