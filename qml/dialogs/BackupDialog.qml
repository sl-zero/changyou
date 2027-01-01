pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChangYou

// Save backup browser for one game. The list comes from Backup.backups (the
// newest 10 archives); 立即备份 and per-row 还原 are refused while the game is
// running. Restores always go through a confirmation that lists the target
// folders because the operation overwrites the current saves.
SoftDialog {
    id: dialog

    width: Math.min(760, Overlay.overlay ? Overlay.overlay.width - 64 : 760)
    height: Math.min(680, Overlay.overlay ? Overlay.overlay.height - 48 : 680)
    title: qsTr("备份存档")

    property string gameId: ""
    property string gameName: ""
    property var details: ({})
    property bool running: false
    // Set while a backup/restore is queued or in flight; all actions re-check
    // it so a double click cannot start a second operation.
    property bool busy: false
    property string busyText: ""
    property string errorText: ""
    property string successText: ""
    // Set when Main opens the dialog from the context-menu restore submenu.
    property string pendingRestoreId: ""

    readonly property var savePaths: details.savePaths ? details.savePaths : []
    readonly property bool hasSavePaths: savePaths.length > 0
    readonly property bool loading: Backup.loading
    readonly property bool canBackup: hasSavePaths && !running && !busy && !loading
    readonly property int backupCount: Backup.backups
        ? Backup.backups.length : 0
    // Persisted choice from Settings; 0 means unlimited (no auto-delete).
    readonly property int retention: App.backupRetention

    // Main owns the save-location wizard; the dialog only asks for it.
    signal locateSaveRequested(string gameId)

    function formatSize(bytes) {
        const value = Math.max(0, Number(bytes) || 0)
        if (value >= 1024 * 1024) {
            return qsTr("%1 MB").arg((value / (1024 * 1024)).toFixed(1))
        }
        if (value >= 1024) {
            return qsTr("%1 KB").arg((value / 1024).toFixed(1))
        }
        return qsTr("%1 B").arg(value)
    }

    function formatDate(iso) {
        if (!iso) return qsTr("未知时间")
        const date = new Date(iso)
        if (isNaN(date.getTime())) return String(iso)
        return Qt.formatDateTime(date, "yyyy-MM-dd HH:mm")
    }

    function sourceText(record) {
        const paths = record.sourcePaths || []
        if (!paths.length) return qsTr("未知存档位置")
        if (paths.length === 1) return String(paths[0])
        return qsTr("%1 个目录 · %2").arg(paths.length).arg(paths[0])
    }

    function archiveSummary(backupId) {
        for (const record of Backup.backups) {
            if (record.id === backupId)
                return qsTr("%1 · %2 个文件 · %3")
                    .arg(formatDate(record.createdAt)).arg(record.fileCount)
                    .arg(formatSize(record.sizeBytes))
        }
        return ""
    }

    function openFor(id, restoreBackupId) {
        if (Backup.busy) {
            Backup.refresh(id)
            return
        }
        gameId = id
        details = id.length > 0 ? App.gameDetails(id) : ({})
        gameName = details.name ? String(details.name) : ""
        running = details.running === true
        busy = Backup.busy
        busyText = Backup.busy ? qsTr("正在完成上一个操作…") : ""
        errorText = ""
        successText = ""
        pendingRestoreId = restoreBackupId ? String(restoreBackupId) : ""
        restoreConfirm.close()
        if (id.length > 0) Backup.refresh(id)
        open()
    }

    // A restore requested from the menu must wait for this game's fresh list.
    // A closed popup must never bring back a delayed confirmation.
    function showPendingRestore() {
        if (!opened || loading || busy || !pendingRestoreId) return
        const selected = pendingRestoreId
        pendingRestoreId = ""
        if (hasSavePaths && !running) requestRestore(selected)
    }

    // Let derived bindings and the popup focus stack settle first.
    onOpened: Qt.callLater(dialog.showPendingRestore)
    onLoadingChanged: if (!loading) Qt.callLater(dialog.showPendingRestore)
    onBusyChanged: if (!busy) Qt.callLater(dialog.showPendingRestore)

    function createBackupNow() {
        if (!canBackup) return
        busy = true
        busyText = qsTr("正在创建备份…")
        errorText = ""
        successText = ""
        // The controller starts a worker and returns immediately, so the
        // spinner can paint while the archive is built.
        Backup.createBackup(dialog.gameId)
    }

    function requestRestore(backupId) {
        if (!canBackup) return
        if (!backupId) return
        for (const record of Backup.backups) {
            if (record.id === backupId && record.targetIssue) {
                errorText = record.targetIssue
                successText = ""
                return
            }
        }
        const summary = archiveSummary(backupId)
        if (!summary) {
            errorText = qsTr("备份列表已变化，请刷新后重试。")
            return
        }
        restoreConfirm.summary = summary
        restoreConfirm.backupId = String(backupId)
        restoreConfirm.open()
    }

    function confirmRestore() {
        const id = restoreConfirm.backupId
        restoreConfirm.close()
        if (!id) return
        busy = true
        busyText = qsTr("正在还原存档…")
        errorText = ""
        successText = ""
        Backup.restore(dialog.gameId, id)
    }

    function requestDelete(backupId) {
        if (busy || loading || !backupId) return
        deleteConfirm.summary = archiveSummary(backupId)
        if (!deleteConfirm.summary) return
        deleteConfirm.backupId = String(backupId)
        deleteConfirm.open()
    }

    function confirmDelete() {
        const id = deleteConfirm.backupId
        deleteConfirm.close()
        if (!id) return
        errorText = ""
        successText = ""
        busyText = qsTr("正在删除备份…")
        Backup.deleteBackup(dialog.gameId, id)
    }

    onClosed: {
        pendingRestoreId = ""
        restoreConfirm.close()
        deleteConfirm.close()
    }

    Connections {
        target: App

        function onGameRunningChanged(id, isRunning) {
            if (id !== dialog.gameId) return
            dialog.running = isRunning
            // Do not clear the local busy flag here: a create/restore worker
            // may still be active, and BackupController owns busy state.
        }
    }

    Connections {
        target: Backup

        function onBusyChanged() {
            dialog.busy = Backup.busy
            if (dialog.busy && !dialog.busyText)
                dialog.busyText = qsTr("正在保护存档…")
            if (!dialog.busy) dialog.busyText = ""
        }

        function onBackupCreated(backupId) {
            if (!dialog.opened) return
            dialog.busy = Backup.busy
            dialog.errorText = ""
            dialog.successText = qsTr("备份已创建。")
        }

        function onBackupDeleted(backupId) {
            if (!dialog.opened) return
            dialog.busy = Backup.busy
            dialog.errorText = ""
            dialog.successText = qsTr("备份已删除（游戏存档未受影响）。")
        }

        function onRestoreFinished(backupId) {
            if (!dialog.opened) return
            dialog.busy = Backup.busy
            dialog.errorText = ""
            dialog.successText = qsTr("存档已还原，可点击“打开存档文件夹”查看。")
        }

        function onFailed(message) {
            if (!dialog.opened) return
            dialog.busy = Backup.busy
            dialog.successText = ""
            dialog.errorText = message
        }
    }

    // Confirmation before overwriting the current saves.
    SoftDialog {
        id: restoreConfirm
        objectName: "restore-confirm"

        width: 620
        height: Math.min(implicitHeight, Overlay.overlay ? Overlay.overlay.height - 40 : implicitHeight)
        property string summary: ""
        onOpened: restoreList.positionViewAtBeginning()
        title: qsTr("还原存档")

        property string backupId: ""

        contentItem: ColumnLayout {
            spacing: 8

            HintText {
                Layout.fillWidth: true
                text: dialog.gameName
                font.pixelSize: Theme.fontBody
                font.bold: true
            }

            Text {
                Layout.fillWidth: true
                text: restoreConfirm.summary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.textSecondary
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 6
                text: qsTr("将覆盖以下 %1 个目录中的同名文件").arg(dialog.savePaths.length)
                color: Theme.dangerText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.bold: true
                wrapMode: Text.Wrap
            }

            ListView {
                id: restoreList
                objectName: "restore-targets"
                Layout.fillWidth: true
                Layout.minimumHeight: 48
                Layout.fillHeight: true
                Layout.preferredHeight: Math.min(256, Math.max(50, contentHeight))
                clip: true
                spacing: 6
                model: dialog.savePaths
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: SoftScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: targetRow
                    required property int index
                    required property var modelData
                    objectName: "restore-target-" + index
                    width: restoreList.width - 12
                    implicitHeight: targetContent.implicitHeight + 20
                    color: Theme.panelBg
                    radius: Theme.radiusSmall
                    border.color: Theme.dividerSoft

                    ColumnLayout {
                        id: targetContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        HintText {
                            Layout.fillWidth: true
                            color: Theme.accentStrong
                            font.bold: true
                            text: targetRow.modelData.label || qsTr("存档 %1").arg(targetRow.index + 1)
                        }
                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: String(targetRow.modelData.path)
                            textFormat: Text.PlainText
                            wrapMode: Text.WrapAnywhere
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("还原前会先备份当前存档。若备份失败，本次还原会自动停止。")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }
        }

        footer: SoftDialogFooter {
            spacing: 10

            Item { Layout.fillWidth: true }

            SoftButton {
                text: qsTr("取消")
                onClicked: restoreConfirm.close()
            }

            SoftButton {
                objectName: "restore-submit"
                text: qsTr("确认还原")
                highlighted: true
                destructive: true
                enabled: dialog.canBackup
                onClicked: dialog.confirmRestore()
            }
        }
    }

    // Deleting a backup removes only the archive (and a leftover .tmp
    // sidecar) inside the app's own backup directory, never save folders.
    SoftDialog {
        id: deleteConfirm
        objectName: "delete-confirm"
        property string summary: ""

        width: 500
        title: qsTr("删除备份")

        property string backupId: ""

        contentItem: ColumnLayout {
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: qsTr("确定删除此备份吗？删除后无法撤销。")
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("%1\n只删除备份压缩包，游戏存档会保留。").arg(deleteConfirm.summary)
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }
        }

        footer: SoftDialogFooter {
            spacing: 10

            Item { Layout.fillWidth: true }

            SoftButton {
                text: qsTr("取消")
                onClicked: deleteConfirm.close()
            }

            SoftButton {
                text: qsTr("删除备份")
                highlighted: true
                destructive: true
                enabled: !dialog.busy && !dialog.loading
                onClicked: dialog.confirmDelete()
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 10

        HintText {
            Layout.fillWidth: true
            text: dialog.gameName.length > 0
                ? qsTr("「%1」的存档备份").arg(dialog.gameName)
                : qsTr("存档备份")
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: Theme.fontTitle
            font.bold: true
            elide: Text.ElideRight
        }

        // Running state: both directions are refused until the process exits.
        Rectangle {
            Layout.fillWidth: true
            visible: dialog.running
            implicitHeight: runningText.implicitHeight + 24
            radius: 12
            color: "#FFF4E5"
            border.width: 1
            border.color: "#33F0A020"

            Text {
                id: runningText
                anchors.fill: parent
                anchors.margins: 12
                text: qsTr("游戏正在运行，请先退出游戏后再备份或还原。")
                color: Theme.warningText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }
        }

        // No save paths: guide to the wizard instead of failing a backup.
        Rectangle {
            Layout.fillWidth: true
            visible: !dialog.hasSavePaths
            implicitHeight: noPathLayout.implicitHeight + 24
            radius: 12
            color: Theme.panelBg
            border.width: 1
            border.color: Theme.divider

            ColumnLayout {
                id: noPathLayout
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: qsTr("尚未定位存档文件夹，暂时无法备份。")
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    spacing: 8

                    SoftButton {
                        text: qsTr("定位存档…")
                        highlighted: true
                        onClicked: {
                            const id = dialog.gameId
                            dialog.close()
                            dialog.locateSaveRequested(id)
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: dialog.retention > 0
                    ? qsTr("备份列表 · %1 份（最多保留 %2 份）")
                        .arg(dialog.backupCount).arg(dialog.retention)
                    : qsTr("备份列表 · %1 份（不自动删除）")
                        .arg(dialog.backupCount)
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.bold: true
            }

            Item { Layout.fillWidth: true }

            Text {
                visible: dialog.loading || dialog.busy
                text: dialog.loading ? qsTr("正在读取备份列表…") : dialog.busyText
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
            }

            BusyIndicator {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                running: dialog.loading || dialog.busy
                visible: running
                Accessible.name: qsTr("正在处理备份")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 12
            color: Theme.panelBg
            border.width: 1
            border.color: Theme.divider
            clip: true

            ListView {
                id: backupList

                anchors.fill: parent
                anchors.margins: 6
                clip: true
                spacing: 6
                model: Backup.backups

                ScrollBar.vertical: SoftScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                delegate: Rectangle {
                    id: backupRow

                    required property int index
                    required property var modelData

                    width: backupList.width - (backupList.contentHeight > backupList.height ? 12 : 0)
                    implicitHeight: 66
                    radius: 10
                    color: Theme.dialogBg
                    border.width: 1
                    border.color: Theme.dividerSoft

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            RowLayout {
                                spacing: 10

                                Text {
                                    text: dialog.formatDate(
                                        backupRow.modelData.createdAt)
                                    color: Theme.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                    font.bold: true
                                }

                                Text {
                                    text: dialog.formatSize(
                                        backupRow.modelData.sizeBytes)
                                    color: Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontCaption
                                }

                                Text {
                                    text: qsTr("%1 个文件").arg(
                                        Number(backupRow.modelData.fileCount)
                                            || 0)
                                    color: Theme.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontCaption
                                }

                                Item { Layout.fillWidth: true }
                            }

                            HintText {
                                Layout.fillWidth: true
                                text: backupRow.modelData.targetIssue || dialog.sourceText(backupRow.modelData)
                                color: backupRow.modelData.targetIssue ? Theme.warningText : Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideMiddle
                            }
                        }

                        SoftButton {
                            objectName: "backup-restore-" + backupRow.index
                            text: qsTr("还原")
                            implicitHeight: 30
                            font.pixelSize: Theme.fontCaption
                            enabled: dialog.canBackup && !backupRow.modelData.targetIssue
                            onClicked: dialog.requestRestore(
                                backupRow.modelData.id)
                        }

                        SoftButton {
                            objectName: "backup-delete-" + backupRow.index
                            text: qsTr("删除")
                            destructive: true
                            implicitHeight: 30
                            font.pixelSize: Theme.fontCaption
                            enabled: !dialog.busy && !dialog.loading
                            onClicked: dialog.requestDelete(
                                backupRow.modelData.id)
                        }
                    }
                }

            }

            Column {
                anchors.centerIn: parent
                width: parent.width - 36
                visible: dialog.backupCount === 0 && !dialog.busy && !dialog.loading
                spacing: 8

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 46
                    height: 46
                    radius: 23
                    color: Theme.accentSoft
                    AppIcon {
                        anchors.centerIn: parent
                        name: dialog.hasSavePaths ? "archive-restore" : "folder"
                        color: Theme.accentStrong
                        iconSize: 24
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Backup.listNotice ? qsTr("暂时无法读取备份") : qsTr("还没有备份")
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.bold: true
                }
                Text {
                    width: parent.width
                    objectName: "backup-empty-hint"
                    text: Backup.listNotice || (!dialog.hasSavePaths ? qsTr("先定位存档文件夹，再创建第一份备份。")
                        : dialog.running ? qsTr("游戏退出后即可备份。")
                        : qsTr("点击下方的“立即备份”，保存当前进度。"))
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }
        }

        DialogNotice {
            text: dialog.errorText || (dialog.backupCount > 0 ? Backup.listNotice : "")
        }

        Text {
            Layout.fillWidth: true
            visible: dialog.successText.length > 0
            text: dialog.successText
            color: Theme.successText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
        }
    }

    footer: SoftDialogFooter {
        spacing: 10

        SoftButton {
            text: qsTr("打开存档文件夹")
            enabled: dialog.hasSavePaths
            onClicked: App.openSaveFolder(dialog.gameId)
        }

        SoftButton {
            text: qsTr("打开备份文件夹")
            enabled: dialog.gameId.length > 0
            onClicked: Backup.openBackupFolder(dialog.gameId)
        }

        Item { Layout.fillWidth: true }

        SoftButton {
            text: qsTr("刷新")
            enabled: !dialog.busy && !dialog.loading && dialog.gameId.length > 0
            onClicked: {
                dialog.errorText = ""
                dialog.successText = ""
                Backup.refresh(dialog.gameId)
            }
        }

        SoftButton {
            text: qsTr("立即备份")
            highlighted: true
            enabled: dialog.canBackup
            onClicked: dialog.createBackupNow()
        }

        SoftButton {
            text: dialog.busy ? qsTr("后台继续") : qsTr("关闭")
            onClicked: dialog.close()
        }
    }
}
