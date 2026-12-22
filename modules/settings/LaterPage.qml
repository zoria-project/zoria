// LaterPage.qml — a part of the settings window that is built when its page is first turned to, and kept from then on:
// the window opens with one page to build instead of all of them, and going back to a page finds it as it was left.
import QtQuick

Loader {
    property bool here: false          // its page is the one shown
    property bool met: false
    onHereChanged: if (here) met = true
    Component.onCompleted: if (here) met = true
    active: met
    visible: here
}
