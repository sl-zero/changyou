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
    height: Math.min(700, Overlay.overlay ? Overlay.overlay.height - 48 : 700)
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
        let firstSession = -1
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
            const sessionChanged =
                candidate.createdDuringSession === true
                || candidate.modifiedDuringSession === true
            if (firstSession < 0 && sessionChanged) firstSession = i
            candidateModel.append({
                "path": String(candidate.path),
                "dirName": candidate.dirName ? String(candidate.dirName) : "",
                "score": Number(candidate.score) || 0,
                "fileCount": Number(candidate.fileCount) || 0,
                "evidenceText": evidence.join("\u001f"),
                "sessionChanged": sessionChanged,
                // Only a location written during this session may be
                // pre-selected; the first checked row is always primary.
                "selected": false
            })
        }
        if (firstSession >= 0) {
            candidateModel.setProperty(firstSession, "selected", true)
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
        const path = pathFromUrl(url)
        if (path.length === 0) return
        for (var i = 0; i < manualModel.count; ++i) {
            if (String(manualModel.get(i).path) === path) return
        }
        manualModel.append({
            "path": path,
            "primary": manualModel.count === 0
        })
        selectionRevision++
    }

    function removeManualFolder(index) {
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
        // The manual list is usable whenever the manual section is visible,
        // including the error and empty-auto-result fallbacks.
        if (manualVisible && manualModel.count > 0) return true
        if (mode === "manual") return manualModel.count > 0
        if (SaveWizard.state !== "results") return false
        return primaryIndex >= 0
    }

    function save() {
        let paths = []
        if (mode === "manual") {
            paths = manualPaths()
        } else {
            paths = selectedAutoPaths()
            // Manual fallback: results were empty but the user added folders.
            if (paths.length === 0) paths = manualPaths()
        }
        if (paths.length === 0) {
            errorText = qsTr("请至少选择一个存档文件夹。")
            return
        }
        errorText = ""
        SaveWizard.saveSelection(paths)
    }

    function pathFromUrl(url) {
        var text = String(url)
        if (text.indexOf("file:///") === 0) {
            text = text.substring(8)
            try {
                return decodeURIComponent(text)
            } catch (error) {
                return text
            }
        }
        if (text.indexOf("file://") === 0) text = text.substring(7)
        return text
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

    contentItem: ScrollView {
        id: contentScroll
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical: SoftScrollBar {
            parent: contentScroll
            x: contentScroll.mirrored ? 0 : contentScroll.width - width
            y: contentScroll.topPadding
            height: contentScroll.availableHeight
            policy: ScrollBar.AsNeeded
        }

        ColumnLayout {
            width: contentScroll.availableWidth
            spacing: 10

            Text {
                Layout.fillWidth: true
                text: dialog.gameName.length > 0
                    ? qsTr("为「%1」定位存档").arg(dialog.gameName)
                    : qsTr("定位存档")
                color: Theme.text
                font.family: Theme.displayFamily
                font.pixelSize: Theme.fontTitle
                font.bold: true
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                SoftButton {
                    text: qsTr("自动查找")
                    highlighted: dialog.mode === "auto"
                    onClicked: dialog.switchToAuto()
                }

                SoftButton {
                    text: qsTr("手动指定")
                    highlighted: dialog.mode === "manual"
                    onClicked: dialog.switchToManual()
                }

                Item { Layout.fillWidth: true }
            }

            // ---- Auto flow -------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: dialog.mode === "auto"
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: autoStatus.implicitHeight + 24
                    radius: 12
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: "#1A000000"

                    Text {
                        id: autoStatus
                        anchors.fill: parent
                        anchors.margins: 12
                        text: {
                            const state = SaveWizard.state
                            if (state === "capturing") {
                                return qsTr("正在记录当前存档目录的初始状态…")
                            }
                            if (state === "ready") {
                                return qsTr("请点击“启动游戏”，进入游戏并实际保存一次，然后退出游戏。退出后会自动分析存档位置。")
                            }
                            if (state === "waiting") {
                                return qsTr("游戏运行中：请进入游戏并实际保存一次，然后退出。退出后会自动分析；也可以点击“我已完成”立即分析。")
                            }
                            if (state === "analyzing") {
                                return qsTr("正在分析可能的存档位置…")
                            }
                            if (state === "results") {
                                if (candidateModel.count === 0) {
                                    return qsTr("没有找到可能的存档位置。请手动指定存档文件夹。")
                                }
                                return qsTr("找到 %1 个可能的存档位置，勾选后保存。")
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

                    SoftButton {
                        text: qsTr("手动指定存档文件夹…")
                        flat: true
                        visible: dialog.mode === "auto"
                        onClicked: dialog.switchToManual()
                    }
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
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(320,
                        Math.max(96, candidateModel.count * 92))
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

                        width: ListView.view.width
                        implicitHeight: 86
                        radius: 10
                        color: candidateCard.selected ? Theme.accentSoft : Theme.surfaceStrong
                        border.width: 1
                        border.color: candidateCard.selected
                            ? Theme.accent
                            : "#1A000000"

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 10

                            SoftCheckBox {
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

                                    Item { Layout.fillWidth: true }

                                    Text {
                                        text: qsTr("%1 个文件")
                                            .arg(candidateCard.fileCount)
                                        color: Theme.textMuted
                                        font.pixelSize: Theme.fontSmall
                                    }
                                }

                                Text {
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
                    text: qsTr("选择游戏实际保存存档的文件夹；第一个选中的为主存档。")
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
                            color: "#FFFFFF"
                            border.width: 1
                            border.color: "#14000000"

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
                                        ? Theme.accent
                                        : Theme.textSecondary
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: true
                                    Layout.preferredWidth: 24
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: manualRow.path
                                    color: Theme.text
                                    font.pixelSize: Theme.fontCaption
                                    elide: Text.ElideMiddle
                                }

                                SoftButton {
                                    text: qsTr("移除")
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

            Text {
                Layout.fillWidth: true
                visible: dialog.mode === "auto"
                    && SaveWizard.state !== "error"
                    && dialog.errorText.length > 0
                text: dialog.errorText
                color: Theme.dangerText
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }

            Item {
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

        Item { Layout.fillWidth: true }

        SoftButton {
            text: qsTr("保存")
            highlighted: true
            enabled: dialog.canSave()
            onClicked: dialog.save()
        }
    }
}
