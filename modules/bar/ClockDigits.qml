// ClockDigits.qml: the hours and minutes of the clock on a side bar. A file of its own: a running shell cannot take up a new
// inline component of a file it has already loaded, and would lose its bar at the update.
import QtQuick
import qs.config

Text {
    textFormat: Text.PlainText
    font.family: Theme.fontDisplay
    font.features: ({ "tnum": 1 })
    font.weight: Theme.tonal ? Font.DemiBold : Font.Normal
}
