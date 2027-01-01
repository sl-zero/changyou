pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import ChangYou

// Editable game properties. Read-only counters/timestamps come from the
// stored library entry; saving goes through App.saveGame so the core library
// stays the source of truth. The exe and save-path "打开" actions only reveal
// folders in Explorer; they never modify files.
SoftDialog {
    id: dialog

    width: Math.min(820, Overlay.overlay ? Overlay.overlay.width - 64 : 820)
    height: Math.min(720, Overlay.overlay ? Overlay.overlay.height - 48 : 720)
    title: qsTr("游戏属性")

    property string gameId: ""
    property var details: ({})
    property string errorText: ""
    property string originalForm: ""
    property string pendingAction: ""
    customDismiss: true
    onDismissRequested: requestAction("close")

    Shortcut {
        sequence: "Escape"
        enabled: dialog.opened && !saveChanges.visible && !removeConfirm.visible
        onActivated: dialog.requestAction("close")
    }

    // Relative path under the data directory (same format as the library).
    property string coverPath: ""
    property string coverUrl: ""
    // Read-only compatibility state produced by the controller. Editing the
    // executable path above clears both once the new file exists.
    readonly property bool executableMissing: details.missing === true
    readonly property string launchNote: details.launchNote
        ? String(details.launchNote) : ""

    // Main opens the save-location wizard for this game.
    signal locateSaveRequested(string gameId)
    // Main closes properties and opens BackupDialog for this game.
    signal backupRequested(string gameId)
    signal quitRequested()

    ListModel {
        id: savePathModel
    }

    function formatPlaytime(seconds) {
        const total = Math.max(0, Math.floor(Number(seconds) || 0))
        if (total <= 0) return qsTr("尚未游玩")
        const hours = Math.floor(total / 3600)
        const minutes = Math.floor((total % 3600) / 60)
        if (hours > 0) {
            return minutes > 0
                ? qsTr("%1 小时 %2 分").arg(hours).arg(minutes)
                : qsTr("%1 小时").arg(hours)
        }
        if (minutes > 0) return qsTr("%1 分钟").arg(minutes)
        return qsTr("不足 1 分钟")
    }

    function formatDate(iso) {
        if (!iso) return qsTr("无")
        const date = new Date(iso)
        if (isNaN(date.getTime())) return String(iso)
        return Qt.formatDateTime(date, "yyyy-MM-dd HH:mm")
    }

    function openFor(id) {
        gameId = id
        details = App.gameDetails(id)
        errorText = ""
        pendingAction = ""

        nameField.text = details.name ? details.name : ""
        executableField.text = details.executable ? details.executable : ""
        argumentsField.text = details.arguments ? details.arguments : ""
        workingDirectoryField.text = details.workingDirectory
            ? details.workingDirectory : ""
        notesArea.text = details.notes ? details.notes : ""
        favoriteBox.checked = !!details.favorite
        coverPath = details.coverPath ? details.coverPath : ""
        coverUrl = details.coverUrl ? details.coverUrl : ""

        savePathModel.clear()
        const paths = details.savePaths ? details.savePaths : []
        for (var i = 0; i < paths.length; ++i) {
            savePathModel.append({
                "path": String(paths[i].path),
                "label": paths[i].label ? String(paths[i].label) : qsTr("其他"),
                "primary": !!paths[i].primary
            })
        }

        nameField.cursorPosition = 0
        notesArea.cursorPosition = 0
        originalForm = JSON.stringify(formData())
        open()
    }

    function chooseCover(url) {
        const imported = App.importCover(url)
        if (String(imported).length > 0) {
            coverPath = imported
            coverUrl = App.fileUrl(imported)
            errorText = ""
        }
    }

    function addSaveFolder(url) {
        const path = App.localPath(url)
        if (path.length === 0) return
        for (var i = 0; i < savePathModel.count; ++i) {
            if (App.sameSaveFolder(savePathModel.get(i).path, path)) {
                errorText = qsTr("已经添加过这个文件夹。")
                return
            }
        }
        errorText = ""
        savePathModel.append({
            "path": path,
            "label": qsTr("其他"),
            "primary": savePathModel.count === 0
        })
    }

    function removePath(row) {
        errorText = ""
        const primary = savePathModel.get(row).primary
        savePathModel.remove(row)
        if (primary && savePathModel.count > 0) setPrimary(0)
    }

    function setPrimary(row) {
        for (var i = 0; i < savePathModel.count; ++i) {
            savePathModel.setProperty(i, "primary", i === row)
        }
    }

    function collectSavePaths() {
        const paths = []
        for (var i = 0; i < savePathModel.count; ++i) {
            const row = savePathModel.get(i)
            paths.push({
                "path": String(row.path),
                "label": String(row.label),
                "primary": !!row.primary
            })
        }
        return paths
    }

    function guardQuit() {
        if (!visible || JSON.stringify(formData()) === originalForm) return false
        if (!saveChanges.visible && !removeConfirm.visible) requestAction("quit")
        return true
    }

    function requestAction(action) {
        if (JSON.stringify(formData()) === originalForm) {
            finishAction(action)
            return
        }
        pendingAction = action
        saveChanges.open()
    }

    function finishAction(action) {
        if (action === "locate") locateSaveRequested(gameId)
        else if (action === "backup") backupRequested(gameId)
        else {
            close()
            if (action === "quit") quitRequested()
        }
    }

    function save(action) {
        if (nameField.text.trim().length === 0) {
            errorText = qsTr("请填写游戏名称。")
            nameField.forceActiveFocus()
            contentScroll.reveal(nameField)
            return
        }
        if (executableField.text.trim().length === 0) {
            errorText = qsTr("请填写可执行文件路径。")
            executableField.forceActiveFocus()
            contentScroll.reveal(executableField)
            return
        }

        errorText = ""
        if (App.saveGame(formData())) finishAction(action)
    }

    function formData() {
        return {
            "id": dialog.gameId,
            "name": nameField.text,
            "executable": executableField.text,
            "arguments": argumentsField.text,
            "workingDirectory": workingDirectoryField.text,
            "coverPath": dialog.coverPath,
            "savePaths": dialog.collectSavePaths(),
            "notes": notesArea.text,
            "favorite": favoriteBox.checked
        }
    }

    FileDialog {
        id: coverDialog
        title: qsTr("选择封面图片")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("图片 (*.png *.jpg *.jpeg *.webp *.bmp)")]
        onAccepted: dialog.chooseCover(selectedFile)
    }

    FileDialog {
        id: executableDialog
        title: qsTr("选择游戏可执行文件")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("可执行文件 (*.exe)")]
        onAccepted: executableField.text = App.localPath(selectedFile)
    }

    FolderDialog {
        id: saveFolderDialog
        title: qsTr("选择存档文件夹")
        onAccepted: dialog.addSaveFolder(selectedFolder)
    }

    SoftDialog {
        id: saveChanges
        objectName: "property-changes"
        width: 490
        title: qsTr("保存修改吗？")
        contentItem: Text {
            text: dialog.pendingAction === "quit" ? qsTr("退出畅游前要保存这次修改吗？")
                : dialog.pendingAction === "close" ? qsTr("游戏属性有尚未保存的修改。")
                : qsTr("下一步会使用已保存的游戏属性和存档路径。")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        footer: SoftDialogFooter {
            spacing: 10
            SoftButton {
                objectName: "discard-changes"
                text: qsTr("放弃修改")
                destructive: true
                onClicked: {
                    saveChanges.close()
                    dialog.finishAction(dialog.pendingAction)
                }
            }
            Item { Layout.fillWidth: true }
            SoftButton {
                text: qsTr("继续编辑")
                onClicked: saveChanges.close()
            }
            SoftButton {
                objectName: "save-continue"
                text: dialog.pendingAction === "quit" ? qsTr("保存并退出")
                    : dialog.pendingAction === "close" ? qsTr("保存并关闭") : qsTr("保存并继续")
                highlighted: true
                onClicked: {
                    saveChanges.close()
                    dialog.save(dialog.pendingAction)
                }
            }
        }
    }

    RemoveGameDialog {
        id: removeConfirm
        objectName: "remove-in-editor"
    }

    onClosed: {
        saveChanges.close()
        removeConfirm.close()
    }

    Connections {
        target: App

        function onGameRemoved(id) {
            if (id === dialog.gameId) {
                removeConfirm.close()
                dialog.close()
            }
        }

        function onErrorOccurred(message) {
            if (!dialog.opened) return
            dialog.errorText = message
        }
    }

    contentItem: FormScroll {
        id: contentScroll

        ColumnLayout {
            width: contentScroll.availableWidth
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Rectangle {
                    Layout.preferredWidth: 120
                    Layout.preferredHeight: 160
                    radius: 10
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: "#22000000"

                    Image {
                        id: coverPreview
                        anchors.fill: parent
                        anchors.margins: 4
                        source: dialog.coverUrl
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        visible: status === Image.Ready
                    }

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 16
                        visible: coverPreview.status !== Image.Ready
                        text: qsTr("暂无封面")
                        color: Theme.textMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 7

                    Text {
                        text: qsTr("游戏名称")
                        color: Theme.text
                        font.pixelSize: Theme.fontCaption
                        font.bold: true
                    }

                    SoftTextField {
                        id: nameField
                        objectName: "property-name"
                        Layout.fillWidth: true
                        placeholderText: qsTr("例如：示例游戏")
                    }

                    Text {
                        text: qsTr("可执行文件")
                        color: Theme.text
                        font.pixelSize: Theme.fontCaption
                        font.bold: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        SoftTextField {
                            id: executableField
                            Layout.fillWidth: true
                            placeholderText: qsTr("游戏 exe 的完整路径")
                        }

                        SoftButton {
                            text: qsTr("浏览…")
                            onClicked: executableDialog.open()
                        }

                        SoftButton {
                            text: qsTr("浏览 exe 所在文件夹")
                            onClicked: App.openGameFolder(dialog.gameId)
                        }
                    }

                    // Missing exe and external-launch notes are informational;
                    // they are persisted by the controller and never edited
                    // here. The hint points at the executable field above.
                    Rectangle {
                        Layout.fillWidth: true
                        visible: dialog.executableMissing
                            || dialog.launchNote.length > 0
                        implicitHeight: stateColumn.implicitHeight + 16
                        radius: 8
                        color: "#FFF4E5"
                        border.width: 1
                        border.color: "#33F0A020"

                        ColumnLayout {
                            id: stateColumn
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                visible: dialog.executableMissing
                                text: qsTr("可执行文件不存在：请在上方修改路径或点击“浏览…”重新定位后再保存。")
                                color: Theme.warningText
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                wrapMode: Text.Wrap
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: dialog.launchNote.length > 0
                                text: qsTr("启动备注：%1").arg(dialog.launchNote)
                                color: Theme.warningText
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    RowLayout {
                        spacing: 6

                        SoftButton {
                            text: qsTr("更换封面…")
                            onClicked: coverDialog.open()
                        }

                        Text {
                            Layout.fillWidth: true
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideMiddle
                            text: dialog.coverPath.length > 0
                                ? dialog.coverPath
                                : qsTr("未设置自定义封面")
                        }
                    }
                }
            }

            Text {
                text: qsTr("启动参数")
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                font.bold: true
            }

            SoftTextField {
                id: argumentsField
                Layout.fillWidth: true
                placeholderText: qsTr("可选，例如 -window")
            }

            Text {
                text: qsTr("工作目录")
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                font.bold: true
            }

            SoftTextField {
                id: workingDirectoryField
                Layout.fillWidth: true
                placeholderText: qsTr("默认使用 exe 所在目录")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                SoftCheckBox {
                    id: favoriteBox
                    text: qsTr("收藏")
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("游玩时长：%1").arg(
                        dialog.formatPlaytime(dialog.details.playtimeSeconds))
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontCaption
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 16
                rowSpacing: 3

                Text {
                    text: qsTr("最后启动")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontCaption
                }
                Text {
                    text: dialog.formatDate(dialog.details.lastPlayedAt)
                    color: Theme.text
                    font.pixelSize: Theme.fontCaption
                }

                Text {
                    text: qsTr("添加时间")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontCaption
                }
                Text {
                    text: dialog.formatDate(dialog.details.addedAt)
                    color: Theme.text
                    font.pixelSize: Theme.fontCaption
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#1A000000"
            }

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("存档路径")
                    color: Theme.text
                    font.pixelSize: Theme.fontCaption
                    font.bold: true
                }

                Item { Layout.fillWidth: true }

                SoftButton {
                    objectName: "property-locate"
                    text: qsTr("定位存档")
                    enabled: !Backup.busy && !dialog.details.running
                    onClicked: dialog.requestAction("locate")
                }

                SoftButton {
                    text: qsTr("添加存档路径…")
                    onClicked: saveFolderDialog.open()
                }
            }

            Text {
                Layout.fillWidth: true
                visible: savePathModel.count === 0
                text: qsTr("尚未定位存档文件夹。")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: savePathModel

                    Rectangle {
                        id: saveRow
                        required property int index
                        required property var model
                        Layout.fillWidth: true
                        implicitHeight: 38
                        radius: 8
                        color: Theme.panelBg
                        border.width: 1
                        border.color: Theme.divider

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 6

                            HintText {
                                text: saveRow.model.primary ? qsTr("主存档") : saveRow.model.label
                                color: saveRow.model.primary ? Theme.accentStrong : Theme.textSecondary
                                font.pixelSize: Theme.fontSmall
                                font.bold: true
                                Layout.preferredWidth: 58
                            }

                            HintText {
                                Layout.fillWidth: true
                                text: saveRow.model.path
                                color: Theme.text
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideMiddle
                            }

                            SoftButton {
                                text: qsTr("设为主")
                                enabled: !saveRow.model.primary
                                implicitHeight: 26
                                font.pixelSize: Theme.fontSmall
                                onClicked: dialog.setPrimary(saveRow.index)
                            }

                            SoftButton {
                                text: qsTr("打开")
                                implicitHeight: 26
                                font.pixelSize: Theme.fontSmall
                                onClicked: App.openSaveFolder(dialog.gameId,
                                    String(saveRow.model.path))
                            }

                            SoftButton {
                                text: qsTr("移除")
                                implicitHeight: 26
                                font.pixelSize: Theme.fontSmall
                                destructive: true
                                onClicked: dialog.removePath(saveRow.index)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("存档备份")
                    color: Theme.text
                    font.pixelSize: Theme.fontCaption
                    font.bold: true
                }

                Item { Layout.fillWidth: true }

                SoftButton {
                    objectName: "property-backup"
                    text: qsTr("管理备份与还原…")
                    enabled: !Backup.busy
                    onClicked: dialog.requestAction("backup")
                }
            }

            Text {
                Layout.fillWidth: true
                visible: savePathModel.count === 0
                text: qsTr("定位存档后即可备份，也可先查看历史备份。")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }

            Text {
                text: qsTr("备注")
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                font.bold: true
            }

            ScrollView {
                id: noteScroll
                Layout.fillWidth: true
                Layout.preferredHeight: 80
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical: SoftScrollBar { policy: ScrollBar.AsNeeded }
                TextArea {
                    id: notesArea
                    objectName: "property-notes"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.text
                    padding: 10
                    rightPadding: 16
                    placeholderTextColor: Theme.textMuted
                    placeholderText: qsTr("记录攻略进度、补丁版本或启动说明")
                    wrapMode: TextArea.Wrap
                    textFormat: TextEdit.PlainText
                    background: Rectangle {
                        color: Theme.panelBg
                        radius: Theme.radiusButton
                        border.color: notesArea.activeFocus ? Theme.accentStrong : Theme.divider
                        border.width: notesArea.activeFocus ? 2 : 1
                    }
                }
            }

        }
    }

    footer: SoftDialogFooter {
        spacing: 10

        SoftButton {
            text: qsTr("从库中移除…")
            destructive: true
            objectName: "property-remove"
            onClicked: {
                removeConfirm.hasDraft = JSON.stringify(dialog.formData()) !== dialog.originalForm
                removeConfirm.openFor(dialog.gameId)
            }
        }

        DialogNotice {
            objectName: "property-error"
            text: dialog.errorText
        }
        Item { Layout.fillWidth: true; visible: !dialog.errorText }

        SoftButton {
            text: qsTr("取消")
            onClicked: dialog.requestAction("close")
        }

        SoftButton {
            objectName: "property-save"
            text: qsTr("保存")
            highlighted: true
            onClicked: dialog.save("close")
        }
    }
}
