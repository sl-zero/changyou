import QtQuick
import QtQuick.Layouts
import ChangYou

// Place errors beside the dialog actions, outside the form's scroll area.
HintText {
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    visible: text.length > 0
    maximumLineCount: 2
    wrapMode: Text.Wrap
    color: Theme.dangerText
    Accessible.role: Accessible.AlertMessage
    Accessible.name: text
}
