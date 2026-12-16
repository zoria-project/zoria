import QtQuick
import QtTest
import "../../modules/desktop"
import "../../modules/settings"

TestCase {
    id: test
    name: "Navigation"
    visible: true
    when: windowShown
    width: 420; height: 300
    property string last: ""
    DesktopList {
        id: list
        width: 80; height: 62
        model: [{path:"/"}, {path:"/tmp/with spaces.pdf", shortcut:true}, {path:"trash:///"}]
        delegate: Item { width: 80; height: 50 }
        onPreviewEntry: e => test.last = "preview " + e.path
        onOpenEntry: e => test.last = "open " + e.path
        onMenuEntry: e => test.last = "menu " + e.path
    }
    function test_selection() {
        list.forceActiveFocus()
        keyClick(Qt.Key_Down)
        compare(list.selected, 0)
        keyClick(Qt.Key_Down)
        compare(list.selected, 1)
        keyClick(Qt.Key_Space)
        compare(last, "preview /tmp/with spaces.pdf")
        keyClick(Qt.Key_Return)
        compare(last, "open /tmp/with spaces.pdf")
        keyClick(Qt.Key_F10, Qt.ShiftModifier)
        compare(last, "menu /tmp/with spaces.pdf")
        list.model = list.model.slice(1)
        compare(list.selected, 0)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Space)
        compare(last, "menu /tmp/with spaces.pdf")
        keyClick(Qt.Key_Escape)
        compare(list.selected, -1)
    }
    FontSamples {
        id: samples
        y: 80; width: 420
        currentFamily: "Noto Serif"
        interfaceFamily: "Noto Sans"
        ink: "#eeeeee"; muted: "#aaaaaa"; accent: "#2266aa"
        pointPixels: 16
        sample: "Zażółć gęślą jaźń"
        model: ["Noto Serif", "BlexMono Nerd Font", "monospace"]
        onPicked: family => test.last = family
    }
    function test_samples() {
        samples.selectFirst()
        samples.step(1)
        samples.choose()
        compare(last, "BlexMono Nerd Font")
        samples.step(8)
        compare(samples.currentIndex, 2)
        samples.model = []
        samples.selectFirst()
        samples.choose()
        compare(last, "BlexMono Nerd Font")
    }
}
