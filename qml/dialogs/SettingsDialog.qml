pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChangYou

SoftDialog {
    id: dialog

    width: Math.min(640, Overlay.overlay ? Overlay.overlay.width - 64 : 640)
    height: Math.min(562, Overlay.overlay ? Overlay.overlay.height - 48 : 562)
    title: qsTr("设置")
    readonly property bool compact: height < 548
    onOpened: App.refreshReducedMotion()

    component SectionTitle: Text {
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.bold: true
    }

    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.topMargin: dialog.compact ? 0 : 4
        Layout.bottomMargin: dialog.compact ? 0 : 4
        color: Theme.divider
    }

    contentItem: FormScroll {
        id: form
        ColumnLayout {
            width: form.availableWidth
            spacing: dialog.compact ? 5 : 10

            SectionTitle { text: qsTr("界面主题") }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Repeater {
                    model: [qsTr("樱色晚霞"), qsTr("雨幕蓝调")]
                    delegate: Button {
                        id: choice
                        required property int index
                        required property string modelData
                        readonly property bool rain: index === 1
                        readonly property bool selected: App.blueAccent === rain
                        objectName: rain ? "settings-rain" : "settings-sunset"
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: dialog.compact ? 66 : 84
                        padding: 5
                        hoverEnabled: true
                        Accessible.name: modelData
                        Accessible.role: Accessible.RadioButton
                        Accessible.checked: selected
                        onClicked: App.setBlueAccent(rain)
                        background: Rectangle {
                            color: choice.selected ? Theme.selectedBg : Theme.panelBg
                            border.color: choice.visualFocus || choice.selected ? Theme.accentStrong
                                        : choice.hovered ? Theme.accent : Theme.divider
                            border.width: choice.visualFocus ? 3 : choice.selected ? 2 : 1
                            radius: 12
                        }
                        contentItem: RowLayout {
                            spacing: 6
                            ColumnLayout {
                                Layout.leftMargin: 10
                                Layout.fillWidth: true
                                spacing: 4
                                SectionTitle { text: choice.modelData }
                                HintText {
                                    color: choice.selected ? Theme.accentStrong : Theme.textSecondary
                                    text: choice.selected ? qsTr("使用中") : qsTr("切换主题")
                                }
                            }
                            RoundedImage {
                                Layout.preferredWidth: Math.max(90, choice.width * 0.60)
                                Layout.fillHeight: true
                                source: choice.rain ? Theme.rainArt : Theme.sunsetArt
                                fillMode: Image.PreserveAspectCrop
                                radius: 8
                            }
                        }
                    }
                }
            }

            HintText {
                Layout.fillWidth: true
                color: Theme.textSecondary
                text: App.reducedMotion
                    ? qsTr("已减少动画 · 跟随 Windows 辅助功能中的动画设置")
                    : qsTr("完整动画 · 跟随 Windows 辅助功能中的动画设置")
            }

            Divider {}
            SectionTitle { text: qsTr("存档备份") }

            SoftCheckBox {
                objectName: "settings-auto-backup"
                text: qsTr("退出游戏时，自动备份有变化的存档")
                checked: App.autoBackup
                onToggled: App.setAutoBackup(checked)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                HintText { text: qsTr("每款游戏保留") }
                SoftComboBox {
                    id: retentionCombo
                    objectName: "settings-retention"
                    enabled: !Backup.busy
                    Layout.preferredWidth: 142
                    Layout.preferredHeight: 32
                    model: [qsTr("5 份"), qsTr("10 份"), qsTr("20 份"), qsTr("不限")]
                    readonly property var retentionValues: [5, 10, 20, 0]
                    currentIndex: Math.max(0, retentionValues.indexOf(App.backupRetention))
                    onActivated: (index) => App.setBackupRetention(retentionValues[index])
                    Accessible.name: qsTr("每款游戏保留的备份数")
                }
                HintText {
                    Layout.fillWidth: true
                    color: Theme.textSecondary
                    text: App.backupRetention === 0 ? qsTr("请留意可用磁盘空间。")
                        : qsTr("备份或还原后，自动清理超出数量的旧备份。")
                }
            }

            HintText {
                Layout.fillWidth: true
                color: Theme.textSecondary
                text: qsTr("自动备份需要先定位存档，并从畅游启动游戏。")
            }

            Divider {}
            RowLayout {
                Layout.fillWidth: true
                SectionTitle { text: qsTr("本机数据") }
                Item { Layout.fillWidth: true }
                SoftButton {
                    text: qsTr("打开日志文件夹")
                    onClicked: App.openLogFolder()
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 16
                rowSpacing: 6
                HintText { text: qsTr("数据目录"); color: Theme.textSecondary }
                HintText { Layout.fillWidth: true; text: App.dataDir; elide: Text.ElideMiddle }
                HintText { text: qsTr("日志文件"); color: Theme.textSecondary }
                HintText { Layout.fillWidth: true; text: App.logPath(); elide: Text.ElideMiddle }
            }
        }
    }

    footer: SoftDialogFooter {
        spacing: 10
        HintText {
            Layout.fillWidth: true
            color: Theme.textSecondary
            text: qsTr("畅游 %1  ·  更改自动保存").arg(App.appVersion())
        }
        SoftButton {
            text: qsTr("完成")
            highlighted: true
            onClicked: dialog.close()
        }
    }
}
