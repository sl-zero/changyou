import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import ChangYou

// Add-game wizard: pick a folder (or exe), review ranked candidates, edit the
// launch details and confirm. Save-location discovery is a stored
// choice for now.
SoftDialog {
    id: dialog

    width: Math.min(760, Overlay.overlay ? Overlay.overlay.width - 64 : 760)
    height: Math.min(680, Overlay.overlay ? Overlay.overlay.height - 48 : 680)
    title: qsTr("添加游戏")

    property string errorText: ""
    property int selectedIndex: -1
    property var selectedExeUrl: ""
    property url folderUrl: ""
    property string saveChoice: "now"
    property bool nameTouched: false
    property bool workingDirTouched: false
    property string pendingExeUrl: ""
    // Relative path returned by App.importCover; empty means "auto exe icon".
    property string coverRelativePath: ""
    property url coverUrl: ""
    // Base64 icon of the selected scan candidate, shown until a custom cover
    // is chosen. Preview only; addGame still imports the exe icon itself.
    property string autoCoverUrl: ""
    readonly property string coverPreviewUrl:
        String(coverUrl).length > 0 ? String(coverUrl) : autoCoverUrl
    // Folder scans run off the GUI thread; the controller owns the busy flag
    // so cancelling cannot leave the dialog claiming a scan is still active.
    readonly property bool scanBusy: App.scanInProgress

    // Emitted after a successful add when the user chose 现在定位存档; Main opens
    // the save wizard for the new game.
    signal locateSaveRequested(string gameId)

    function resetForm() {
        selectedIndex = -1
        selectedExeUrl = ""
        folderUrl = ""
        pendingExeUrl = ""
        nameTouched = false
        workingDirTouched = false
        saveChoice = "now"
        errorText = ""
        coverRelativePath = ""
        coverUrl = ""
        autoCoverUrl = ""
        candidateModel.clear()
        nameField.text = ""
        argumentsField.text = ""
        workingDirectoryField.text = ""
        advancedOptions.visible = false
    }

    function openEmpty() {
        resetForm()
        open()
        Qt.callLater(function() { folderDialog.open() })
    }

    function scanFolder(url) {
        resetForm()
        folderUrl = url
        open()
        var folderName = fileNameFromPath(pathFromUrl(url))
        if (folderName.length > 0) nameField.text = cleanedName(folderName)
        App.scanFolder(url)
    }

    function openWithExe(url) {
        resetForm()
        folderUrl = parentUrl(url)
        pendingExeUrl = String(url)
        selectedExeUrl = url
        open()
        var path = pathFromUrl(url)
        var parent = parentPath(path)
        var parentName = fileNameFromPath(parent)
        nameField.text = cleanedName(parentName.length > 0
            ? parentName
            : fileNameFromPath(path))
        workingDirectoryField.text = parent
        App.scanFolder(url)
    }

    function selectCandidate(index) {
        if (index < 0 || index >= candidateModel.count) return
        selectedIndex = index
        var candidate = candidateModel.get(index)
        autoCoverUrl = candidate.iconUrl ? String(candidate.iconUrl) : ""
        selectedExeUrl = candidate.url && String(candidate.url).length > 0
            ? candidate.url
            : App.toFileUrl(candidate.path)
        // Keep the folder-derived name; only fill from the executable when the
        // field is empty (for example after the user clears it).
        if (!nameTouched && nameField.text.length === 0) {
            nameField.text = cleanedName(candidate.fileName)
        }
        if (!workingDirTouched) {
            workingDirectoryField.text = candidate.workingDirectory
                ? candidate.workingDirectory
                : parentPath(candidate.path)
        }
    }

    function confirm() {
        if (scanBusy) return
        if (!selectedExeUrl || String(selectedExeUrl).length === 0) {
            errorText = qsTr("请先选择游戏可执行文件。")
            return
        }
        if (nameField.text.trim().length === 0) {
            errorText = qsTr("请填写游戏名称。")
            return
        }
        errorText = ""
        var wdUrl = workingDirectoryField.text.trim().length > 0
            ? App.toFileUrl(workingDirectoryField.text)
            : ""
        App.addGame(nameField.text, selectedExeUrl, argumentsField.text, wdUrl,
                    coverRelativePath)
    }

    function chooseCover(url) {
        var imported = App.importCover(url)
        if (String(imported).length > 0) {
            coverRelativePath = imported
            coverUrl = App.fileUrl(imported)
            errorText = ""
        }
    }

    function clearCover() {
        coverRelativePath = ""
        coverUrl = ""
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

    function parentUrl(url) {
        var path = pathFromUrl(url).replace(/[\\/]+$/, "")
        var index = Math.max(path.lastIndexOf("/"), path.lastIndexOf("\\"))
        return index > 0 ? App.toFileUrl(path.substring(0, index)) : ""
    }

    function parentPath(path) {
        var trimmed = String(path).replace(/[\\/]+$/, "")
        var index = Math.max(trimmed.lastIndexOf("/"), trimmed.lastIndexOf("\\"))
        return index > 0 ? trimmed.substring(0, index) : trimmed
    }

    function fileNameFromPath(path) {
        var trimmed = String(path).replace(/[\\/]+$/, "")
        var index = Math.max(trimmed.lastIndexOf("/"), trimmed.lastIndexOf("\\"))
        return index >= 0 ? trimmed.substring(index + 1) : trimmed
    }

    // Strips common release noise such as 【PC】, [汉化] and 无码.
    function cleanedName(raw) {
        var name = String(raw).replace(/\.exe$/i, "")
        name = name.replace(/【[^】]*】/g, "")
        name = name.replace(/\[[^\]]*\]/g, "")
        name = name.replace(/（[^）]*）/g, "")
        name = name.replace(/\([^)]*\)/g, "")
        name = name.replace(/无码|无修正|汉化版|中文版|PC版|DL版|完整版/g, "")
        name = name.replace(/[_\-\s]*(cn|chs)$/i, "")
        name = name.replace(/\s+/g, " ").trim()
        return name.length > 0 ? name : String(raw).replace(/\.exe$/i, "")
    }

    function formatSize(bytes) {
        if (!bytes || bytes <= 0) return qsTr("大小未知")
        if (bytes >= 1024 * 1024) return (bytes / 1024 / 1024).toFixed(1) + " MB"
        if (bytes >= 1024) return Math.round(bytes / 1024) + " KB"
        return bytes + " B"
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择游戏文件夹")
        onAccepted: dialog.scanFolder(selectedFolder)
    }

    FileDialog {
        id: exeDialog
        title: qsTr("选择游戏可执行文件")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("可执行文件 (*.exe)")]
        onAccepted: dialog.openWithExe(selectedFile)
    }

    FileDialog {
        id: coverDialog
        title: qsTr("选择封面图片")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("图片 (*.png *.jpg *.jpeg *.webp *.bmp)")]
        onAccepted: dialog.chooseCover(selectedFile)
    }

    onClosed: {
        if (App.scanInProgress) App.cancelScan()
    }

    Connections {
        target: App

        function onScanCompleted(candidates) {
            candidateModel.clear()
            for (var i = 0; i < candidates.length; ++i) {
                candidateModel.append(candidates[i])
            }

            var preferred = 0
            if (dialog.pendingExeUrl.length > 0) {
                var target = dialog.pendingExeUrl
                var found = false
                for (var row = 0; row < candidateModel.count; ++row) {
                    var candidate = candidateModel.get(row)
                    if (candidate.url && String(candidate.url) === target) {
                        preferred = row
                        found = true
                        break
                    }
                }
                if (!found) {
                    var manualPath = dialog.pathFromUrl(target)
                    candidateModel.insert(0, {
                        "path": manualPath,
                        "fileName": dialog.fileNameFromPath(manualPath),
                        "sizeBytes": 0,
                        "productName": "",
                        "score": 0,
                        "reasons": [qsTr("手动选择的可执行文件")],
                        "url": target,
                        "workingDirectory": dialog.parentPath(manualPath)
                    })
                    preferred = 0
                }
                dialog.pendingExeUrl = ""
            }

            if (candidateModel.count > 0) {
                dialog.selectCandidate(preferred)
            } else {
                dialog.errorText = qsTr("未找到可用的游戏可执行文件，请手动选择 exe。")
            }
        }

        function onGameAdded(id) {
            const locateNow = dialog.saveChoice === "now"
            dialog.close()
            if (locateNow) dialog.locateSaveRequested(id)
        }

        function onScanCancelled() {
            // A new scan supersedes the old one; only show the message when
            // no replacement scan is already running.
            if (!App.scanInProgress) dialog.errorText = qsTr("扫描已取消。")
        }

        function onErrorOccurred(message) {
            dialog.errorText = message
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
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                SoftButton {
                    text: qsTr("选择文件夹")
                    enabled: !dialog.scanBusy
                    onClicked: folderDialog.open()
                }

                SoftButton {
                    text: qsTr("选择 exe")
                    enabled: !dialog.scanBusy
                    onClicked: exeDialog.open()
                }

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    text: String(dialog.folderUrl).length > 0
                        ? dialog.pathFromUrl(dialog.folderUrl)
                        : qsTr("请选择包含游戏的文件夹，或直接选择 exe")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    color: Theme.text
                    font.pixelSize: 12
                    font.bold: true
                    text: qsTr("候选程序 · %1 个").arg(candidateModel.count)
                }

                Item { Layout.fillWidth: true }

                BusyIndicator {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    visible: dialog.scanBusy
                    running: dialog.scanBusy
                    Accessible.name: qsTr("正在扫描游戏文件夹")
                }

                Text {
                    visible: dialog.scanBusy
                    text: qsTr("正在扫描…")
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }

                SoftButton {
                    visible: dialog.scanBusy
                    text: qsTr("取消扫描")
                    implicitHeight: 28
                    font.pixelSize: 12
                    onClicked: App.cancelScan()
                }
            }

            ListView {
                id: candidateList
                Layout.fillWidth: true
                Layout.preferredHeight: 170
                clip: true
                spacing: 6
                model: ListModel {
                    id: candidateModel
                }

                ScrollBar.vertical: SoftScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                delegate: Rectangle {
                    width: ListView.view.width
                    height: 62
                    radius: 10
                    color: index === dialog.selectedIndex ? "#FFE8F0" : "#FFFFFF"
                    border.width: 1
                    border.color: index === dialog.selectedIndex
                        ? Theme.accent
                        : "#1A000000"

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 42
                            radius: 8
                            color: Theme.bgMid
                            border.width: 1
                            border.color: "#14000000"

                            Text {
                                anchors.centerIn: parent
                                visible: candidateIcon.status !== Image.Ready
                                text: qsTr("EXE")
                                color: Theme.textMuted
                                font.pixelSize: 10
                                font.bold: true
                            }

                            Image {
                                id: candidateIcon
                                anchors.fill: parent
                                anchors.margins: 3
                                source: model.iconUrl
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                visible: status === Image.Ready
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                text: model.fileName
                                color: Theme.text
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                text: (model.productName
                                    ? model.productName + " · "
                                    : "") + dialog.formatSize(model.sizeBytes)
                            }

                            Text {
                                Layout.fillWidth: true
                                color: Theme.textMuted
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                text: model.reasonsText
                            }
                        }

                        Rectangle {
                            implicitWidth: scoreLabel.implicitWidth + 14
                            implicitHeight: 22
                            radius: 11
                            color: Theme.accentSoft

                            Text {
                                id: scoreLabel
                                anchors.centerIn: parent
                                text: qsTr("推荐 %1").arg(model.score)
                                color: Theme.accentStrong
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }
                    }

                    TapHandler {
                        onTapped: dialog.selectCandidate(index)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    Layout.preferredWidth: 96
                    Layout.preferredHeight: 128
                    radius: 10
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: "#22000000"

                    GameCover {
                        anchors.fill: parent
                        anchors.margins: 4
                        source: dialog.coverPreviewUrl
                        smallCover: String(dialog.coverUrl).length === 0
                        gameName: nameField.text
                        showName: false
                        radius: 8
                        visible: dialog.coverPreviewUrl.length > 0
                    }

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 14
                        visible: dialog.coverPreviewUrl.length === 0
                        text: qsTr("封面会在添加时\n从 exe 图标自动生成")
                        color: Theme.textMuted
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: qsTr("游戏名称")
                        color: Theme.text
                        font.pixelSize: 12
                        font.bold: true
                    }

                    SoftTextField {
                        id: nameField
                        Layout.fillWidth: true
                        placeholderText: qsTr("例如：示例游戏")
                        onTextEdited: dialog.nameTouched = true
                    }

                    RowLayout {
                        spacing: 6

                        SoftButton {
                            text: qsTr("选择图片")
                            onClicked: coverDialog.open()
                        }

                        SoftButton {
                            text: qsTr("清除封面")
                            visible: dialog.coverRelativePath.length > 0
                            onClicked: dialog.clearCover()
                        }
                    }

                    Text {
                        text: qsTr("存档定位")
                        color: Theme.text
                        font.pixelSize: 12
                        font.bold: true
                        Layout.topMargin: 4
                    }

                    ButtonGroup {
                        id: saveChoiceGroup
                    }

                    RowLayout {
                        spacing: 4

                        SoftRadioButton {
                            id: locateNowRadio
                            text: qsTr("现在定位存档")
                            ButtonGroup.group: saveChoiceGroup
                            checked: dialog.saveChoice === "now"
                            onClicked: dialog.saveChoice = "now"
                        }

                        SoftRadioButton {
                            id: locateLaterRadio
                            text: qsTr("稍后")
                            ButtonGroup.group: saveChoiceGroup
                            checked: dialog.saveChoice === "later"
                            onClicked: dialog.saveChoice = "later"
                        }
                    }
                }
            }

            SoftButton {
                text: advancedOptions.visible
                    ? qsTr("收起高级选项")
                    : qsTr("高级选项（启动参数 / 工作目录）")
                flat: true
                onClicked: advancedOptions.visible = !advancedOptions.visible
            }

            ColumnLayout {
                id: advancedOptions
                Layout.fillWidth: true
                visible: false
                spacing: 4

                Text {
                    text: qsTr("启动参数")
                    color: Theme.text
                    font.pixelSize: 12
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
                    font.pixelSize: 12
                    font.bold: true
                }

                SoftTextField {
                    id: workingDirectoryField
                    Layout.fillWidth: true
                    placeholderText: qsTr("默认使用 exe 所在目录")
                    onTextEdited: dialog.workingDirTouched = true
                }
            }

            Text {
                Layout.fillWidth: true
                visible: dialog.errorText.length > 0
                text: dialog.errorText
                color: Theme.dangerText
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Item {
                Layout.preferredHeight: 4
            }
        }
    }

    footer: SoftDialogFooter {
        spacing: 10

        Item {
            Layout.fillWidth: true
        }

        SoftButton {
            text: qsTr("取消")
            onClicked: dialog.close()
        }

        SoftButton {
            text: qsTr("添加")
            highlighted: true
            enabled: !dialog.scanBusy
            onClicked: dialog.confirm()
        }
    }
}
