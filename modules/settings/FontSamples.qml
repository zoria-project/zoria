// Instantiate only the samples in view. Family names stay in the interface
// font so even a symbol font can be identified without guessing.
import QtQuick

ListView {
    id: list
    required property string currentFamily
    required property string interfaceFamily
    required property color ink
    required property color muted
    required property color accent
    required property int pointPixels
    required property string sample
    signal picked(string family)
    readonly property int rowHeight: Math.max(38, pointPixels + 22)
    implicitHeight: Math.min(5, count) * rowHeight
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    highlightMoveDuration: 0
    function selectFirst() {
        currentIndex = count ? 0 : -1
        positionViewAtBeginning()
    }
    function step(by) {
        if (!count) return
        currentIndex = Math.max(0, Math.min(count - 1, currentIndex + by))
        positionViewAtIndex(currentIndex, ListView.Contain)
    }
    function choose() {
        if (currentIndex >= 0 && currentIndex < count) picked(model[currentIndex])
    }
    delegate: Rectangle {
        id: entry
        required property int index
        required property string modelData
        width: list.width
        height: list.rowHeight
        color: ListView.isCurrentItem ? Qt.alpha(list.accent, 0.19)
             : hover.hovered ? Qt.alpha(list.ink, 0.08) : "transparent"
        Accessible.role: Accessible.ListItem
        Accessible.name: modelData
        Accessible.selected: modelData === list.currentFamily
        Accessible.onPressAction: list.picked(modelData)
        Text {
            id: family
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, Math.floor(parent.width * 0.41) - 12)
            text: (entry.modelData === list.currentFamily ? "✓ " : "") + entry.modelData
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.family: list.interfaceFamily
            font.pixelSize: Math.min(15, list.pointPixels)
            color: entry.modelData === list.currentFamily ? list.ink : list.muted
        }
        Text {
            anchors.left: family.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: list.sample
            textFormat: Text.PlainText
            font.family: entry.modelData
            font.pixelSize: list.pointPixels
            color: list.ink
            elide: Text.ElideRight
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: list.picked(entry.modelData) }
    }
}
