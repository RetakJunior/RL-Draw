// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Dialogs
import RLDraw 1.0

Window {
    id: app
    visible: true
    title: "RL Draw"
    width: 400
    height: 820
    color: "#2d2d2f"
    property string page: "home"
    property string panel: ""
    property string shownPanel: ""
    property bool deleted: false
    property var itemInfo: ({})
    property int galleryRevision: 0
    property string exportKey: ""
    property string playbackTitle: ""
    onPanelChanged: {
        delayedClear.stop()
        if (panel === "") delayedClear.start()
        else {
            if (shownPanel !== "" && shownPanel !== panel) switchContent.restart()
            shownPanel = panel
        }
    }
    Timer { id: delayedClear; interval: 170; onTriggered: if (app.panel === "") app.shownPanel = "" }
    function play(key, name) {
        panel = ""
        if (!player.start(key)) {
            toast.show("Bu çizim için henüz tekrar kaydı yok.")
            return
        }
        playbackTitle = name
        page = "replay"
    }
    function saveImage(key, chooseFile) {
        panel = ""
        exportKey = key
        if (!chooseFile && canvas.hasPhotoLibrary()) canvas.exportImage(key, "")
        else exportDialog.open()
    }
    function options(item) {
        itemInfo = { id: item.id, title: item.title, replay: item.replay }
        panel = "project"
    }
    property int tip: 12
    property int diameter: 54
    property int alpha: 100
    property int water: 94
    property color ink: "#2349e7"
    property bool erasing: false
    property bool hiddenTools: false
    property bool landscape: width > height
    property var spec: canvas.preset(tip)
    readonly property bool inEditor: page === "draw"
    readonly property bool interactive: inEditor && panel === "" && !canvas.busy
    readonly property color graphite: "#3c3c3e"
    readonly property color accent: "#a3c3ef"
    readonly property color foreground: "#e2e3e7"
    readonly property color subtle: "#b4b4bd"
    function configure() {
        canvas.configure(tip, diameter, alpha/100, ink, erasing, water/100)
    }
    function edit() {
        panel = ""
        page = "draw"
        hiddenTools = false
        configure()
        canvas.fit()
    }
    function back() {
        if (canvas.busy) return
        if (panel !== "") panel = ""
        else if (page === "replay") { player.stop(); page = "gallery" }
        else if (inEditor) canvas.leave(false)
        else if (deleted) deleted = false
        else page = "home"
    }
    function toggleMix() {
        canvas.mixing = !canvas.mixing
        toast.show(canvas.mixing ? "Renk Karıştırma açık" : "Renk Karıştırma kapalı")
    }
    onClosing: close => {
        if (page !== "home" || panel !== "") {
            close.accepted = false
            back()
        }
    }
    Shortcut { sequence: "Ctrl+Shift+M"; enabled: app.interactive; onActivated: app.toggleMix() }
    Shortcut { sequence: "Ctrl+Z"; enabled: app.interactive; onActivated: canvas.undo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; enabled: app.interactive; onActivated: canvas.redo() }
    Shortcut { sequence: "E"; enabled: app.interactive; onActivated: { app.erasing = !app.erasing; app.configure() } }
    Shortcut { sequence: "Escape"; onActivated: app.back() }

    component ScreenPage: Item {
        property bool current: false
        anchors.fill: parent
        enabled: current && !canvas.busy
        visible: current || opacity > 0
        opacity: current ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 165; easing.type: Easing.OutCubic } }
    }
    component Label: Text {
        color: app.foreground
        font.pixelSize: 15
        font.weight: Font.Medium
        verticalAlignment: Text.AlignVCenter
    }
    Item {
        id: safe
        anchors.fill: parent
        anchors.leftMargin: canvas.insets.left
        anchors.rightMargin: canvas.insets.right
        anchors.topMargin: canvas.insets.top
        anchors.bottomMargin: canvas.insets.bottom
        ScreenPage {
            current: app.page === "home"
            ActionButton {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.top: parent.top
                anchors.topMargin: 8
                icon: "settings"
                hint: "Ayarlar"
                onClicked: app.panel = "settings"
            }
            Column {
                anchors.centerIn: parent
                spacing: app.landscape ? 20 : 46
                Row {
                    spacing: 15
                    anchors.horizontalCenter: parent.horizontalCenter
                    Image {
                        width: 72
                        height: 72
                        sourceSize.width: width * Screen.devicePixelRatio
                        sourceSize.height: height * Screen.devicePixelRatio
                        source: "qrc:/resources/org.rldraw.RLDraw.svg"
                    }
                    Label {
                        text: "RL Draw"
                        font.pixelSize: 43
                        font.weight: Font.DemiBold
                        font.letterSpacing: -1.5
                        height: 72
                    }
                }
                Row {
                    spacing: 36
                    anchors.horizontalCenter: parent.horizontalCenter
                    Repeater {
                        model: ["Galerim", "Yeni çizim"]
                        Column {
                            required property int index
                            required property string modelData
                            spacing: 12
                            ActionButton {
                                objectName: index === 0 ? "homeGallery" : "homeNew"
                                width: 88
                                height: width
                                radius: width/2
                                solid: true
                                border.width: 1
                                border.color: index ? app.accent : "#787880"
                                color: index ? "#40506b" : app.graphite
                                icon: index ? "plus" : "gallery"
                                hint: modelData
                                onClicked: {
                                    app.page = "gallery"
                                    if (index) app.panel = "new"
                                }
                            }
                            Label { text: modelData; anchors.horizontalCenter: parent.horizontalCenter }
                        }
                    }
                }
            }
            Label {
                text: "Sürüm 0.5.0"
                font.pixelSize: 12
                color: app.subtle
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 20
            }
        }
        ScreenPage {
            id: galleryPage
            current: app.page === "gallery"
            Rectangle {
                id: galleryBar
                width: parent.width
                height: 56
                color: app.graphite
                ActionButton { icon: "back"; hint: "Geri"; anchors.verticalCenter: parent.verticalCenter; onClicked: app.back() }
                Label {
                    anchors.centerIn: parent
                    text: app.deleted ? "Son silinenler" : "Galerim (" + gallery.count + ")"
                    font.pixelSize: 18
                }
                ActionButton {
                    objectName: "showTrash"
                    icon: app.deleted ? "gallery" : "trash"
                    hint: app.deleted ? "Galeri" : "Son silinenler"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: app.deleted = !app.deleted
                }
            }
            GridView {
                id: gallery
                anchors { left: parent.left; right: parent.right; top: galleryBar.bottom; bottom: galleryBottom.top; margins: 12 }
                cellWidth: width/Math.max(1, Math.floor(width/156))
                cellHeight: cellWidth + 52
                clip: true
                model: {
                    const revision = app.galleryRevision
                    return galleryPage.visible ? canvas.projects(app.deleted) : []
                }
                delegate: Item {
                    required property var modelData
                    required property int index
                    width: gallery.cellWidth
                    height: gallery.cellHeight
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 5
                        radius: 10
                        color: "#39393c"
                        Image {
                            width: parent.width - 16
                            height: width
                            x: 8
                            y: 8
                            asynchronous: true
                            cache: false
                            source: modelData.thumbnail
                            fillMode: Image.PreserveAspectFit
                        }
                        MouseArea {
                            objectName: "openProject" + index
                            anchors.fill: parent
                            onClicked: app.deleted ? app.options(modelData) : canvas.loadProject(modelData.id)
                            onPressAndHold: app.options(modelData)
                        }
                        Label {
                            x: 12
                            anchors.bottom: parent.bottom
                            height: 48
                            width: parent.width-62
                            elide: Text.ElideRight
                            text: modelData.title
                        }
                        ActionButton {
                            objectName: "projectMenu" + index
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            icon: "more"
                            hint: modelData.title + " seçenekleri"
                            onClicked: app.options(modelData)
                        }
                        ActionButton {
                            visible: modelData.replay && !app.deleted
                            objectName: "watch" + index
                            anchors.right: parent.right
                            anchors.rightMargin: 7
                            y: 7
                            color: "#dc24262d"
                            round: true
                            icon: "play"
                            label: "6×"
                            small: true
                            hint: "Çizim tekrarını izle"
                            onClicked: app.play(modelData.id, modelData.title)
                        }
                    }
                }
                Label {
                    anchors.centerIn: parent; visible: gallery.count === 0
                    text: app.deleted ? "Silinen çizim yok." : "İlk çizimin için Yeni’ye dokun."
                    color: app.subtle
                }
            }
            Rectangle {
                id: galleryBottom
                visible: !app.deleted
                width: parent.width
                anchors.bottom: parent.bottom
                height: 58
                color: app.graphite
                Row {
                    anchors.centerIn: parent
                    spacing: 12
                    ActionButton { icon: "plus"; label: "Yeni"; active: true; onClicked: app.panel = "new" }
                    ActionButton { icon: "image"; label: "Resmi yerleştir"; onClicked: importDialog.open() }
                }
            }
        }

        ScreenPage {
            id: editor
            current: app.inEditor
            readonly property bool side: app.landscape && width >= 570
            readonly property bool compact: width < 352 || height < 510
            PaintCanvas {
                id: canvas
                objectName: "canvas"
                enabled: app.interactive
                anchors.left: parent.left
                anchors.top: topBar.bottom
                anchors.bottom: tools.top
                anchors.right: editor.side ? adjustments.left : parent.right
                anchors.bottomMargin: editor.side ? 0 : adjustments.height
                clip: true
                onMessage: text => toast.show(text)
                onGalleryChanged: app.galleryRevision++
                onLoaded: app.edit()
                onDocumentLeft: key => {
                    app.deleted = false
                    if (key.length) app.play(key, app.playbackTitle)
                    if (app.page !== "replay") app.page = "gallery"
                }
            }
            Rectangle {
                enabled: false
                visible: canvas.showFps && !app.hiddenTools
                anchors { left: canvas.left; top: canvas.top; margins: 8 }
                width: 73; height: 26; radius: 6
                color: "#dc242429"
                Label {
                    anchors.centerIn: parent
                    font.pixelSize: 13
                    text: (canvas.fps || "–") + " FPS"
                }
            }
            Rectangle {
                id: topBar
                width: parent.width
                height: app.hiddenTools ? 0 : 56
                color: "#343436"
                visible: height > 0
                Row {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    ActionButton { icon: "undo"; hint: "Geri al"; enabled: canvas.canUndo; onClicked: canvas.undo() }
                    ActionButton { icon: "redo"; hint: "Yinele"; enabled: canvas.canRedo; onClicked: canvas.redo() }
                }
                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    ActionButton {
                        objectName: "mix"
                        active: canvas.mixing
                        solid: true
                        round: true
                        icon: "mix"
                        hint: "Renk Karıştırma " + (canvas.mixing ? "açık" : "kapalı")
                        label: (topBar.width >= 460 ? "Renk Karıştırma · " : topBar.width >= 354 ? "Karışım · " : "")
                               + (canvas.mixing ? "Açık" : "Kapalı")
                        small: true
                        onClicked: app.toggleMix()
                    }
                    ActionButton {
                        icon: "fit"
                        solid: true
                        round: true
                        hint: "Tuvali sığdır"
                        visible: parent.parent.width >= 315
                        onClicked: canvas.fit()
                    }
                    ActionButton { objectName: "drawingMenu"; icon: "more"; solid: true; round: true; hint: "Çizim menüsü"; onClicked: app.panel = "menu" }
                }
            }
            Rectangle {
                id: adjustments
                color: app.graphite
                anchors.bottom: tools.top
                anchors.right: parent.right
                width: editor.side ? Math.min(290, parent.width * .39) : parent.width
                height: app.hiddenTools ? 0 : editor.side ? parent.height - topBar.height - tools.height : 96
                visible: height > 0
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    Label { visible: editor.side; text: "Fırça boyutu"; x: 12; height: 24; font.pixelSize: 12; color: app.subtle }
                    ValueSlider {
                        name: "Fırça boyutu"
                        width: parent.width
                        value: app.diameter
                        unit: " px"
                        minimum: 1
                        maximum: 300
                        onEdited: next => { app.diameter = next; app.configure() }
                    }
                    Label { visible: editor.side; text: "Opaklık"; x: 12; height: 24; font.pixelSize: 12; color: app.subtle }
                    ValueSlider {
                        name: "Opaklık"
                        width: parent.width
                        value: app.alpha
                        ink: "#cbccd0"
                        onEdited: next => { app.alpha = next; app.configure() }
                    }
                }
            }
            Rectangle {
                id: tools
                anchors.bottom: parent.bottom
                width: parent.width
                height: app.hiddenTools ? 0 : 58
                visible: height > 0
                color: "#252527"
                Row {
                    anchors.centerIn: parent
                    spacing: Math.max(0,Math.min(28,(tools.width-(editor.compact ? 288 : 336))/(editor.compact ? 5 : 6)))
                    ActionButton {
                        objectName: "eraser"
                        icon: "eraser"
                        hint: "Silgi"
                        active: app.erasing
                        onClicked: { app.erasing = !app.erasing; app.configure() }
                    }
                    ActionButton {
                        icon: "brush"
                        hint: "Fırçalar"
                        active: !app.erasing
                        onClicked: app.panel = "brush"
                    }
                    ActionButton {
                        visible: !editor.compact
                        hint: "Fırça ayarları"
                        onClicked: app.panel = "brush"
                        Rectangle {
                            anchors.centerIn: parent
                            width: 39; height: width; radius: width/2
                            color: "#55565c"; border.color: "#898a94"
                            Label { anchors.centerIn: parent; text: app.diameter; font.pixelSize: 13 }
                        }
                    }
                    ActionButton {
                        hint: "Renk seç"
                        onClicked: app.panel = "color"
                        Rectangle {
                            width: 32; height: 32; radius: 6
                            anchors.centerIn: parent
                            color: app.ink
                            border.color: "#a0a0a0"
                        }
                    }
                    ActionButton { objectName: "hide"; icon: "hide"; hint: "Araçları gizle"; onClicked: app.hiddenTools = true }
                    ActionButton { icon: "layers"; hint: "Katmanlar"; onClicked: app.panel = "layers" }
                    ActionButton { icon: "back"; hint: "Galeriye dön"; onClicked: app.back() }
                }
            }
            ActionButton {
                visible: app.hiddenTools
                objectName: "show"
                icon: "show"
                round: true
                solid: true
                hint: "Araçları göster"
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 8
                onClicked: app.hiddenTools = false
            }
        }
        ScreenPage {
            current: app.page === "replay"
            Rectangle {
                id: replayBar
                width: parent.width; height: 56
                color: app.graphite
                ActionButton { objectName: "exitPlayer"; icon: "back"; hint: "Galeri"; onClicked: app.back() }
                Label {
                    anchors.centerIn: parent; text: app.playbackTitle
                    width: parent.width - 128; horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight; font.pixelSize: 18
                }
                Label {
                    anchors.right: parent.right; anchors.rightMargin: 18; height: parent.height
                    text: "6×"; color: app.accent; font.pixelSize: 19
                }
            }
            ReplayView {
                id: player
                objectName: "player"
                anchors { top: replayBar.bottom; bottom: replayControls.top; left: parent.left; right: parent.right }
                onDamaged: { app.back(); toast.show("Tekrar kaydı okunamadı.") }
                MouseArea { anchors.fill: parent; onClicked: player.toggle() }
            }
            Rectangle {
                id: replayControls
                anchors.bottom: parent.bottom
                width: parent.width; height: 64
                color: app.graphite
                ActionButton {
                    objectName: "toggleReplay"
                    anchors.verticalCenter: parent.verticalCenter
                    x: 8
                    icon: player.finished ? "restore" : player.playing ? "pause" : "play"
                    hint: player.finished ? "Tekrar izle" : player.playing ? "Duraklat" : "Oynat"
                    onClicked: player.toggle()
                }
                Rectangle {
                    height: 5; radius: 3; color: "#242427"
                    anchors { verticalCenter: parent.verticalCenter; left: parent.left; right: parent.right
                        leftMargin: 68; rightMargin: 74 }
                    Rectangle { width: parent.width * player.progress; height: 5; radius: 3; color: app.accent }
                }
                Label { anchors.right: parent.right; anchors.rightMargin: 14; height: parent.height
                    text: Math.round(player.progress * 100) + "%" }
            }
        }
        Rectangle {
            id: overlay
            anchors.fill: parent
            enabled: app.panel !== ""
            visible: opacity > 0 || enabled
            opacity: enabled ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 155; easing.type: Easing.OutCubic } }
            color: "#88000000"
            MouseArea { anchors.fill: parent; onClicked: app.panel = "" }
            Rectangle {
                id: popup
                transform: Translate { y: (1-overlay.opacity)*24 }
                Behavior on height { enabled: overlay.opacity > .95; NumberAnimation { duration: 145; easing.type: Easing.OutCubic } }
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                width: Math.min(parent.width - 16, 490)
                height: Math.min(parent.height - 16, loader.height + 76)
                radius: 16
                color: "#333335"
                border.color: "#5b5b60"
                MouseArea { anchors.fill: parent }
                Label {
                    x: 18; height: 58; font.pixelSize: 19
                    text: ({new:"Yeni", brush:"Fırçalar", color:"Renk", menu:"Çizim",
                             layers:"Katmanlar", settings:"Ayarlar", about:"Lisanslar",
                             project:app.itemInfo.title, erase:"Kalıcı olarak sil"})[app.shownPanel] || ""
                }
                ActionButton {
                    icon: "close"; hint: "Kapat"; x: parent.width - 55; y: 5
                    onClicked: app.panel = ""
                }
                Flickable {
                    id: scroll
                    anchors { left: parent.left; right: parent.right; top: parent.top; bottom: parent.bottom
                        topMargin: 58; bottomMargin: 10; leftMargin: 10; rightMargin: 10 }
                    contentWidth: width
                    contentHeight: loader.height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    Loader {
                        id: loader
                        NumberAnimation {
                            id: switchContent
                            target: loader; property: "opacity"; from: .35; to: 1
                            duration: 160; easing.type: Easing.OutCubic
                        }
                        width: parent.width
                        sourceComponent: ({"new":newPage, brush:brushPage, color:colorPage, menu:menuPage,
                                layers:layerPage, settings:settingsPage, about:aboutPage, project:projectPage,
                                erase:erasePage})[app.shownPanel] || null
                        onLoaded: scroll.contentY = 0
                    }
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: canvas.busy
            color: "#77000000"
            MouseArea { anchors.fill: parent }
            Label { anchors.centerIn: parent; text: app.inEditor ? "Kaydediliyor…" : "Açılıyor…" }
        }
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height*.67
            width: Math.min(parent.width-24, notice.implicitWidth+32)
            height: notice.height+20
            color: "#f1222225"
            radius: 12
            visible: timer.running
            function show(msg) { notice.text = msg; timer.restart() }
            Label {
                id: notice
                anchors.centerIn: parent
                width: parent.width - 28
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
            Timer { id: timer; interval: 1700 }
        }
    }

    component MenuRow: Rectangle {
        id: entry
        property string icon
        property string title
        property string detail
        property bool selected: false
        signal activated()
        width: parent.width
        height: 54
        radius: 6
        color: hit.pressed ? "#536581" : selected ? "#435471" : "#414144"
        Accessible.role: Accessible.Button
        Accessible.name: title + " " + detail
        Accessible.onPressAction: activated()
        Image {
            x: 12; anchors.verticalCenter: parent.verticalCenter
            width: 22; height: 22
            sourceSize.width: width * Screen.devicePixelRatio
            sourceSize.height: height * Screen.devicePixelRatio
            source: entry.icon.length ? ("qrc:/icons/" + entry.icon + ".svg") : ""
        }
        Label {
            x: entry.icon.length ? 48 : 16
            height: parent.height
            width: parent.width - x - desc.width - 24
            elide: Text.ElideRight
            text: entry.title
        }
        Label {
            id: desc
            anchors.right: parent.right
            anchors.rightMargin: 14
            height: parent.height
            color: app.accent
            text: entry.detail
            font.pixelSize: 14
        }
        MouseArea { id: hit; anchors.fill: parent; onClicked: entry.activated() }
    }
    component PaperPicker: Column {
        id: picker
        width: parent.width
        spacing: 3
        property bool expanded: false
        MenuRow {
            objectName: "paperPicker"
            height: app.landscape ? 48 : 54
            icon: "paper"
            title: "Yüzey"
            detail: canvas.papers[canvas.paper] + (picker.expanded ? "  ▴" : "  ▾")
            onActivated: picker.expanded = !picker.expanded
        }
        Repeater {
            model: picker.expanded ? canvas.papers : []
            Rectangle {
                required property string modelData
                required property int index
                objectName: "paper" + index
                width: picker.width
                height: app.landscape && picker.width >= 340 ? 58 : 66
                radius: 7
                color: tap.pressed ? "#536581" : canvas.paper === index ? "#435471" : "#29292c"
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData
                Accessible.checked: canvas.paper === index
                Accessible.onPressAction: choose()
                function choose() {
                    canvas.paper = index
                    picker.expanded = false
                }
                Image {
                    source: "image://paper/" + index
                    x: 10; width: 80; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    x: 102
                    width: parent.width - 138
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 3
                    Label { text: modelData; width: parent.width; elide: Text.ElideRight }
                    Label {
                        text: ["Pürüzsüz · az emici", "İnce doku · orta emici",
                            "Derin doku · çok emici", "Dokuma · az emici"][index]
                        font.pixelSize: 12
                        color: "#c7ceda"
                        width: parent.width
                        wrapMode: Text.Wrap
                    }
                }
                Image {
                    visible: canvas.paper === index
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20; height: 20
                    source: "qrc:/icons/check.svg"
                }
                MouseArea { id: tap; anchors.fill: parent; onClicked: parent.choose() }
            }
        }
    }
    Component {
        id: newPage
        Column {
            spacing: 3
            MenuRow {
                title: "Resmi yerleştir"
                icon: "image"
                onActivated: importDialog.open()
            }
            PaperPicker {}
            Label { text: "Özel boyut (px)"; x: 12; height: 38; color: app.subtle; font.pixelSize: 13 }
            Row {
                width: parent.width
                spacing: 6
                Repeater {
                    id: dimensions
                    model: 2
                    Rectangle {
                        required property int index
                        property alias number: input.text
                        height: 48
                        width: (parent.width - 64)/2
                        color: "#252527"
                        radius: 8
                        TextInput {
                            id: input
                            anchors.fill: parent
                            text: "2000"
                            color: app.foreground
                            font.pixelSize: 16
                            verticalAlignment: TextInput.AlignVCenter
                            horizontalAlignment: TextInput.AlignHCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 8192 }
                            Accessible.name: index ? "Yükseklik" : "Genişlik"
                            onActiveFocusChanged: if (activeFocus) selectAll()
                        }
                    }
                }
                ActionButton {
                    objectName: "customCreate"
                    icon: "check"
                    hint: "Tuval oluştur"
                    active: true
                    onClicked: {
                        Qt.inputMethod.hide()
                        if (canvas.create(Number(dimensions.itemAt(0).number),Number(dimensions.itemAt(1).number))) app.edit()
                    }
                }
            }
            Label { text: "İllüstrasyon"; x: 12; height: 38; color: app.subtle; font.pixelSize: 13 }
            Repeater {
                model: [["HD",1080,2340],["1:1 (2K)",2048,2048],["3:4 (2K)",1536,2048],
                        ["9:16",1080,1920],["X başlığı",1500,500],["Sohbet damgası",370,320],
                        ["Dikey",690,4096],["Kartpostal",1181,1748],["A4 · 150 dpi",1240,1754]]
                MenuRow {
                    required property var modelData
                    title: modelData[0]
                    detail: modelData[1] + " × " + modelData[2]
                    icon: "file"
                    onActivated: if (canvas.create(modelData[1], modelData[2])) app.edit()
                }
            }
        }
    }
    Component {
        id: projectPage
        Column {
            spacing: 4
            MenuRow {
                visible: !app.deleted
                icon: "brush"; title: "Düzenle"
                onActivated: { app.panel = ""; canvas.loadProject(app.itemInfo.id) }
            }
            MenuRow {
                visible: !app.deleted && !!app.itemInfo.replay
                icon: "play"; title: "Çizimi izle"; detail: "6×"
                onActivated: app.play(app.itemInfo.id, app.itemInfo.title)
            }
            MenuRow {
                visible: !app.deleted
                icon: "image"; title: "Resmi kaydet"; detail: "PNG"
                onActivated: app.saveImage(app.itemInfo.id, false)
            }
            MenuRow {
                objectName: "moveProject"
                icon: app.deleted ? "restore" : "trash"
                title: app.deleted ? "Geri yükle" : "Son silinenlere taşı"
                onActivated: {
                    if (canvas.moveProject(app.itemInfo.id,!app.deleted)) {
                        app.panel = ""
                        toast.show(app.deleted ? "Çizim geri yüklendi." : "Son silinenlere taşındı.")
                    }
                }
            }
            MenuRow {
                visible: app.deleted
                objectName: "permanent"
                icon: "trash"; title: "Kalıcı olarak sil…"
                onActivated: app.panel = "erase"
            }
        }
    }
    Component {
        id: erasePage
        Column {
            spacing: 8
            Label {
                x: 8; width: parent.width-16; wrapMode: Text.Wrap; bottomPadding: 10
                text: app.itemInfo.title + " ve tekrar kaydı silinecek. Bu işlem geri alınamaz."
            }
            ActionButton {
                objectName: "confirmErase"
                width: parent.width; color: "#934443"; label: "Kalıcı olarak sil"
                onClicked: if (canvas.eraseProject(app.itemInfo.id)) app.panel = ""
            }
            ActionButton { width: parent.width; solid: true; label: "Vazgeç"; onClicked: app.panel = "" }
        }
    }
    Component {
        id: menuPage
        Column {
            spacing: 3
            PaperPicker {}
            MenuRow { icon: "save"; title: "Çizimi kaydet"; detail: "Galerim"
                onActivated: { app.panel = ""; canvas.saveNow() } }
            MenuRow { icon: "image"; title: "Resmi kaydet"; detail: "PNG"
                onActivated: app.saveImage(canvas.projectId, false) }
            MenuRow { visible: canvas.hasPhotoLibrary(); icon: "export"; title: "Dosyaya kaydet…"
                onActivated: app.saveImage(canvas.projectId, true) }
            MenuRow { icon: "play"; title: "Kaydet ve izle"; detail: "6×"
                onActivated: { app.playbackTitle = canvas.title; app.panel = ""; canvas.leave(true) } }
            MenuRow { icon: "fit"; title: "Tuvali sığdır"; detail: canvas.sheet.width + " × " + canvas.sheet.height
                onActivated: { canvas.fit(); app.panel = "" } }
            MenuRow { icon: "settings"; title: "Ayarlar"; onActivated: app.panel = "settings" }
            MenuRow { icon: "gallery"; title: "Kaydet ve galeriye dön"; onActivated: { app.panel = ""; app.back() } }
        }
    }
    Component {
        id: brushPage
        Column {
            spacing: 3
            Label { text: app.spec.family + " · " + app.spec.name; color: app.accent; height: 36; x: 10 }
            Label { text: "Su miktarı"; visible: app.spec.paintop === "rlwater"; height: 28; x: 10 }
            ValueSlider {
                name: "Su miktarı"
                width: parent.width
                visible: app.spec.paintop === "rlwater"
                value: app.water
                onEdited: next => { app.water = next; app.configure() }
            }
            Repeater {
                model: canvas.presets
                MenuRow {
                    required property int index
                    required property string modelData
                    title: modelData
                    detail: canvas.preset(index).family
                    selected: index === app.tip
                    onActivated: {
                        app.tip = index
                        app.diameter = app.spec.diameter
                        app.water = Math.round(app.spec.liquid*100)
                        app.erasing = false
                        app.configure()
                        app.panel = ""
                    }
                }
            }
        }
    }
    Component {
        id: layerPage
        Column {
            spacing: 4
            Row {
                spacing: 10
                ActionButton { label: "Katman ekle"; icon: "plus"; active: true; onClicked: canvas.addLayer() }
                ActionButton { icon: "trash"; hint: "Katmanı sil"; enabled: canvas.layerCount > 1; onClicked: canvas.removeLayer() }
            }
            Repeater {
                model: canvas.layerCount
                Row {
                    required property int index
                    property int target: canvas.layerCount-index-1
                    width: parent.width
                    ActionButton {
                        icon: "eye"; hint: "Görünürlük"
                        property bool shown: canvas.visibleLayer(parent.target)
                        opacity: shown ? 1 : .35
                        onClicked: { canvas.toggleLayer(parent.target); shown = canvas.visibleLayer(parent.target) }
                    }
                    MenuRow {
                        width: parent.width-48
                        title: "Katman " + (parent.target+1)
                        selected: canvas.selected === parent.target
                        onActivated: { canvas.selectLayer(parent.target); app.panel = "" }
                    }
                }
            }
        }
    }
    Component {
        id: colorPage
        Column {
            spacing: 8
            Rectangle {
                width: parent.width
                height: 56
                radius: 9
                color: app.ink
                Label {
                    anchors.centerIn: parent
                    text: app.ink.toString().toUpperCase()
                    color: app.ink.hslLightness > .55 ? "#202022" : "white"
                }
            }
            Grid {
                width: parent.width
                columns: Math.max(1, Math.floor(width / 48))
                Repeater {
                    model: ["#17171d","#ffffff","#808080","#9f6849","#cd333b","#fa8040","#ffcf32","#ffff00",
                            "#3bac74","#16ccc0","#15affe","#2349e7","#0000ff","#7642d4","#e657aa","#ffbfa0"]
                    Item {
                        required property string modelData
                        width: parent.width/parent.columns
                        height: 48
                        Rectangle {
                            anchors.centerIn: parent
                            width: 38; height: 38; radius: 9
                            color: modelData
                            border.width: app.ink == color ? 3 : 1
                            border.color: app.ink == color ? app.accent : "#595960"
                        }
                        MouseArea { anchors.fill: parent; onClicked: { app.ink = modelData; app.erasing = false; app.configure() } }
                    }
                }
            }
            Repeater {
                model: ["K","Y","M"]
                ValueSlider {
                    required property int index
                    required property string modelData
                    name: modelData
                    unit: " " + modelData
                    maximum: 255
                    width: parent.width
                    ink: ["#e45151","#61cb89","#6297f2"][index]
                    value: Math.round([app.ink.r,app.ink.g,app.ink.b][index] * 255)
                    onEdited: next => {
                        const channels = [app.ink.r, app.ink.g, app.ink.b]
                        channels[index] = next/255
                        app.ink = Qt.rgba(channels[0],channels[1],channels[2],1)
                        app.erasing = false
                        app.configure()
                    }
                }
            }
            ActionButton { width: parent.width; label: "Tamam"; active: true; onClicked: app.panel = "" }
        }
    }
    Component {
        id: settingsPage
        Column {
            spacing: 4
            Label { text: "Kalite · " + canvas.quality; height: 36; x: 10 }
            Repeater {
                model: ["Otomatik","Ekonomik","Yüksek"]
                MenuRow {
                    required property int index
                    required property string modelData
                    title: modelData
                    selected: canvas.qualityLevel === index
                    onActivated: canvas.setQuality(index)
                }
            }
            MenuRow {
                objectName: "fpsToggle"
                title: "FPS göstergesi"
                detail: canvas.showFps ? "Açık" : "Kapalı"
                selected: canvas.showFps
                onActivated: canvas.showFps = !canvas.showFps
            }
            MenuRow { icon: "info"; title: "Açık kaynak lisansları"; onActivated: app.panel = "about" }
        }
    }
    Component {
        id: aboutPage
        Label { width: parent.width; text: canvas.notices(); font.pixelSize: 13; wrapMode: Text.Wrap }
    }
    FileDialog {
        id: exportDialog
        title: "PNG olarak kaydet"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: ["PNG (*.png)"]
        onAccepted: canvas.exportImage(app.exportKey, selectedFile)
    }
    FileDialog {
        id: importDialog
        title: "Resmi yerleştir"
        nameFilters: ["Resimler (*.png *.jpg *.jpeg)"]
        onAccepted: if (canvas.create(0, 0, selectedFile)) app.edit()
    }
}
