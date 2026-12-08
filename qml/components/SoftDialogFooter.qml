import QtQuick
import QtQuick.Layouts

// Dialog positions a custom footer flush with its bottom edge; the dialog's
// padding applies to content only. Wrap the action row so buttons stay inside
// the rounded background instead of crossing the border.
Item {
    id: root

    default property alias contentData: row.data
    property alias spacing: row.spacing
    property int sideMargin: 20
    property int topMargin: 8
    property int bottomMargin: 20

    implicitHeight: row.implicitHeight + topMargin + bottomMargin

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: root.sideMargin
        anchors.rightMargin: root.sideMargin
        anchors.topMargin: root.topMargin
        anchors.bottomMargin: root.bottomMargin
    }
}
