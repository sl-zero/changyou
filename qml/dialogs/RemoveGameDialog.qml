import QtQuick
import QtQuick.Layouts
import ChangYou

// Both removal entry points must describe the same data loss. Keep the
// consequences readable even if the full game title spans many lines.
SoftDialog {
    id: dialog

    width: 464
    title: qsTr("从库中移除")
    property string gameId: ""
    property string gameName: ""
    property bool hasDraft: false

    function openFor(id) {
        gameId = id
        gameName = String(App.gameDetails(id).name || "")
        open()
    }

    contentItem: ColumnLayout {
        spacing: 10
        HintText {
            Layout.fillWidth: true
            text: dialog.gameName
            font.pixelSize: Theme.fontBody
            font.bold: true
            wrapMode: Text.Wrap
            maximumLineCount: 2
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("移除后，游玩记录、备注和路径设置会从游戏库中删除。磁盘上的游戏、存档和备份文件会保留。")
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        DialogNotice {
            text: dialog.hasDraft ? qsTr("此页未保存的修改也会丢失。") : ""
        }
    }

    footer: SoftDialogFooter {
        spacing: 10
        Item { Layout.fillWidth: true }
        SoftButton {
            text: qsTr("取消")
            onClicked: dialog.close()
        }
        SoftButton {
            objectName: "remove-confirm"
            text: qsTr("从库中移除")
            destructive: true
            highlighted: true
            onClicked: {
                const id = dialog.gameId
                dialog.close()
                App.removeGame(id)
            }
        }
    }
}
