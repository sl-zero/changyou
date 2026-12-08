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
    property bool cancelling: false
    property string busyText: ""
    property string errorText: ""
    property string successText: ""
    // Set when Main opens the dialog from the context-menu restore submenu.
    property string pendingRestoreId: ""

    readonly property var savePaths: details.savePaths ? details.savePaths : []
    readonly property bool hasSavePaths: savePaths.length > 0
    readonly property bool canBackup: hasSavePaths && !running && !busy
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

    // Labels come from the currently configured save paths; if the archive has
    // a different number of sources the raw archived paths are shown instead.
    function sourceText(record) {
        const paths = record && record.sourcePaths ? record.sourcePaths : []
        const labels = []
        for (var i = 0; i < paths.length; ++i) {
            if (i < dialog.savePaths.length && dialog.savePaths[i].label) {
                labels.push(String(dialog.savePaths[i].label))
            } else {
                labels.push(String(paths[i]))
            }
        }
        return labels.length > 0 ? labels.join(" · ") : qsTr("未知存档位置")
    }

    function openFor(id, restoreBackupId) {
        gameId = id
        details = id.length > 0 ? App.gameDetails(id) : ({})
        gameName = details.name ? String(details.name) : ""
        running = details.running === true
        busy = Backup.busy
        cancelling = false
        busyText = Backup.busy ? qsTr("正在完成上一个操作…") : ""
        errorText = ""
        successText = ""
        pendingRestoreId = restoreBackupId ? String(restoreBackupId) : ""
        restoreConfirm.close()
        if (id.length > 0) Backup.refresh(id)
        open()
        if (pendingRestoreId.length > 0 && hasSavePaths && !running) {
            // Wait one event-loop turn so the dialog exists before its nested
            // confirmation popup opens.
            Qt.callLater(dialog.requestRestore, pendingRestoreId)
        }
        pendingRestoreId = ""
    }

    function createBackupNow() {
        if (!canBackup) return
        busy = true
        cancelling = false
        busyText = qsTr("正在创建备份…")
        errorText = ""
        successText = ""
        // The controller starts a worker and returns immediately, so the
        // spinner can paint while the archive is built.
        Backup.createBackup(dialog.gameId)
    }

    function requestRestore(backupId) {
        if (busy || running || !hasSavePaths) return
        if (!backupId) return
        restoreConfirm.backupId = String(backupId)
        restoreConfirm.open()
    }

    function confirmRestore() {
        const id = restoreConfirm.backupId
        restoreConfirm.close()
        if (!id) return
        busy = true
        cancelling = false
        busyText = qsTr("正在还原存档…")
        errorText = ""
        successText = ""
        Backup.restore(dialog.gameId, id)
    }

    function requestDelete(backupId) {
        if (busy || !backupId) return
        deleteConfirm.backupId = String(backupId)
        deleteConfirm.open()
    }

    function confirmDelete() {
        const id = deleteConfirm.backupId
        deleteConfirm.close()
        if (!id) return
        errorText = ""
        successText = ""
        Backup.deleteBackup(dialog.gameId, id)
    }

    onClosed: {
        // Stop waiting for an in-flight result; the worker may still finish
        // on disk, but its result must not be applied to this dialog.
        if (Backup.busy) Backup.cancel()
        busy = Backup.busy
        restoreConfirm.close()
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
            if (!dialog.busy && dialog.cancelling) {
                dialog.cancelling = false
                dialog.errorText = qsTr("已取消等待，后台操作可能仍会完成。")
            }
        }

        function onCancelled() {
            dialog.cancelling = true
            dialog.errorText = qsTr("正在取消，等待后台操作结束…")
            dialog.successText = ""
        }

        function onBackupCreated(backupId) {
            if (!dialog.opened) return
            dialog.busy = false
            dialog.errorText = ""
            dialog.successText = qsTr("备份已创建。")
        }

        function onBackupDeleted(backupId) {
            if (!dialog.opened) return
            dialog.busy = false
            dialog.errorText = ""
            dialog.successText = qsTr("备份已删除（游戏存档未受影响）。")
        }

        function onRestoreFinished(backupId) {
            if (!dialog.opened) return
            dialog.busy = false
            dialog.errorText = ""
            dialog.successText = qsTr("存档已还原，可点击“打开存档文件夹”查看。")
        }

        function onFailed(message) {
            if (!dialog.opened) return
            dialog.busy = false
            dialog.successText = ""
            dialog.errorText = message
        }
    }

    // Confirmation before overwriting the current saves.
    SoftDialog {
        id: restoreConfirm

        width: 560
        title: qsTr("还原存档")

        property string backupId: ""

        contentItem: ColumnLayout {
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: qsTr("将使用所选备份覆盖当前存档。")
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("还原前会自动为当前存档创建一份备份。")
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: qsTr("目标文件夹：")
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.bold: true
            }

            Repeater {
                model: dialog.savePaths

                delegate: Rectangle {
                    id: targetRow

                    required property int index
                    required property var modelData

                    Layout.fillWidth: true
                    implicitHeight: 38
                    radius: 8
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: "#14000000"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Text {
                            text: targetRow.modelData.label
                                ? String(targetRow.modelData.label)
                                : qsTr("存档 %1").arg(targetRow.index + 1)
                            color: Theme.accent
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.bold: true
                            Layout.preferredWidth: 56
                        }

                        Text {
                            Layout.fillWidth: true
                            text: String(targetRow.modelData.path)
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontCaption
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: qsTr("将覆盖当前存档")
                color: Theme.dangerText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.bold: true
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
                text: qsTr("还原")
                highlighted: true
                enabled: !dialog.busy
                onClicked: dialog.confirmRestore()
            }
        }
    }

    // Deleting a backup removes only the archive (and a leftover .tmp
    // sidecar) inside the app's own backup directory, never save folders.
    SoftDialog {
        id: deleteConfirm

        width: 500
        title: qsTr("删除备份")

        property string backupId: ""

        contentItem: ColumnLayout {
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: qsTr("确定要删除这份备份吗？此操作不可撤销。")
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("只会删除备份压缩包，不会删除任何游戏存档文件。")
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
                onClicked: dialog.confirmDelete()
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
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
            color: "#FFFFFF"
            border.width: 1
            border.color: "#1A000000"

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
                visible: dialog.busy
                text: dialog.busyText
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
            }

            BusyIndicator {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                running: dialog.busy
                visible: dialog.busy
                Accessible.name: qsTr("正在处理备份")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 12
            color: "#FFFFFF"
            border.width: 1
            border.color: "#1A000000"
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

                    width: backupList.width
                    implicitHeight: 66
                    radius: 10
                    color: "#F8FBFF"
                    border.width: 1
                    border.color: "#14000000"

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

                            Text {
                                Layout.fillWidth: true
                                text: dialog.sourceText(backupRow.modelData)
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideMiddle
                            }
                        }

                        SoftButton {
                            text: qsTr("还原")
                            implicitHeight: 30
                            font.pixelSize: Theme.fontCaption
                            enabled: dialog.canBackup
                            onClicked: dialog.requestRestore(
                                backupRow.modelData.id)
                        }

                        SoftButton {
                            text: qsTr("删除")
                            implicitHeight: 30
                            font.pixelSize: Theme.fontCaption
                            enabled: !dialog.busy
                            onClicked: dialog.requestDelete(
                                backupRow.modelData.id)
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 24
                    visible: dialog.backupCount === 0
                    text: qsTr("暂无备份。点击“立即备份”创建第一份备份。")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: dialog.errorText.length > 0
            text: dialog.errorText
            color: Theme.dangerText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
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
            enabled: !dialog.busy && dialog.gameId.length > 0
            onClicked: Backup.refresh(dialog.gameId)
        }

        SoftButton {
            text: qsTr("取消操作")
            visible: dialog.busy
            enabled: dialog.busy && !dialog.cancelling
            onClicked: Backup.cancel()
        }

        SoftButton {
            text: qsTr("立即备份")
            highlighted: true
            enabled: dialog.canBackup
            onClicked: dialog.createBackupNow()
        }

        SoftButton {
            text: qsTr("关闭")
            onClicked: dialog.close()
        }
    }
}
