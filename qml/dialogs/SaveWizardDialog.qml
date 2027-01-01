pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import ChangYou

// First-run save-location wizard. The auto flow captures a baseline, asks the
// user to launch the game and save once, then lists the directories written
// during the session. When nothing is found (or the user prefers it) the same
// dialog offers manual folder selection. All filesystem work is performed by
// SaveWizard on background threads.
SoftDialog {
    id: dialog

    width: Math.min(760, Overlay.overlay ? Overlay.overlay.width - 64 : 760)
    readonly property int formHeight: candidateList.visible ? 700
        : Math.min(700, (mode === "auto" && manualVisible ? 518 : 366) + (manualVisible ? manualModel.count * 40 : 0))
    height: Math.min(formHeight, Overlay.overlay ? Overlay.overlay.height - 48 : formHeight)
    title: qsTr("定位存档")

    property string gameId: ""
    property string gameName: ""
    // "auto" runs the capture/launch/analyse flow; "manual" only picks folders.
    property string mode: "auto"
    property string errorText: ""
    // Bumped whenever candidate selection changes so the primary chip follows
    // the first checked row.
    property int selectionRevision: 0

    signal saved(string gameId)

    ListModel {
        id: candidateModel
    }

    ListModel {
        id: manualModel
    }

    readonly property int primaryIndex: {
        selectionRevision
        return firstSelectedIndex()
    }

    readonly property bool manualVisible: mode === "manual"
        || SaveWizard.state === "error"
        || (SaveWizard.state === "results" && candidateModel.count === 0)

    readonly property int selectionCount: {
        selectionRevision
        return manualVisible ? manualModel.count : selectedAutoPaths().length
    }

    function openFor(id) {
        gameId = id
        const details = id.length > 0 ? App.gameDetails(id) : ({})
        gameName = details.name ? String(details.name) : ""
        mode = "auto"
        errorText = ""
        candidateModel.clear()
        manualModel.clear()
        selectionRevision++
        open()
        if (id.length > 0) {
            SaveWizard.start(id)
        } else {
            errorText = qsTr("找不到该游戏。")
        }
    }

    function restartAuto() {
        errorText = ""
        mode = "auto"
        if (gameId.length > 0) SaveWizard.start(gameId)
    }

    function switchToAuto() {
        mode = "auto"
        errorText = ""
        if (SaveWizard.state === "idle" || SaveWizard.state === "error") {
            restartAuto()
        }
    }

    function switchToManual() {
        mode = "manual"
        errorText = ""
    }

    function populateCandidates() {
        const list = SaveWizard.candidates ? SaveWizard.candidates : []
        candidateModel.clear()
        for (var i = 0; i < list.length; ++i) {
            const candidate = list[i]
            // Normalize the C++ QStringList into plain strings. ListModel does
            // not preserve JS arrays as role values (the delegate receives an
            // internal list model), so keep a joined string and split it back
            // into chips inside the delegate.
            const evidence = []
            if (candidate.evidence) {
                for (var e = 0; e < candidate.evidence.length; ++e) {
                    evidence.push(String(candidate.evidence[e]))
                }
            }
            candidateModel.append({
                "path": String(candidate.path),
                "dirName": candidate.dirName ? String(candidate.dirName) : "",
                "score": Number(candidate.score) || 0,
                "fileCount": Number(candidate.fileCount) || 0,
                "evidenceText": evidence.join("\u001f"),
                // A directory event cannot identify the writer. Only an
                // explicit user choice may become a configured save root.
                "selected": false
            })
        }
        selectionRevision++
    }

    function firstSelectedIndex() {
        for (var i = 0; i < candidateModel.count; ++i) {
            if (candidateModel.get(i).selected) return i
        }
        return -1
    }

    function toggleCandidate(index, checked) {
        errorText = ""
        candidateModel.setProperty(index, "selected", checked)
        selectionRevision++
    }

    function selectedAutoPaths() {
        const paths = []
        for (var i = 0; i < candidateModel.count; ++i) {
            const row = candidateModel.get(i)
            if (row.selected) paths.push(String(row.path))
        }
        return paths
    }

    function addManualFolder(url) {
        const path = App.localPath(url)
        if (path.length === 0) return
        for (var i = 0; i < manualModel.count; ++i) {
            if (App.sameSaveFolder(manualModel.get(i).path, path)) {
                errorText = qsTr("已经添加过这个文件夹。")
                return
            }
        }
        errorText = ""
        manualModel.append({
            "path": path,
            "primary": manualModel.count === 0
        })
        selectionRevision++
    }

    function removeManualFolder(index) {
        errorText = ""
        manualModel.remove(index)
        for (var i = 0; i < manualModel.count; ++i) {
            manualModel.setProperty(i, "primary", i === 0)
        }
        selectionRevision++
    }

    function manualPaths() {
        const paths = []
        for (var i = 0; i < manualModel.count; ++i) {
            paths.push(String(manualModel.get(i).path))
        }
        return paths
    }

    function canSave() {
        if (manualVisible) return manualModel.count > 0
        return SaveWizard.state === "results" && primaryIndex >= 0
    }

    function save() {
        const paths = manualVisible ? manualPaths() : selectedAutoPaths()
        if (paths.length === 0) {
            errorText = qsTr("请至少选择一个存档文件夹。")
            return
        }
        errorText = ""
        SaveWizard.saveSelection(paths, manualVisible)
    }

    FolderDialog {
        id: manualFolderDialog
        title: qsTr("选择存档文件夹")
        onAccepted: dialog.addManualFolder(selectedFolder)
    }

    // Closing the wizard must never stop the game: SaveWizard.cancel() only
    // drops the analysis watcher.
    onClosed: SaveWizard.cancel()

    Connections {
        target: SaveWizard

        function onStateChanged() {
            if (SaveWizard.state === "results") dialog.populateCandidates()
        }

        function onCandidatesChanged() {
            if (SaveWizard.state === "results") dialog.populateCandidates()
        }

        function onFailed(message) {
            dialog.errorText = message
        }

        function onFinished(id) {
            dialog.saved(id)
            dialog.close()
        }
    }

    contentItem: FormScroll {
        id: contentScroll

        ColumnLayout {
            width: contentScroll.availableWidth
            // Keep the ranked list inside the outer viewport. A second
            // scroll offset would otherwise hide the last checkbox.
            height: candidateList.visible
                ? Math.max(implicitHeight, contentScroll.availableHeight)
                : implicitHeight
            spacing: 10

            HintText {
                Layout.fillWidth: true
                text: dialog.gameName.length > 0
                    ? dialog.gameName
                    : qsTr("定位存档")
                color: Theme.text
                font.family: Theme.displayFamily
                font.pixelSize: Theme.fontTitle
                font.bold: true
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                spacing: 8

                SoftButton {
                    text: qsTr("自动查找")
                    highlighted: dialog.mode === "auto"
                    onClicked: dialog.switchToAuto()
                }

                SoftButton {
                    objectName: "manualSaveTab"
                    text: qsTr("手动指定")
                    highlighted: dialog.mode === "manual"
                    onClicked: dialog.switchToManual()
                }

                Item { Layout.fillWidth: true }
            }

            // ---- Auto flow -------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: candidateList.visible
                visible: dialog.mode === "auto"
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: autoStatus.implicitHeight + 24
                    radius: 12
                    color: Theme.panelBg
                    border.width: 1
                    border.color: Theme.divider

                    Text {
                        id: autoStatus
                        textFormat: Text.PlainText
                        anchors.fill: parent
                        anchors.margins: 12
                        text: {
                            const state = SaveWizard.state
                            if (state === "capturing") {
                                return qsTr("正在记录当前存档目录的初始状态…")
                            }
                            if (state === "ready") {
                                return qsTr("从畅游启动游戏，在游戏内保存一次并正常退出。分析结束后，请核对并勾选真正写入的存档目录。")
                            }
                            if (state === "waiting") {
                                return qsTr("游戏运行中。请实际保存一次，再正常退出游戏，畅游会自动分析。已退出但未开始分析时，可点击“我已完成”。")
                            }
                            if (state === "analyzing") {
                                return qsTr("正在分析可能的存档位置…")
                            }
                            if (state === "results") {
                                if (candidateModel.count === 0) {
                                    return qsTr("没有找到可能的存档位置。请手动指定存档文件夹。")
                                }
                                return qsTr("找到 %1 个候选目录。请核对路径和写入依据后勾选，排名最靠前的已选目录为主存档。")
                                    .arg(candidateModel.count)
                            }
                            if (state === "error") {
                                return dialog.errorText.length > 0
                                    ? dialog.errorText
                                    : qsTr("定位存档失败，请重试或手动指定。")
                            }
                            if (state === "saved") return qsTr("存档位置已保存。")
                            return qsTr("准备好后开始定位。")
                        }
                        color: SaveWizard.state === "error" ? Theme.dangerText : Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        wrapMode: Text.Wrap
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    spacing: 8

                    BusyIndicator {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        running: visible
                        visible: SaveWizard.state === "capturing"
                            || SaveWizard.state === "analyzing"
                        Accessible.name: qsTr("正在处理")
                    }

                    SoftButton {
                        text: qsTr("启动游戏")
                        highlighted: true
                        visible: SaveWizard.state === "ready"
                            || SaveWizard.state === "idle"
                        onClicked: SaveWizard.beginFirstRun()
                    }

                    SoftButton {
                        objectName: "analyzeExternal"
                        text: qsTr("分析外部存档")
                        visible: SaveWizard.state === "ready"
                        onClicked: SaveWizard.finishAndAnalyze()
                    }

                    SoftButton {
                        text: qsTr("我已完成")
                        visible: SaveWizard.state === "waiting"
                        onClicked: SaveWizard.finishAndAnalyze()
                    }

                    SoftButton {
                        text: qsTr("重新开始")
                        visible: SaveWizard.state === "results"
                            || SaveWizard.state === "error"
                        onClicked: dialog.restartAuto()
                    }

                    Item { Layout.fillWidth: true }

                }

                Text {
                    Layout.fillWidth: true
                    visible: SaveWizard.state === "ready"
                    text: qsTr("从 Steam 等外部启动时，请保持本页打开。存档并退出后再点“分析外部存档”。外部启动不计时，也不会自动备份。")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: SaveWizard.state === "results"
                        && candidateModel.count > 0
                    text: qsTr("候选存档位置 · %1 个").arg(candidateModel.count)
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.bold: true
                }

                ListView {
                    id: candidateList
                    objectName: "save-candidates"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 96
                    Layout.preferredHeight: 96
                    visible: SaveWizard.state === "results"
                        && candidateModel.count > 0
                    clip: true
                    spacing: 6
                    model: candidateModel

                    ScrollBar.vertical: SoftScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    delegate: Rectangle {
                        id: candidateCard

                        required property int index
                        required property string path
                        required property string dirName
                        required property int score
                        required property int fileCount
                        required property string evidenceText
                        required property bool selected

                        readonly property var evidenceItems:
                            evidenceText.length > 0
                                ? evidenceText.split("\u001f")
                                : []

                        width: ListView.view.width - (candidateList.contentHeight > candidateList.height ? 12 : 0)
                        implicitHeight: 86
                        radius: 10
                        color: candidateCard.selected ? Theme.selectedBg : Theme.panelBg
                        border.width: 1
                        border.color: candidateCard.selected ? Theme.accentStrong : Theme.divider

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 10

                            SoftCheckBox {
                                objectName: "saveChoice" + candidateCard.index
                                Accessible.name: qsTr("选择第 %1 个存档位置，%2")
                                    .arg(candidateCard.index + 1).arg(candidateCard.path)
                                checked: candidateCard.selected
                                onClicked: dialog.toggleCandidate(
                                    candidateCard.index, checked)
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3

                                RowLayout {
                                    spacing: 6

                                    Text {
                                        text: qsTr("第 %1 位").arg(candidateCard.index + 1)
                                        color: Theme.accentStrong
                                        font.pixelSize: Theme.fontCaption
                                        font.bold: true
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        elide: Text.ElideMiddle
                                        textFormat: Text.PlainText
                                        text: candidateCard.dirName.length > 0
                                            ? candidateCard.dirName
                                            : qsTr("存档目录")
                                        color: Theme.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontBody
                                        font.bold: true
                                    }

                                    Rectangle {
                                        visible: dialog.primaryIndex
                                            === candidateCard.index
                                        implicitWidth: primaryLabel.implicitWidth + 14
                                        implicitHeight: 20
                                        radius: 10
                                        color: Theme.accentSoft

                                        Text {
                                            id: primaryLabel
                                            anchors.centerIn: parent
                                            text: qsTr("主存档")
                                            color: Theme.accentStrong
                                            font.pixelSize: Theme.fontSmall
                                            font.bold: true
                                        }
                                    }

                                    Text {
                                        text: qsTr("%1 个文件")
                                            .arg(candidateCard.fileCount)
                                        color: Theme.textMuted
                                        font.pixelSize: Theme.fontSmall
                                    }
                                }

                                HintText {
                                    Layout.fillWidth: true
                                    text: candidateCard.path
                                    color: Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontCaption
                                    elide: Text.ElideMiddle
                                }

                                Row {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 20
                                    spacing: 4
                                    clip: true

                                    Repeater {
                                        model: candidateCard.evidenceItems

                                        delegate: Rectangle {
                                            id: evidenceChip

                                            required property string modelData

                                            height: 18
                                            radius: 9
                                            color: Theme.accentSoft
                                            width: Math.min(212, chipMetrics.advanceWidth + 12)
                                            TextMetrics {
                                                id: chipMetrics
                                                font: evidenceText.font
                                                text: evidenceChip.modelData
                                            }

                                            Text {
                                                id: evidenceText
                                                anchors.centerIn: parent
                                                text: evidenceChip.modelData
                                                textFormat: Text.PlainText
                                                width: parent.width - 12
                                                elide: Text.ElideMiddle
                                                color: Theme.accentStrong
                                                font.pixelSize: Theme.fontSmall
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ---- Manual selection / fallback -------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: dialog.manualVisible
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    text: dialog.mode === "manual"
                        ? qsTr("手动指定存档文件夹")
                        : qsTr("手动指定存档文件夹（备用）")
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.bold: true
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("只添加实际存放存档的文件夹，避免选择整个游戏目录。第一项为主存档。")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    SoftButton {
                        text: qsTr("选择文件夹…")
                        onClicked: manualFolderDialog.open()
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: manualModel.count === 0
                        text: qsTr("尚未选择文件夹。")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontCaption
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Repeater {
                        model: manualModel

                        delegate: Rectangle {
                            id: manualRow

                            required property int index
                            required property string path
                            required property bool primary

                            Layout.fillWidth: true
                            implicitHeight: 36
                            radius: 8
                            color: Theme.panelBg
                            border.width: 1
                            border.color: Theme.divider

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 6
                                spacing: 8

                                Text {
                                    text: manualRow.primary
                                        ? qsTr("主")
                                        : qsTr("%1").arg(manualRow.index + 1)
                                    color: manualRow.primary
                                        ? Theme.accentStrong
                                        : Theme.textSecondary
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: true
                                    Layout.preferredWidth: 24
                                }

                                HintText {
                                    Layout.fillWidth: true
                                    text: manualRow.path
                                    color: Theme.text
                                    font.pixelSize: Theme.fontCaption
                                    elide: Text.ElideMiddle
                                }

                                SoftButton {
                                    text: qsTr("移除")
                                    destructive: true
                                    implicitHeight: 26
                                    font.pixelSize: Theme.fontSmall
                                    onClicked: dialog.removeManualFolder(
                                        manualRow.index)
                                }
                            }
                        }
                    }
                }
            }

            Item {
                visible: !candidateList.visible
                Layout.preferredHeight: 4
            }
        }
    }

    footer: SoftDialogFooter {
        spacing: 10

        SoftButton {
            text: qsTr("取消")
            onClicked: dialog.close()
        }

        DialogNotice {
            id: notice
            text: dialog.mode === "manual" || SaveWizard.state !== "error" ? dialog.errorText : ""
        }

        HintText {
            Layout.fillWidth: true
            visible: !notice.visible
            color: dialog.selectionCount > 0 ? Theme.accentStrong : Theme.textSecondary
            text: dialog.manualVisible || candidateList.visible
                ? qsTr("已选 %1 个目录").arg(dialog.selectionCount) : ""
        }

        SoftButton {
            objectName: "confirmSavePaths"
            visible: dialog.manualVisible || candidateList.visible
            text: qsTr("保存")
            highlighted: true
            enabled: dialog.canSave()
            onClicked: dialog.save()
        }
    }
}
