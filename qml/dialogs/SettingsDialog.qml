import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChangYou

// MVP settings: diagnostics plus the persisted backup-retention choice and the
// Windows-followed motion preference. Window geometry and sort mode persist
// through the same settings.json but are edited via the window/library.
SoftDialog {
    id: dialog

    width: Math.min(640, Overlay.overlay ? Overlay.overlay.width - 64 : 640)
    height: Math.min(608, Overlay.overlay ? Overlay.overlay.height - 48 : 608)
    title: qsTr("设置")

    // Pick up a Windows setting change made while the app was running.
    onOpened: App.refreshReducedMotion()

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: qsTr("常规")
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: Theme.fontBody
            font.bold: true
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 18
            rowSpacing: 10

            Text {
                text: qsTr("数据目录")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontCaption
            }

            Text {
                Layout.fillWidth: true
                text: App.dataDir
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WrapAnywhere
            }

            Text {
                text: qsTr("日志文件")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontCaption
            }

            Text {
                Layout.fillWidth: true
                text: App.logPath()
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WrapAnywhere
            }

            Text {
                text: qsTr("版本")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontCaption
            }

            Text {
                text: App.appVersion()
                color: Theme.text
                font.pixelSize: Theme.fontCaption
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "#1A000000"
        }

        Text {
            text: qsTr("备份保留")
            color: Theme.text
            font.pixelSize: Theme.fontBody
            font.bold: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            SoftComboBox {
                id: retentionCombo
                Layout.preferredWidth: 180
                Layout.preferredHeight: 32
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                model: [qsTr("保留 5 份"), qsTr("保留 10 份"),
                    qsTr("保留 20 份"), qsTr("不限（不自动删除）")]
                readonly property var retentionValues: [5, 10, 20, 0]
                currentIndex: Math.max(0,
                    retentionValues.indexOf(App.backupRetention))
                onActivated: (index) =>
                    App.setBackupRetention(retentionValues[index])
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("每次备份/还原后自动清理最旧的 zip；手动删除与打开备份文件夹在备份窗口内。")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }
        }

        SoftCheckBox {
            text: qsTr("游戏退出后自动备份有变化的存档（需先配置存档路径）")
            checked: App.autoBackup
            onToggled: App.setAutoBackup(checked)
        }

        Text {
            text: qsTr("减少动画")
            color: Theme.text
            font.pixelSize: Theme.fontBody
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("动画效果自动跟随 Windows 系统设置"
                      + "（辅助功能 → 视觉效果 → 动画效果）。"
                      + "打开本页时会重新读取系统设置。")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            text: App.reducedMotion
                ? qsTr("当前状态：已减少动画（无位移动画，仅保留淡入淡出）")
                : qsTr("当前状态：完整动画（淡入 + 轻微位移）")
            color: Theme.text
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
        }

        Text {
            text: qsTr("主色调")
            color: Theme.text
            font.pixelSize: Theme.fontBody
            font.bold: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            SoftButton {
                text: qsTr("樱花粉")
                highlighted: !App.blueAccent
                Layout.preferredWidth: 116
                Layout.preferredHeight: 32
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.bold: true
                onClicked: App.setBlueAccent(false)

                contentItem: Text {
                    text: parent.text
                    color: parent.highlighted ? "#FFFFFF" : Theme.text
                    font: parent.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 10
                    color: parent.highlighted
                        ? Theme.accentStrong : Theme.surfaceStrong
                    border.width: 1
                    border.color: parent.highlighted
                        ? Theme.accentStrong : Theme.divider
                }
            }

            SoftButton {
                text: qsTr("浅蓝")
                highlighted: App.blueAccent
                Layout.preferredWidth: 116
                Layout.preferredHeight: 32
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.bold: true
                onClicked: App.setBlueAccent(true)

                contentItem: Text {
                    text: parent.text
                    color: parent.highlighted ? "#FFFFFF" : Theme.text
                    font: parent.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 10
                    color: parent.highlighted
                        ? Theme.accentStrong : Theme.surfaceStrong
                    border.width: 1
                    border.color: parent.highlighted
                        ? Theme.accentStrong : Theme.divider
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("立即生效，并随设置持久化。")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontCaption
            }
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("更多设置将在后续版本提供。")
            color: Theme.textMuted
            font.pixelSize: Theme.fontCaption
        }

        Item { Layout.fillHeight: true }
    }

    footer: SoftDialogFooter {
        spacing: 10

        Item { Layout.fillWidth: true }

        SoftButton {
            text: qsTr("关闭")
            highlighted: true
            onClicked: dialog.close()
        }
    }
}
