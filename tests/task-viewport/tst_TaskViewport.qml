import QtQuick
import QtTest
import "../../modules/bar"

TestCase {
    name: "TaskViewport"
    TaskViewport {
        id: strip
        height: 38
        taskCount: 5
        iconSize: 22
        labelSize: 12
        wantLabels: true
        adaptive: true
        contentWidth: taskCount * (tileWidth(labels ? 130 : 44) + gap) - gap
    }

    function test_module_pressure() {
        strip.adaptive = true
        strip.wantLabels = true
        strip.taskCount = 5
        strip.width = 150
        compare(strip.fittedIconSize, 19)
        verify(!strip.labels)
        strip.width = 100
        compare(strip.fittedIconSize, 18)
        verify(strip.interactive)
        strip.width = 600
        compare(strip.fittedIconSize, 22)
        verify(strip.labels)
        verify(!strip.interactive)
        strip.keepNames = true
        strip.iconSize = 0
        strip.width = 100
        verify(strip.labels)
        verify(strip.interactive)
        strip.keepNames = false
        strip.iconSize = 22
    }

    function test_resize() {
        strip.width = 700
        verify(strip.labels)
        compare(strip.tileWidth(130), 130)
        strip.width = 432
        compare(strip.tileWidth(130), 84)
        verify(strip.labels)
        strip.width = 202
        verify(!strip.labels)
        compare(strip.tileWidth(44), 38)
        verify(!strip.interactive)
        strip.width = 100
        verify(strip.interactive)
        compare(strip.tileWidth(44), 26)
        strip.contentX = 42
        strip.width = 700
        compare(strip.contentX, 0)
        verify(strip.labels)
        strip.wantLabels = false
        verify(!strip.labels)
        strip.adaptive = false
        strip.width = 40
        compare(strip.tileWidth(44), 44)
        strip.taskCount = 0
        verify(isFinite(strip.slotWidth))
    }
}
