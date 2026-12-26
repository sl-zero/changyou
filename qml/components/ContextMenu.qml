import QtQuick
import QtQuick.Controls
import ChangYou

// Library card context menu. Game and save folders open in Explorer; the
// backup entry and restore submenu hand the game to BackupDialog in Main.
SoftMenu {
    id: root

    minimumWidth: 240

    property string gameId: ""
    property var details: ({})
    readonly property var savePaths: details.savePaths ? details.savePaths : []

    signal propertiesRequested(string gameId)
    signal removeRequested(string gameId)
    // Emitted from the 重新定位 entry shown for games whose executable has
    // moved; Main opens the properties dialog so the path can be corrected.
    signal repointRequested(string gameId)
    // Opens the first-run save-location wizard for this game.
    signal locateSaveRequested(string gameId)
    // Opens BackupDialog with a restore preselected from the submenu.
    signal restoreRequested(string gameId, string backupId)

    function formatBackupSize(bytes) {
        const value = Math.max(0, Number(bytes) || 0)
        if (value >= 1024 * 1024) {
            return qsTr("%1 MB").arg((value / (1024 * 1024)).toFixed(1))
        }
        if (value >= 1024) {
            return qsTr("%1 KB").arg((value / 1024).toFixed(1))
        }
        return qsTr("%1 B").arg(value)
    }

    function formatBackup(record) {
        if (!record || !record.id) return ""
        const date = new Date(record.createdAt)
        const when = isNaN(date.getTime())
            ? String(record.createdAt)
            : Qt.formatDateTime(date, "MM-dd HH:mm")
        return when + " · " + formatBackupSize(record.sizeBytes) + " · "
            + qsTr("%1 个文件").arg(Number(record.fileCount) || 0)
    }

    // The save-folder entry shape depends on how many locations are
    // configured: one direct item or a submenu with one entry per path. It is
    // inserted/removed dynamically because invisible MenuItems and nested
    // Menus still leave a row in the parent menu layout. Games with no save
    // location use the static 定位存档位置… item below.
    property var saveEntry: null
    property string saveEntryKind: ""
    // Insert the "open save folder" row directly before 备份存档 so a hidden
    // or dynamically removed 重新定位 row cannot shift it.
    function saveEntryPosition() {
        for (let index = 0; index < root.count; ++index) {
            if (root.itemAt(index) === backupAnchorItem) return index
        }
        return 3
    }

    // 重新定位 is inserted only for games whose executable is missing. An
    // invisible MenuItem would still reserve a blank row at the top.
    property var repointItem: null

    Component {
        id: repointItemComponent

        SoftMenuItem {
            text: qsTr("重新定位")
            onClicked: root.repointRequested(root.gameId)
        }
    }

    function clearRepointItem() {
        if (repointItem === null) return
        root.removeItem(repointItem)
        repointItem.destroy()
        repointItem = null
    }

    function syncRepointItem() {
        const needed = root.gameId.length > 0 && root.details.missing === true
        if (needed && repointItem === null) {
            repointItem = repointItemComponent.createObject(root)
            if (repointItem !== null) root.insertItem(0, repointItem)
        } else if (!needed) {
            clearRepointItem()
        }
    }

    Component {
        id: directSaveItemComponent

        SoftMenuItem {
            text: qsTr("打开存档文件夹")
            onClicked: App.openSaveFolder(root.gameId)
        }
    }

    Component {
        id: saveSubmenuComponent

        SoftMenu {
            minimumWidth: 360
            title: qsTr("打开存档文件夹")

            Repeater {
                model: root.savePaths

                SoftMenuItem {
                    required property var modelData

                    text: (modelData.label
                        && String(modelData.label).length > 0
                        ? String(modelData.label)
                        : qsTr("存档")) + " · " + String(modelData.path)
                    onClicked: App.openSaveFolder(root.gameId,
                        String(modelData.path))
                }
            }
        }
    }

    function clearSaveEntry() {
        if (saveEntry === null) return
        if (saveEntryKind === "menu") {
            root.removeMenu(saveEntry)
        } else {
            root.removeItem(saveEntry)
        }
        saveEntry.destroy()
        saveEntry = null
        saveEntryKind = ""
    }

    function syncSaveEntry() {
        const count = savePaths.length
        const kind = count > 1 ? "menu" : (count === 1 ? "direct" : "none")
        if (saveEntry !== null && saveEntryKind === kind) return

        clearSaveEntry()
        if (kind === "menu") {
            saveEntry = saveSubmenuComponent.createObject(root)
            if (saveEntry !== null) {
                root.insertMenu(saveEntryPosition(), saveEntry)
            }
        } else if (kind === "direct") {
            saveEntry = directSaveItemComponent.createObject(root)
            if (saveEntry !== null) {
                root.insertItem(saveEntryPosition(), saveEntry)
            }
        }
        saveEntryKind = saveEntry !== null ? kind : ""
    }

    Component.onCompleted: syncSaveEntry()
    onSavePathsChanged: syncSaveEntry()
    onDetailsChanged: syncRepointItem()

    function prepare(id) {
        gameId = id
        details = id.length > 0 ? App.gameDetails(id) : ({})
        // The restore submenu refreshes itself when opened; listing here would
        // repeat the directory scan on every right-click.
    }

    SoftMenuItem {
        text: qsTr("启动")
        enabled: root.gameId.length > 0 && !root.details.running
            && !root.details.missing
        onClicked: App.launchGame(root.gameId)
    }

    // Single locate entry for every shape. With no configured save location
    // the label makes the action explicit; otherwise it stays 定位存档.
    SoftMenuItem {
        text: root.savePaths.length === 0
            ? qsTr("定位存档位置…")
            : qsTr("定位存档")
        enabled: root.gameId.length > 0 && !root.details.running
        onClicked: root.locateSaveRequested(root.gameId)
    }

    SoftMenuItem {
        text: qsTr("浏览本地文件")
        enabled: root.gameId.length > 0 && root.details.missing !== true
        onClicked: App.openGameFolder(root.gameId)
    }

    // Immediate backup per the brief; controller refusals (running, no save
    // paths) arrive through Backup.failed and Main's toast.
    SoftMenuItem {
        id: backupAnchorItem
        text: qsTr("备份存档")
        enabled: root.gameId.length > 0 && !Backup.busy && !root.details.running
        onClicked: Backup.createBackup(root.gameId)
    }

    // Nested menu refreshed from Backup each time it opens. A Repeater keeps
    // the empty-state row dynamic so no invisible placeholder row is left
    // behind (invisible items still occupy a row in a Menu).
    SoftMenu {
        id: restoreMenu
        title: qsTr("还原存档")
        enabled: root.gameId.length > 0 && !Backup.busy
        minimumWidth: 360

        onOpenedChanged: {
            if (opened && root.gameId.length > 0) Backup.refresh(root.gameId)
        }

        Repeater {
            model: Backup.backups

            SoftMenuItem {
                required property var modelData

                text: root.formatBackup(modelData)
                enabled: !root.details.running
                onClicked: root.restoreRequested(root.gameId,
                    String(modelData.id))
            }
        }

        Repeater {
            model: Backup.backups.length === 0 ? 1 : 0

            SoftMenuItem {
                text: qsTr("暂无备份")
                enabled: false
            }
        }
    }

    SoftMenuSeparator {}

    SoftMenuItem {
        text: qsTr("属性")
        enabled: root.gameId.length > 0
        onClicked: root.propertiesRequested(root.gameId)
    }

    SoftMenuItem {
        text: qsTr("从库中移除…")
        enabled: root.gameId.length > 0
        onClicked: root.removeRequested(root.gameId)
    }
}
