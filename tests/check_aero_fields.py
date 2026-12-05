"""Check AERO form value conversion without loading desktop services or user state."""
import os
os.environ['QT_QPA_PLATFORM'] = 'offscreen'
from pathlib import Path
from PySide6.QtGui import QGuiApplication
from PySide6.QtQml import QQmlEngine, QQmlComponent
from PySide6.QtCore import QUrl
app = QGuiApplication([])
engine = QQmlEngine()
component = QQmlComponent(engine)
base = Path(__file__).resolve().parents[1] / 'modules/settings'
component.setData(b'''
import QtQuick
import QtQuick.Controls.Basic
AeroSettingRow {
    width: 600
    setting: ({label: "Delay", type: "real", min: 0, max: 10, step: 0.125})
    value: 1.375
    property int edits: 0
    onEdited: edits++
    function verify() {
        const spin = children[3]
        if (spin.value !== 1375 || spin.stepSize !== 125) throw new Error("Precision lost")
        if (spin.valueFromText(spin.textFromValue(1375, spin.locale), spin.locale) !== 1375)
            throw new Error("Locale roundtrip failed")
        setting = {label: "Enabled", type: "bool"}
        value = "false"
        if (children[1].checked) throw new Error("String false is checked")
        value = true
        if (!children[1].checked) throw new Error("Boolean true is unchecked")
        if (edits !== 0) throw new Error("Loading values emitted a write")
        const field = children.find(child => child.objectName === "aeroTextField")
        setting = {label: "Color", type: "color"}
        value = "#112233"
        field.text = "not a color"
        field.commit()
        if (edits !== 0) throw new Error("Invalid color was written")
        field.text = "#80112233"
        field.commit()
        if (edits !== 1) throw new Error("Valid alpha color was rejected")
        setting = {label: "Folders", type: "list"}
        value = ["one", "two"]
        if (textValue() !== "one, two") throw new Error("List format failed")
        setting = {label: "Icons", type: "icon"}
        choices = [{value: "@mono", label: "Mono"}, "Breeze"]
        value = "@mono"
        const combo = children[2]
        if (combo.currentIndex !== 0 || combo.currentText !== "Mono") throw new Error("Icon label/value mismatch")
        if (choiceValue(choices[0]) !== "@mono") throw new Error("Icon identifier lost")
        return true
    }
}
''', QUrl.fromLocalFile(str(base / 'FieldProbe.qml')))
if component.isError():
    raise RuntimeError('\n'.join(e.toString() for e in component.errors()))
obj = component.create()
if obj is None:
    raise RuntimeError('\n'.join(e.toString() for e in component.errors()))
assert obj.verify()
print('PASS AERO precision, locale conversion, boolean state, text/color validation and icon identifiers')
obj.deleteLater()
