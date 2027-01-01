pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.platform as Platform
import ChangYou

Window {
    id: root

    width: Theme.windowDefaultWidth
    height: Theme.windowDefaultHeight
    // Keep the normal minimum on larger monitors. On scaled displays the
    // usable work area may be shorter than 680 logical pixels.
    property rect workArea: Qt.rect(0, 0, Theme.windowDefaultWidth, Theme.windowDefaultHeight)
    minimumWidth: Math.min(Theme.windowMinWidth, Math.max(900, workArea.width))
    minimumHeight: Math.min(Theme.windowMinHeight, Math.max(540, workArea.height))
    visible: true
    title: qsTr("畅游")
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"

    readonly property bool maximized: visibility === Window.Maximized
        || visibility === Window.FullScreen
    // Set while the app is intentionally quitting so onClosing does not turn
    // the quit into another "hide to tray".
    property bool quitting: false
    // The tray icon appears only after a close with a game still running; a
    // normal close keeps the process lifecycle unchanged.
    property bool trayActive: false

    // Theme is a singleton; bind its writable accent switch to settings.json.
    Binding {
        target: Theme
        property: "blueAccent"
        value: App.blueAccent
    }

    // ---- Window geometry persistence (settings.json) -----------------
    // Track the last normal rectangle separately from the live one, because a
    // maximized window's size must never be restored as its normal size.
    property bool geometryReady: false
    property int normalX: 0
    property int normalY: 0
    property int normalWidth: Theme.windowDefaultWidth
    property int normalHeight: Theme.windowDefaultHeight

    function applySavedGeometry() {
        const geometry = App.windowGeometry
        const area = App.workAreaAt(Number(geometry.x) || 0, Number(geometry.y) || 0)
        if (area.width > 0 && area.height > 0) fitWindow(geometry, area)
    }

    function fitWindow(geometry, area) {
        root.workArea = area
        const width = Math.max(root.minimumWidth, Math.min(area.width,
            Number(geometry.width) || Theme.windowDefaultWidth))
        const height = Math.max(root.minimumHeight, Math.min(area.height,
            Number(geometry.height) || Theme.windowDefaultHeight))
        const onScreen = geometry.x >= area.x && geometry.x < area.x + area.width
            && geometry.y >= area.y && geometry.y < area.y + area.height
        const x = Math.max(area.x, onScreen ? Math.min(geometry.x, area.x + area.width - width)
                                            : area.x + Math.floor((area.width - width) / 2))
        const y = Math.max(area.y, onScreen ? Math.min(geometry.y, area.y + area.height - height)
                                            : area.y + Math.floor((area.height - height) / 2))
        root.width = width
        root.height = height
        root.x = x
        root.y = y
        normalX = x
        normalY = y
        normalWidth = width
        normalHeight = height
    }

    function captureNormalGeometry() {
        if (!root.geometryReady || !root.visible || root.maximized) return
        normalX = root.x
        normalY = root.y
        normalWidth = root.width
        normalHeight = root.height
        geometrySaveTimer.restart()
    }

    function persistNormalGeometry() {
        if (!root.geometryReady) return
        if (normalWidth <= 0 || normalHeight <= 0) return
        App.saveWindowGeometry(normalX, normalY, normalWidth, normalHeight)
    }

    // Coalesce drag/resize storms into one settings write.
    Timer {
        id: geometrySaveTimer
        interval: 500
        repeat: false
        onTriggered: root.persistNormalGeometry()
    }

    onXChanged: captureNormalGeometry()
    onYChanged: captureNormalGeometry()
    onWidthChanged: captureNormalGeometry()
    onHeightChanged: captureNormalGeometry()

    // Input inside these overlays belongs to them; the library shortcuts stay
    // out of the way until they close.
    readonly property bool modalOpen: addDialog.visible
        || propertiesDialog.visible || settingsDialog.visible
        || saveWizardDialog.visible || backupDialog.visible || removeDialog.visible
        || contextMenu.visible || sortCombo.popup.visible || quitConfirmDialog.visible

    function toggleMaximize() {
        if (root.visibility === Window.Maximized) {
            root.showNormal()
        } else {
            root.showMaximized()
        }
    }

    function restoreFromTray() {
        if (root.visibility === Window.Minimized) {
            root.showNormal()
        } else {
            root.show()
        }
        root.raise()
        root.requestActivate()
    }

    function saveWorkPending() {
        if (!Backup.busy) return false
        if (!root.visible) root.restoreFromTray()
        toast.show(qsTr("正在处理存档，请等操作完成后再退出。"))
        return true
    }

    function requestQuit() {
        if (saveWorkPending() || propertiesDialog.guardQuit()) return
        root.persistNormalGeometry()
        if (App.runningGameCount > 0) {
            // The tray can invoke this while the window is hidden; bring the
            // window back first so the confirmation is actually visible.
            if (!root.visible) root.restoreFromTray()
            quitConfirmDialog.open()
            return
        }
        root.quitting = true
        root.trayActive = false
        Qt.quit()
    }

    // Without a running game the window closes normally and the app exits.
    // With a game running, keep the process (and its session timer) alive in
    // the tray so the playtime is not silently lost.
    onClosing: (close) => {
        if (saveWorkPending() || (!root.quitting && !App.runningGameCount && propertiesDialog.guardQuit())) {
            close.accepted = false
            return
        }
        // Save the normal rectangle before a potential hide-to-tray so the
        // next start restores the user's actual window, not a maximized size.
        root.captureNormalGeometry()
        root.persistNormalGeometry()
        if (root.quitting) return
        if (App.runningGameCount > 0) {
            close.accepted = false
            if (tray && tray.available) {
                root.trayActive = true
                root.hide()
                if (tray.supportsMessages) {
                    tray.showMessage(qsTr("畅游仍在后台运行"),
                        qsTr("游戏仍在运行，可从托盘图标重新打开。"),
                        Platform.SystemTrayIcon.Information, 3000)
                }
            } else {
                // No tray means no way back to the window; keep it open.
                toast.show(qsTr("系统托盘不可用，无法后台运行；请先退出游戏再关闭窗口。"))
            }
        }
    }

    Component.onCompleted: {
        Theme.reducedMotion = App.reducedMotion
        Theme.transitionsEnabled = true
        root.applySavedGeometry()
        root.geometryReady = true
    }

    // Place the game context menu at scene coordinates and keep it inside the
    // window. Called by card right-clicks and by Shift+F10 for the hero game.
    function openGameContextMenu(gameId, sceneX, sceneY) {
        if (!gameId || gameId.length === 0) return
        contextMenu.prepare(gameId)
        const menuWidth = contextMenu.implicitWidth > 0
            ? contextMenu.implicitWidth : 280
        const menuHeight = contextMenu.implicitHeight > 0
            ? contextMenu.implicitHeight : 340
        contextMenu.x = Math.max(8,
            Math.min(sceneX, root.width - menuWidth - 12))
        contextMenu.y = Math.max(8,
            Math.min(sceneY, root.height - menuHeight - 12))
        contextMenu.open()
    }

    // Flat title-bar control. The vendored Lucide outline set replaces the
    // development glyphs so every window control shares one line
    // weight; the close button keeps the red hover feedback.
    component TitleButton: Button {
        id: control

        property string iconName: ""
        property color hoverBackground: Theme.neutralHover
        property color hoverTextColor: Theme.text

        implicitWidth: 46
        implicitHeight: Theme.titleBarHeight
        padding: 0
        flat: true

        contentItem: Item {
            AppIcon {
                anchors.centerIn: parent
                color: control.hovered || control.down
                    ? control.hoverTextColor
                    : Theme.textSecondary
                iconSize: 14
                name: control.iconName
            }
        }

        background: Rectangle {
            color: control.hoverBackground
            opacity: control.hovered || control.down ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.hoverMs
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    Rectangle {
        id: surface
        anchors.fill: parent
        radius: root.maximized ? 0 : Theme.windowRadius
        clip: true
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.bgTop }
            GradientStop { position: 0.55; color: Theme.bgMid }
            GradientStop { position: 1.0; color: Theme.bgBottom }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ---- Custom title bar -------------------------------------
            Item {
                id: titleBar
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.titleBarHeight
                Layout.minimumHeight: Theme.titleBarHeight
                Layout.maximumHeight: Theme.titleBarHeight

                Rectangle {
                    anchors.fill: parent
                    color: Theme.titleBarBg
                }

                Rectangle {
                    anchors {
                        left: parent.left
                        right: parent.right
                        bottom: parent.bottom
                    }
                    height: 1
                    color: Theme.divider
                }

                // Drag anywhere on the bar; double-click toggles maximize.
                Item {
                    anchors.fill: parent

                    DragHandler {
                        target: null
                        acceptedButtons: Qt.LeftButton
                        onActiveChanged: {
                            if (active) root.startSystemMove()
                        }
                    }

                    TapHandler {
                        acceptedButtons: Qt.LeftButton
                        onDoubleTapped: root.toggleMaximize()
                    }
                }

                Row {
                    anchors {
                        left: parent.left
                        leftMargin: 20
                        verticalCenter: parent.verticalCenter
                    }
                    spacing: 10

                    Image {
                        width: 30
                        height: 30
                        anchors.verticalCenter: parent.verticalCenter
                        asynchronous: false
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        source: Theme.logoEmblem
                        sourceSize.height: 60
                        sourceSize.width: 60
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("畅游")
                        color: Theme.text
                        font.family: Theme.displayFamily
                        font.pixelSize: 15
                        font.bold: true
                        font.letterSpacing: 1
                    }
                }

                Row {
                    anchors {
                        top: parent.top
                        right: parent.right
                        bottom: parent.bottom
                    }
                    spacing: 0

                    TitleButton {
                        iconName: "minus"
                        Accessible.name: qsTr("最小化")
                        onClicked: root.showMinimized()
                    }

                    TitleButton {
                        iconName: root.maximized ? "copy" : "square"
                        Accessible.name: root.maximized ? qsTr("还原") : qsTr("最大化")
                        onClicked: root.toggleMaximize()
                    }

                    TitleButton {
                        iconName: "x"
                        hoverBackground: Theme.closeHover
                        hoverTextColor: Theme.white
                        Accessible.name: qsTr("关闭")
                        onClicked: root.close()
                    }
                }
            }

            // ---- Sidebar + workspace ----------------------------------
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Sidebar {
                    id: sidebar
                    Layout.preferredWidth: Theme.sidebarWidth
                    Layout.minimumWidth: Theme.sidebarWidth
                    Layout.maximumWidth: Theme.sidebarWidth
                    Layout.fillHeight: true
                    onAddGameRequested: addDialog.openEmpty()
                    onSettingsRequested: settingsDialog.open()
                }

                Item {
                    id: workspace
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    // Aim for 52% of the content height, but compress the hero
                    // first so the library keeps a usable viewport at the
                    // typical minimum size. Reserve enough space for empty
                    // states and scrollable cards on smaller work areas.
                    readonly property int minHeroHeight: Math.min(Theme.heroMinHeight,
                        Math.max(230, height - 260))
                    readonly property int heroHeight: {
                        const libraryReserve = Theme.libraryMinHeight + 20
                        const preferred = Math.round(
                            height * Theme.heroRatioPercent / 100)
                        return Math.max(minHeroHeight,
                            Math.min(preferred, height - libraryReserve))
                    }

                    ColumnLayout {
                        anchors {
                            fill: parent
                            leftMargin: Theme.pageMargin
                            rightMargin: Theme.pageMargin
                            topMargin: 12
                            bottomMargin: 0
                        }
                        spacing: 8

                        HeroPanel {
                            id: heroPanel
                            Layout.fillWidth: true
                            Layout.preferredHeight: workspace.heroHeight
                            Layout.minimumHeight: workspace.minHeroHeight
                            gameCount: App.totalGameCount
                            favoriteCount: App.favoriteCount
                            onMoreRequested: (x, y) => root.openGameContextMenu(App.heroGameId, x, y)
                            onLocateSaveRequested: (gameId) =>
                                saveWizardDialog.openFor(gameId)
                            onRepointRequested: (gameId) =>
                                propertiesDialog.openFor(gameId)
                        }

                        // ---- Library --------------------------------------
                        Item {
                            id: librarySlot
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 8

                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Theme.libraryHeaderHeight
                                    Layout.minimumHeight: Theme.libraryHeaderHeight

                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 10

                                        Text {
                                            text: App.searchText.length > 0
                                                || App.viewMode !== "all"
                                                ? qsTr("我的游戏 · %1 / %2 款")
                                                    .arg(grid.count)
                                                    .arg(App.totalGameCount)
                                                : qsTr("我的游戏 · %1 款")
                                                    .arg(App.totalGameCount)
                                            color: Theme.text
                                            font.family: Theme.displayFamily
                                            font.pixelSize: Theme.fontTitle
                                            font.bold: true
                                        }

                                        Item { Layout.fillWidth: true }

                                        Text {
                                            visible: App.totalGameCount > 0 && workspace.width > 900
                                            text: qsTr("拖入 exe 或文件夹即可添加")
                                            color: Theme.textMuted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontCaption
                                        }

                                        SoftTextField {
                                            id: searchField
                                            Layout.preferredWidth: 190
                                            Layout.preferredHeight: 30
                                            placeholderText: qsTr("搜索游戏（Ctrl+F）")
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontCaption
                                            selectByMouse: true
                                            text: App.searchText
                                            onTextEdited: App.setSearchText(text)
                                        }

                                        Button {
                                            id: searchClearButton
                                            visible: searchField.text.length > 0
                                            implicitWidth: 30
                                            implicitHeight: 30
                                            padding: 0
                                            flat: true
                                            Accessible.name: qsTr("清空搜索")
                                            onClicked: {
                                                App.setSearchText("")
                                                searchField.forceActiveFocus()
                                            }

                                            contentItem: AppIcon {
                                                anchors.centerIn: parent
                                                color: Theme.textSecondary
                                                iconSize: 14
                                                name: "x"
                                            }

                                            background: Rectangle {
                                                radius: Theme.radiusSmall
                                                color: searchClearButton.hovered
                                                    ? Theme.neutralHover
                                                    : "transparent"
                                            }
                                        }

                                        SoftComboBox {
                                            id: sortCombo
                                            Layout.preferredWidth: 132
                                            Layout.preferredHeight: 30
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontCaption
                                            model: [qsTr("名称"), qsTr("最近游玩"),
                                                qsTr("总时长"), qsTr("添加时间")]
                                            readonly property var sortValues:
                                                ["name", "recent", "playtime", "added"]
                                            currentIndex: Math.max(0,
                                                sortValues.indexOf(App.sortMode))
                                            onActivated: (index) =>
                                                App.setSortMode(sortValues[index])
                                        }
                                    }
                                }

                                LibraryGrid {
                                    id: grid
                                    contextGameId: contextMenu.visible ? contextMenu.gameId : ""
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    onAddGameRequested: addDialog.openEmpty()
                                    onPropertiesRequested: (gameId) =>
                                        propertiesDialog.openFor(gameId)
                                    onContextMenuRequested: (gameId, sceneX, sceneY) =>
                                        root.openGameContextMenu(gameId, sceneX, sceneY)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Drag-and-drop entry: folders are scanned directly; dropping an exe
        // scans its parent folder and preselects that executable.
        Rectangle {
            anchors.fill: parent
            radius: Theme.windowRadius
            color: Qt.alpha(Theme.accent, 0.15)
            border.width: 2
            border.color: Theme.accent
            visible: dropArea.containsDrag
        }

        DropArea {
            id: dropArea
            anchors.fill: parent
            onDropped: (drop) => {
                if (!drop.hasUrls || drop.urls.length === 0) return
                const target = drop.urls[0]
                if (target.toString().toLowerCase().endsWith(".exe")) {
                    addDialog.openWithExe(target)
                } else {
                    addDialog.scanFolder(target)
                }
                drop.acceptProposedAction()
            }
        }

        // Lightweight transient feedback in the bottom-right corner. Long
        // messages (typically error paths) are capped, wrapped anywhere and
        // elided after three lines instead of stretching off-screen. Error
        // toasts stay longer and expose a 查看日志 action that opens
        // App.logPath().
        Rectangle {
            id: toast

            readonly property real maxWidth: Math.min(560, root.width - 64)
            property bool actionVisible: false

            anchors {
                right: parent.right
                rightMargin: 24
                bottom: parent.bottom
                bottomMargin: 24
            }
            width: Math.min(maxWidth,
                Math.max(200, toastMetrics.advanceWidth + 32))
            height: toastContent.implicitHeight + 16
            radius: Math.min(18, height / 2)
            color: Theme.toastBg
            opacity: 0
            visible: opacity > 0
            z: 1000

            Behavior on opacity {
                NumberAnimation { duration: Theme.animMs }
            }

            TextMetrics {
                id: toastMetrics
                font: toastLabel.font
                text: toastLabel.text
            }

            Column {
                id: toastContent
                anchors.centerIn: parent
                width: toast.width - 32
                spacing: toast.actionVisible ? 5 : 0

                Text {
                    id: toastLabel
                    width: parent.width
                    color: Theme.white
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }

                Text {
                    id: toastAction
                    visible: toast.actionVisible
                    width: parent.width
                    text: qsTr("查看日志")
                    color: Qt.rgba(1, 1, 1, 0.92)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.bold: true
                    font.underline: true
                    horizontalAlignment: Text.AlignHCenter

                    HoverHandler {
                        id: logHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        acceptedButtons: Qt.LeftButton
                        onTapped: toast.openLog()
                    }

                    ToolTip.visible: logHover.hovered
                    ToolTip.text: App.logPath()
                }
            }

            Timer {
                id: toastTimer
                interval: 3000
                onTriggered: toast.opacity = 0
            }

            function show(message) {
                if (!message) return
                toastLabel.text = message
                actionVisible = false
                toastTimer.interval = 3000
                toast.opacity = 1
                toastTimer.restart()
            }

            function showError(message) {
                if (!message) return
                show(message)
                actionVisible = true
                toastTimer.interval = 8000
                toastTimer.restart()
            }

            function openLog() {
                toast.opacity = 0
                App.openLogFolder()
            }
        }

        // Invisible edge grips make the frameless window resizable.
        Item {
            id: resizeLayer
            anchors.fill: parent
            z: 900
            visible: !root.maximized

            readonly property int edge: 6
            readonly property int corner: 8

            MouseArea {
                x: 8
                y: 0
                width: parent.width - 16
                height: resizeLayer.edge
                cursorShape: Qt.SizeVerCursor
                onPressed: root.startSystemResize(Qt.TopEdge)
            }

            MouseArea {
                x: 8
                y: parent.height - height
                width: parent.width - 16
                height: resizeLayer.edge
                cursorShape: Qt.SizeVerCursor
                onPressed: root.startSystemResize(Qt.BottomEdge)
            }

            MouseArea {
                x: 0
                y: 8
                width: resizeLayer.edge
                height: parent.height - 16
                cursorShape: Qt.SizeHorCursor
                onPressed: root.startSystemResize(Qt.LeftEdge)
            }

            MouseArea {
                x: parent.width - width
                y: 8
                width: resizeLayer.edge
                height: parent.height - 16
                cursorShape: Qt.SizeHorCursor
                onPressed: root.startSystemResize(Qt.RightEdge)
            }

            MouseArea {
                width: resizeLayer.corner
                height: resizeLayer.corner
                cursorShape: Qt.SizeFDiagCursor
                onPressed: root.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
            }

            MouseArea {
                x: parent.width - width
                width: resizeLayer.corner
                height: resizeLayer.corner
                cursorShape: Qt.SizeBDiagCursor
                onPressed: root.startSystemResize(Qt.TopEdge | Qt.RightEdge)
            }

            MouseArea {
                y: parent.height - height
                width: resizeLayer.corner
                height: resizeLayer.corner
                cursorShape: Qt.SizeBDiagCursor
                onPressed: root.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
            }

            MouseArea {
                x: parent.width - width
                y: parent.height - height
                width: resizeLayer.corner
                height: resizeLayer.corner
                cursorShape: Qt.SizeFDiagCursor
                onPressed: root.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
            }
        }

        // Crisp 1px window silhouette on top of the content.
        Rectangle {
            anchors.fill: parent
            radius: root.maximized ? 0 : Theme.windowRadius
            color: "transparent"
            border.width: 1
            border.color: Theme.windowBorder
        }
    }

    AddGameDialog {
        id: addDialog
        onLocateSaveRequested: (gameId) => saveWizardDialog.openFor(gameId)
    }

    ContextMenu {
        id: contextMenu
        onPropertiesRequested: (gameId) => propertiesDialog.openFor(gameId)
        onRepointRequested: (gameId) => propertiesDialog.openFor(gameId)
        onLocateSaveRequested: (gameId) => saveWizardDialog.openFor(gameId)
        onRemoveRequested: (gameId) => removeDialog.openFor(gameId)
        onRestoreRequested: (gameId, backupId) =>
            backupDialog.openFor(gameId, backupId)
    }

    // Created only after the window hides with a running game. The menu keeps
    // the process reachable without adding a console or a second app window.
    // The Loader skips Qt Labs Platform on the offscreen test platform, which
    // has no native tray implementation.
    readonly property var tray: trayLoader.item

    Loader {
        id: trayLoader
        active: Qt.platform.pluginName !== "offscreen"

        sourceComponent: Platform.SystemTrayIcon {
            visible: root.trayActive
            icon.source: Theme.logoEmblem
            tooltip: qsTr("畅游")

            menu: Platform.Menu {
                Platform.MenuItem {
                    text: qsTr("显示畅游")
                    onTriggered: root.restoreFromTray()
                }

                Platform.MenuSeparator {}

                Platform.MenuItem {
                    text: qsTr("退出")
                    onTriggered: root.requestQuit()
                }
            }

            onActivated: (reason) => {
                if (reason === Platform.SystemTrayIcon.Trigger
                        || reason === Platform.SystemTrayIcon.DoubleClick) {
                    root.restoreFromTray()
                }
            }
        }
    }

    PropertiesDialog {
        id: propertiesDialog
        onQuitRequested: root.requestQuit()
        // Close the editor before the wizard takes over; save paths it writes
        // are persisted immediately by SaveWizard/App.setSavePaths.
        onLocateSaveRequested: (gameId) => {
            propertiesDialog.close()
            saveWizardDialog.openFor(gameId)
        }
        // Backup/restore are separate modal flows; do not stack two dialogs.
        onBackupRequested: (gameId) => {
            propertiesDialog.close()
            backupDialog.openFor(gameId)
        }
    }

    SaveWizardDialog {
        id: saveWizardDialog
        onSaved: (gameId) => toast.show(qsTr("已保存存档位置"))
    }

    BackupDialog {
        id: backupDialog
        onLocateSaveRequested: (gameId) => {
            backupDialog.close()
            saveWizardDialog.openFor(gameId)
        }
    }

    // Controller-level results are reported here so every entry point gets
    // the same feedback; BackupDialog additionally shows an inline status.
    Connections {
        target: Backup

        function onAutomaticBackupCreated(name) {
            toast.show(qsTr("已自动备份《%1》").arg(name))
        }

        function onBackupCreated(backupId) {
            if (!backupDialog.visible) toast.show(qsTr("存档备份完成"))
        }

        function onRestoreFinished(backupId) {
            if (!backupDialog.visible) toast.show(qsTr("存档还原完成"))
        }

        function onFailed(message) {
            if (!backupDialog.visible) toast.showError(message)
        }
    }

    SettingsDialog {
        id: settingsDialog
    }

    RemoveGameDialog {
        id: removeDialog
    }

    // Quitting is the only path that can drop an in-flight session, so it is
    // the only path that asks for confirmation.
    SoftDialog {
        id: quitConfirmDialog

        width: 460
        title: qsTr("退出畅游")

        contentItem: Text {
            width: 420
            text: App.autoBackup
                ? qsTr("游戏仍在运行。现在退出将丢失本次时长记录，也不会自动备份。仍要退出吗？")
                : qsTr("游戏仍在运行，退出将丢失本次时长记录。是否仍然退出？")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }

        footer: SoftDialogFooter {
            spacing: 10

            Item { Layout.fillWidth: true }

            SoftButton {
                text: qsTr("取消")
                onClicked: quitConfirmDialog.close()
            }

            SoftButton {
                text: qsTr("仍然退出")
                destructive: true
                highlighted: true
                onClicked: {
                    quitConfirmDialog.close()
                    if (root.saveWorkPending()) return
                    root.quitting = true
                    root.trayActive = false
                    Qt.quit()
                }
            }
        }
    }

    // Keyboard contract for the library/hero pair. Shortcuts are disabled
    // while a dialog or the context menu owns input.
    Shortcut {
        sequence: "Ctrl+O"
        enabled: !root.modalOpen
        onActivated: addDialog.openEmpty()
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: !root.modalOpen
        onActivated: {
            searchField.forceActiveFocus()
            searchField.selectAll()
        }
    }

    Shortcut {
        sequence: "F5"
        enabled: !root.modalOpen
        onActivated: App.reloadLibrary()
    }

    // Frameless windows have no system menu; keep a keyboard quit path that
    // shares the tray menu's running-game confirmation.
    Shortcut {
        sequence: "Ctrl+Q"
        enabled: !root.modalOpen
        onActivated: root.requestQuit()
    }

    // Escape clears an active search first; otherwise it drops the pin.
    Shortcut {
        sequence: "Escape"
        enabled: !root.modalOpen
        onActivated: {
            if (App.searchText.length > 0) {
                App.setSearchText("")
            } else {
                grid.cancelPreview()
                App.clearPin()
            }
        }
    }

    Shortcut {
        sequences: ["Return", "Enter", "Space"]
        autoRepeat: false
        enabled: root.gridNavigationEnabled && grid.keyboardTarget.length > 0
            && !(root.activeFocusItem instanceof AbstractButton)
        onActivated: grid.launchSelection()
    }

    // Leave native text-editing menus available while typing in search.
    Shortcut {
        sequences: ["Shift+F10", "Menu"]
        autoRepeat: false
        enabled: root.gridNavigationEnabled && App.heroGameId.length > 0
        onActivated: {
            const scene = heroPanel.mapToItem(null,
                heroPanel.width / 2, heroPanel.height / 2)
            root.openGameContextMenu(App.heroGameId, scene.x, scene.y)
        }
    }

    // Arrow navigation must not steal keys from the search field or the sort
    // combo while they have focus.
    readonly property bool gridNavigationEnabled: !root.modalOpen
        && !searchField.activeFocus && !sortCombo.activeFocus

    Shortcut {
        sequence: "Left"
        enabled: root.gridNavigationEnabled
        onActivated: grid.moveFocus(-1, 0)
    }

    Shortcut {
        sequence: "Right"
        enabled: root.gridNavigationEnabled
        onActivated: grid.moveFocus(1, 0)
    }

    Shortcut {
        sequence: "Up"
        enabled: root.gridNavigationEnabled
        onActivated: grid.moveFocus(0, -1)
    }

    Shortcut {
        sequence: "Down"
        enabled: root.gridNavigationEnabled
        onActivated: grid.moveFocus(0, 1)
    }

    Connections {
        target: App

        function onReducedMotionChanged() {
            Theme.reducedMotion = App.reducedMotion
        }

        function onGameAdded(id) {
            addDialog.close()
            App.pinGame(id)
            grid.selectGame(id)
        }

        function onGameRemoved(id) {
            toast.show(qsTr("已从游戏库中移除"))
        }

        function onSessionRecorded(id, seconds) {
            toast.show(qsTr("已记录本次游玩时长：%1 秒").arg(seconds))
        }

        function onErrorOccurred(message) {
            if (!propertiesDialog.visible && !addDialog.visible) toast.showError(message)
        }

        function onSavePathMissing(id, path) {
            if (propertiesDialog.visible && propertiesDialog.gameId === id) {
                propertiesDialog.requestAction("locate")
                return
            }
            if (backupDialog.visible) backupDialog.close()
            saveWizardDialog.openFor(id)
        }
    }
}
