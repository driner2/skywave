import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtCore
import Skywave

ApplicationWindow {
    id: win
    width: 1280
    height: 800
    minimumWidth: 760
    minimumHeight: 520
    visible: true
    title: "Skywave"
    color: "#05060a"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    // The station list can be put away to give the globe the whole window;
    // the choice is remembered.
    property alias listShown: prefs.listShown
    readonly property bool mirrored: Qt.application.layoutDirection === Qt.RightToLeft

    Settings {
        id: prefs
        objectName: "prefs"
        property bool listShown: true
        property bool showCities: true
        // Empty: follow Omarchy's language and the theme's accent.
        property string language: ""
        property string stationColor: ""
        property string favoriteColor: "#FFFFFF"
        property real pointScale: 1.0
    }
    // The settings' language wins over Omarchy's while one is picked.
    Binding { target: translator; property: "chosenLanguage"; value: prefs.language }
    readonly property color pointColor: prefs.stationColor !== "" ? prefs.stationColor : theme.accent

    SettingsPanel {
        id: settingsPanel
        objectName: "settingsPanel"
        prefs: prefs
    }

    function showSearch() {
        listShown = true
        searchField.forceActiveFocus()
    }
    // The station that's selected (and, unless stopped, playing).
    property int currentIndex: -1
    property var current: currentIndex >= 0 && stations.revision >= 0 && stations.favoritesRevision >= 0
                          ? stations.station(currentIndex) : null
    property int hoveredIndex: -1
    property var nearbyList: []
    property var searchList: []
    property var favoriteList: { stations.favoritesRevision; stations.revision; return stations.favorites() }
    readonly property bool searching: searchField.text.trim().length > 0
    readonly property var shownList: searching ? searchList : (tabs.currentIndex === 0 ? nearbyList : favoriteList)
    readonly property bool typing: searchField.activeFocus

    function selectStation(index, fly) {
        if (index < 0)
            return
        var s = stations.station(index)
        currentIndex = index
        player.play(index, s.name, s.url)
        stations.reportClick(index)
        if (!searching)
            nearbyList = stations.nearby(index)
        if (fly && s.placed)
            flyTo(s.lat, s.lon, Math.max(globe.zoom, 2.6))
    }

    function flyTo(lat, lon, zoom) {
        inertia.stop()
        // The short way round.
        var delta = ((lon - globe.centerLon) % 360 + 540) % 360 - 180
        latAnimation.to = lat
        lonAnimation.from = globe.centerLon
        lonAnimation.to = globe.centerLon + delta
        zoomAnimation.to = zoom
        flight.restart()
    }

    function step(offset) {
        var list = shownList
        if (!list || list.length === 0)
            return
        var at = -1
        for (var i = 0; i < list.length; i++)
            if (list[i].index === currentIndex) { at = i; break }
        var next = at < 0 ? 0 : (at + offset + list.length) % list.length
        stationList.currentIndex = next
        stationList.positionViewAtIndex(next, ListView.Contain)
        selectStation(list[next].index, true)
    }

    function spin() {
        var index = stations.randomIndex()
        if (index >= 0) {
            searchField.text = ""
            tabs.currentIndex = 0
            selectStation(index, true)
        }
    }

    // Single keys only while not typing in the search field.
    Shortcut { sequence: "?"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: !win.typing; context: Qt.ApplicationShortcut
        onActivated: currentIndex >= 0 ? player.toggle() : win.spin() }
    Shortcut { sequence: "R"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.spin() }
    Shortcut { sequence: "F"; enabled: !win.typing && win.currentIndex >= 0; context: Qt.ApplicationShortcut
        onActivated: stations.toggleFavorite(win.currentIndex) }
    Shortcut { sequence: "N"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.step(1) }
    Shortcut { sequence: "P"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.step(-1) }
    Shortcut { sequence: "M"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: player.muted = !player.muted }
    Shortcut { sequence: "]"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: player.volume = player.volume + 0.05 }
    Shortcut { sequence: "["; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: player.volume = player.volume - 0.05 }
    Shortcut { sequence: "/"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.showSearch() }
    Shortcut { sequences: [StandardKey.Find]; context: Qt.ApplicationShortcut; onActivated: win.showSearch() }
    Shortcut { sequence: "L"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.listShown = !win.listShown }
    Shortcut { sequence: "C"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: prefs.showCities = !prefs.showCities }
    Shortcut { sequences: ["S", "Ctrl+,"]; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: settingsPanel.open() }
    Shortcut { sequence: "Left"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: { inertia.stop(); globe.centerLon -= 12 / globe.zoom } }
    Shortcut { sequence: "Right"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: { inertia.stop(); globe.centerLon += 12 / globe.zoom } }
    Shortcut { sequence: "Up"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: { inertia.stop(); globe.centerLat += 8 / globe.zoom } }
    Shortcut { sequence: "Down"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: { inertia.stop(); globe.centerLat -= 8 / globe.zoom } }
    Shortcut { sequences: ["+", "="]; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: globe.zoom *= 1.4 }
    Shortcut { sequence: "-"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: globe.zoom /= 1.4 }
    Shortcut { sequence: "0"; enabled: !win.typing; context: Qt.ApplicationShortcut; onActivated: win.flyTo(globe.centerLat, globe.centerLon, 1) }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.typing || searchField.text !== "") { searchField.text = ""; globe.forceActiveFocus() }
        }
    }

    ParallelAnimation {
        id: flight
        NumberAnimation { id: latAnimation; target: globe; property: "centerLat"; duration: 900; easing.type: Easing.InOutCubic }
        NumberAnimation { id: lonAnimation; target: globe; property: "centerLon"; duration: 900; easing.type: Easing.InOutCubic }
        NumberAnimation { id: zoomAnimation; target: globe; property: "zoom"; duration: 900; easing.type: Easing.InOutCubic }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // A fixed, faint star field behind the globe.
        Canvas {
            anchors.fill: parent
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                var seed = 7
                function rnd() { seed = (seed * 16807) % 2147483647; return seed / 2147483647 }
                for (var i = 0; i < 260; i++) {
                    var x = rnd() * width, y = rnd() * height, m = Math.pow(rnd(), 3)
                    ctx.fillStyle = Qt.rgba(0.85, 0.88, 1, 0.15 + m * 0.6)
                    var s = 0.6 + m * 1.4
                    ctx.fillRect(x, y, s, s)
                }
            }
        }

        // The globe sits in the space left of the side panel.
        Item {
            id: stage
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: panel.left

            EarthGlobe {
                id: globe
                anchors.fill: parent
                store: stations
                accent: win.pointColor
                favoriteColor: prefs.favoriteColor
                pointScale: prefs.pointScale
                selectedIndex: win.currentIndex
                showCities: prefs.showCities
                labelAvoid: [
                    Qt.rect(titleBlock.x, titleBlock.y, titleBlock.width, titleBlock.height),
                    Qt.rect(topRow.x, topRow.y, topRow.width, topRow.height),
                    Qt.rect(zoomColumn.x, zoomColumn.y, zoomColumn.width, zoomColumn.height),
                    Qt.rect(attribution.x, attribution.y, attribution.width, attribution.height),
                    nowPlaying.visible ? Qt.rect(nowPlaying.x, nowPlaying.y, nowPlaying.width, nowPlaying.height) : Qt.rect(0, 0, 0, 0)
                ]
                focus: true

                // Drag to turn the globe, with a little momentum on release.
                property point lastDrag
                DragHandler {
                    id: drag
                    target: null
                    onActiveChanged: {
                        if (active) {
                            flight.stop()
                            inertia.stop()
                            globe.lastDrag = Qt.point(0, 0)
                        } else {
                            inertia.vx = centroid.velocity.x
                            inertia.vy = centroid.velocity.y
                            inertia.start()
                        }
                    }
                    onTranslationChanged: {
                        var dx = translation.x - globe.lastDrag.x, dy = translation.y - globe.lastDrag.y
                        globe.lastDrag = translation
                        globe.turn(dx, dy)
                    }
                }

                function turn(dx, dy) {
                    var degrees = 180 / Math.PI / globe.radius
                    globe.centerLon -= dx * degrees
                    globe.centerLat += dy * degrees
                }

                // Zoom toward a point: the spot under it stays under it.
                function zoomAt(zoom, x, y) {
                    var before = globe.latLonAt(x, y)
                    globe.zoom = zoom
                    if (!before.hit)
                        return
                    // Shifting the centre by the drift is only exact near the
                    // centre, so repeat until it settles.
                    for (var i = 0; i < 4; i++) {
                        var after = globe.latLonAt(x, y)
                        if (!after.hit)
                            return
                        var dLat = before.lat - after.lat
                        var dLon = ((before.lon - after.lon) % 360 + 540) % 360 - 180
                        if (Math.abs(dLat) < 1e-4 && Math.abs(dLon) < 1e-4)
                            return
                        globe.centerLat += dLat
                        globe.centerLon += dLon
                    }
                }

                // Mouse wheel and two-finger scroll.
                WheelHandler {
                    target: null
                    onWheel: function(event) {
                        flight.stop()
                        inertia.stop()
                        globe.zoomAt(globe.zoom * Math.pow(1.0018, event.angleDelta.y), event.x, event.y)
                    }
                }

                // Pinch on the touchpad (or a touch screen).
                PinchHandler {
                    id: pinch
                    target: null
                    property real startZoom: 1
                    property real lastScale: 1
                    onActiveChanged: {
                        if (active) {
                            flight.stop()
                            inertia.stop()
                            startZoom = globe.zoom
                        }
                    }
                    onActiveScaleChanged: globe.zoomAt(startZoom * activeScale, centroid.position.x, centroid.position.y)
                }

                HoverHandler {
                    id: hover
                    onPointChanged: win.hoveredIndex = drag.active ? -1 : globe.stationAt(point.position.x, point.position.y, 10)
                    onHoveredChanged: if (!hovered) win.hoveredIndex = -1
                    cursorShape: win.hoveredIndex >= 0 ? Qt.PointingHandCursor : (drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
                }

                TapHandler {
                    onTapped: function(eventPoint) {
                        var index = globe.stationAt(eventPoint.position.x, eventPoint.position.y, 14)
                        if (index >= 0) {
                            searchField.text = ""
                            tabs.currentIndex = 0
                            win.selectStation(index, false)
                        }
                    }
                    onDoubleTapped: function(eventPoint) {
                        var spot = globe.latLonAt(eventPoint.position.x, eventPoint.position.y)
                        if (spot.hit)
                            win.flyTo(spot.lat, spot.lon, globe.zoom * 2)
                    }
                }
            }

            Timer {
                id: inertia
                property real vx: 0
                property real vy: 0
                interval: 16
                repeat: true
                onTriggered: {
                    vx *= 0.9
                    vy *= 0.9
                    globe.turn(vx * 0.016, vy * 0.016)
                    if (Math.abs(vx) < 4 && Math.abs(vy) < 4)
                        stop()
                }
            }

            // The selected station: a pulsing ring in the accent.
            Item {
                id: marker
                property point at: { globe.viewRevision; return globe.screenPos(win.currentIndex) }
                visible: win.currentIndex >= 0 && at.x >= 0
                x: at.x
                y: at.y
                Rectangle {
                    anchors.centerIn: parent
                    width: 14; height: 14; radius: 7
                    color: "transparent"
                    border.color: win.pointColor
                    border.width: 2
                }
                Rectangle {
                    id: pulse
                    anchors.centerIn: parent
                    width: 14; height: 14; radius: width / 2
                    color: "transparent"
                    border.color: win.pointColor
                    border.width: 1.5
                    SequentialAnimation on width {
                        running: player.playing && marker.visible
                        loops: Animation.Infinite
                        NumberAnimation { from: 14; to: 46; duration: 1600; easing.type: Easing.OutCubic }
                    }
                    opacity: player.playing ? 1 - (width - 14) / 32 : 0
                }
            }

            // Name of the station under the pointer.
            Rectangle {
                id: hoverTip
                property point at: { globe.viewRevision; return globe.screenPos(win.hoveredIndex) }
                property var info: win.hoveredIndex >= 0 ? stations.station(win.hoveredIndex) : null
                visible: info !== null && at.x >= 0 && !drag.active
                x: Math.min(stage.width - width - 8, at.x + 14)
                y: Math.max(8, at.y - height - 10)
                width: tipColumn.implicitWidth + 20
                height: tipColumn.implicitHeight + 12
                radius: Math.min(6, theme.radius)
                color: "#e6101218"
                border.color: Qt.rgba(1, 1, 1, 0.08)
                Column {
                    id: tipColumn
                    anchors.centerIn: parent
                    spacing: 1
                    // A country's shared point names the country and how
                    // many stations it holds; any other, the station.
                    Label {
                        text: !hoverTip.info ? "" : (hoverTip.info.spotCount > 1 ? hoverTip.info.country : hoverTip.info.name)
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Label {
                        text: {
                            translator.language
                            if (!hoverTip.info) return ""
                            return hoverTip.info.spotCount > 1 ? qsTr("%Ln stations", "", hoverTip.info.spotCount) : hoverTip.info.country
                        }
                        font.pixelSize: 11
                        opacity: 0.6
                        visible: text !== ""
                    }
                }
            }

            // A soft shade under the title, so it reads over bright land.
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 120
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#d905060a" }
                    GradientStop { position: 1.0; color: "#0005060a" }
                }
            }

            // Title and the size of the directory, or how the download goes.
            Column {
                id: titleBlock
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 22
                spacing: 4
                Label {
                    text: "Skywave"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }
                Label {
                    text: {
                        translator.language
                        if (stations.error !== "")
                            return stations.error
                        if (stations.loading && stations.count === 0)
                            return qsTr("Downloading every station in the world… %1%").arg(Math.round(stations.progress * 100))
                        if (stations.loading)
                            return qsTr("Updating the station list…")
                        return qsTr("%Ln stations", "", stations.count)
                    }
                    color: stations.error !== "" ? "#ff8a80" : Material.foreground
                    opacity: stations.error !== "" ? 1 : 0.6
                    font.pixelSize: 13
                }
                ProgressBar {
                    visible: stations.loading && stations.count === 0
                    width: 220
                    value: stations.progress
                }
                Button {
                    visible: stations.error !== ""
                    text: qsTr("Try again")
                    onClicked: stations.refresh()
                }
            }

            Row {
                id: topRow
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.rightMargin: 14
                spacing: 10
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("? for shortcuts")
                    font.pixelSize: 12
                    opacity: 0.35
                }
                GlyphButton {
                    glyph: "gear"
                    tip: qsTr("Settings (S)")
                    onClicked: settingsPanel.open()
                }
                GlyphButton {
                    glyph: "pin"
                    glyphColor: prefs.showCities ? theme.accent : Material.foreground
                    tip: prefs.showCities ? qsTr("Hide city names (C)") : qsTr("Show city names (C)")
                    onClicked: prefs.showCities = !prefs.showCities
                }
                GlyphButton {
                    glyph: "list"
                    glyphColor: win.listShown ? theme.accent : Material.foreground
                    tip: win.listShown ? qsTr("Hide the station list (L)") : qsTr("Show the station list (L)")
                    onClicked: win.listShown = !win.listShown
                }
            }

            // What's on.
            Pane {
                id: nowPlaying
                visible: win.current !== null
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 18
                width: Math.min(560, stage.width - 36)
                padding: 14
                background: Rectangle {
                    color: "#e6111319"
                    radius: theme.radius
                    border.color: Qt.rgba(1, 1, 1, 0.07)
                }

                RowLayout {
                    anchors.fill: parent
                    spacing: 14

                    Rectangle {
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 52
                        radius: Math.min(10, theme.radius + 2)
                        color: Qt.rgba(1, 1, 1, 0.06)
                        clip: true
                        Text {
                            anchors.centerIn: parent
                            visible: logo.status !== Image.Ready
                            text: win.current ? win.current.name.trim().charAt(0).toUpperCase() : ""
                            color: theme.accent
                            font.pixelSize: 22
                            font.bold: true
                        }
                        Image {
                            id: logo
                            anchors.fill: parent
                            anchors.margins: 4
                            source: win.current && win.current.favicon ? win.current.favicon : ""
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            sourceSize.width: 96
                            sourceSize.height: 96
                            visible: status === Image.Ready
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: win.current ? win.current.name : ""
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: {
                                translator.language
                                if (player.error !== "") return player.error
                                if (player.buffering) return qsTr("Connecting…")
                                if (!player.playing) return qsTr("Stopped")
                                return player.nowPlaying !== "" ? player.nowPlaying : qsTr("Live")
                            }
                            color: player.error !== "" ? "#ff8a80" : (player.playing && !player.buffering ? theme.accent : Material.foreground)
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: {
                                if (!win.current) return ""
                                var parts = []
                                if (win.current.country) parts.push(win.current.country)
                                if (win.current.placed && !win.current.exact) parts.push(qsTr("location approximate"))
                                if (win.current.codec) parts.push(win.current.codec + (win.current.bitrate > 0 ? " " + qsTr("%1 kbps").arg(win.current.bitrate) : ""))
                                return parts.join(" · ")
                            }
                            font.pixelSize: 11
                            opacity: 0.5
                            elide: Text.ElideRight
                        }
                    }

                    GlyphButton {
                        glyph: win.current && win.current.favorite ? "star" : "starOutline"
                        glyphColor: win.current && win.current.favorite ? theme.accent : Material.foreground
                        tip: win.current && win.current.favorite ? qsTr("Remove from favorites (F)") : qsTr("Add to favorites (F)")
                        onClicked: stations.toggleFavorite(win.currentIndex)
                    }

                    RoundButton {
                        id: playButton
                        implicitWidth: 48
                        implicitHeight: 48
                        focusPolicy: Qt.NoFocus
                        background: Rectangle {
                            radius: width / 2
                            color: playButton.pressed ? Qt.darker(theme.accent, 1.2) : (playButton.hovered ? Qt.lighter(theme.accent, 1.1) : theme.accent)
                        }
                        onClicked: player.toggle()
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: player.playing ? qsTr("Stop (Space)") : qsTr("Play (Space)")
                        contentItem: Item {
                            GlyphButton {
                                anchors.centerIn: parent
                                enabled: false
                                glyph: player.playing ? "pause" : "play"
                                glyphColor: theme.accentForeground
                                background: null
                            }
                        }
                    }

                    GlyphButton {
                        glyph: player.muted || player.volume === 0 ? "muted" : "speaker"
                        tip: player.muted ? qsTr("Unmute (M)") : qsTr("Mute (M)")
                        onClicked: player.muted = !player.muted
                    }
                    Slider {
                        Layout.preferredWidth: 110
                        from: 0
                        to: 1
                        value: player.volume
                        focusPolicy: Qt.NoFocus
                        onMoved: player.volume = value
                    }
                }
            }

            // The imagery's license asks for this to be on screen.
            Label {
                id: attribution
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 12
                anchors.bottomMargin: 6
                text: "Sentinel-2 cloudless 2025 by EOX (s2maps.eu) · Contains modified Copernicus Sentinel data 2025"
                font.pixelSize: 10
                opacity: 0.4
                // Wraps rather than cut off when the player leaves little room.
                wrapMode: Text.WordWrap
                width: Math.min(implicitWidth, stage.width - (nowPlaying.visible ? nowPlaying.width + 40 : 24))
                horizontalAlignment: Text.AlignRight
            }

            // Zoom and spin, bottom right of the globe.
            Column {
                id: zoomColumn
                anchors.right: parent.right
                anchors.bottom: attribution.top
                anchors.rightMargin: 18
                anchors.bottomMargin: 10
                spacing: 6
                GlyphButton {
                    implicitWidth: 44
                    implicitHeight: 44
                    topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                    glyph: "dice"
                    tip: qsTr("Random station (R)")
                    background: Rectangle { radius: width / 2; color: "#e6111319"; border.color: Qt.rgba(1, 1, 1, 0.07) }
                    onClicked: win.spin()
                }
                RoundButton {
                    text: "+"
                    implicitWidth: 44
                    implicitHeight: 44
                    topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                    background: Rectangle { radius: width / 2; color: "#e6111319"; border.color: Qt.rgba(1, 1, 1, 0.07) }
                    font.pixelSize: 18
                    focusPolicy: Qt.NoFocus
                    onClicked: globe.zoom *= 1.4
                }
                RoundButton {
                    text: "−"
                    implicitWidth: 44
                    implicitHeight: 44
                    topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                    background: Rectangle { radius: width / 2; color: "#e6111319"; border.color: Qt.rgba(1, 1, 1, 0.07) }
                    font.pixelSize: 18
                    focusPolicy: Qt.NoFocus
                    onClicked: globe.zoom /= 1.4
                }
            }
        }

        // Search and the station list.
        Pane {
            id: panel
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(320, Math.min(400, win.width * 0.3))
            // Slides off the edge when hidden; the globe follows its edge.
            x: win.mirrored ? (win.listShown ? 0 : -width) : (win.listShown ? parent.width - width : parent.width)
            visible: win.mirrored ? x + width > 0 : x < parent.width
            Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            padding: 0
            Material.background: "#0d0f15"

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: Qt.rgba(1, 1, 1, 0.06)
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search stations, countries, genres")
                    onTextChanged: searchTimer.restart()
                    Keys.onDownPressed: { stationList.forceActiveFocus(); stationList.currentIndex = 0 }
                    Keys.onReturnPressed: if (win.searchList.length > 0) win.selectStation(win.searchList[0].index, true)
                }

                Timer {
                    id: searchTimer
                    interval: 160
                    onTriggered: win.searchList = searchField.text.trim().length > 0 ? stations.search(searchField.text, 200) : []
                }

                TabBar {
                    id: tabs
                    Layout.fillWidth: true
                    visible: !win.searching
                    TabButton { text: qsTr("Nearby") }
                    TabButton { text: qsTr("Favorites") }
                }

                Label {
                    Layout.fillWidth: true
                    visible: win.searching
                    text: qsTr("%Ln results", "", win.searchList.length)
                    font.pixelSize: 12
                    opacity: 0.5
                }

                ListView {
                    id: stationList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: win.shownList
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    keyNavigationEnabled: true
                    delegate: StationRow {
                        onAir: modelData.index === win.currentIndex
                        current: ListView.isCurrentItem && stationList.activeFocus
                        onClicked: {
                            stationList.currentIndex = index
                            win.selectStation(modelData.index, true)
                        }
                    }
                    Keys.onReturnPressed: if (currentIndex >= 0) win.selectStation(win.shownList[currentIndex].index, true)

                    Label {
                        anchors.centerIn: parent
                        width: parent.width - 40
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        visible: stationList.count === 0
                        opacity: 0.45
                        text: {
                            translator.language
                            if (win.searching) return qsTr("No stations match.")
                            if (tabs.currentIndex === 1) return qsTr("Stations you star show up here.")
                            return qsTr("Click a light on the globe, or press R for a random station.")
                        }
                    }
                }
            }
        }

        // Every shortcut, on ?.
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc05060a"
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Pane {
                anchors.centerIn: parent
                padding: 24
                background: Rectangle {
                    color: "#13151c"
                    radius: theme.radius
                    border.color: Qt.rgba(1, 1, 1, 0.07)
                }

                ColumnLayout {
                    spacing: 14
                    Label {
                        text: qsTr("Keyboard shortcuts")
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                    GridLayout {
                        columns: 2
                        columnSpacing: 28
                        rowSpacing: 8
                        Repeater {
                            model: [
                                ["Space", qsTr("Play or stop")],
                                ["R", qsTr("Random station")],
                                ["N / P", qsTr("Next or previous station in the list")],
                                ["F", qsTr("Add or remove favorite")],
                                ["/", qsTr("Search")],
                                ["L", qsTr("Show or hide the station list")],
                                ["C", qsTr("Show or hide city names")],
                                ["S", qsTr("Settings")],
                                ["← → ↑ ↓", qsTr("Turn the globe")],
                                ["+ / −", qsTr("Zoom in or out")],
                                ["0", qsTr("Show the whole globe")],
                                ["[ / ]", qsTr("Volume down or up")],
                                ["M", qsTr("Mute")],
                                ["Esc", qsTr("Clear the search")],
                                ["?", qsTr("Show or hide this")],
                                ["Q", qsTr("Quit")]
                            ]
                            delegate: Item {
                                required property var modelData
                                Layout.columnSpan: 2
                                implicitWidth: keyRow.implicitWidth
                                implicitHeight: keyRow.implicitHeight
                                RowLayout {
                                    id: keyRow
                                    spacing: 28
                                    Label {
                                        Layout.preferredWidth: 90
                                        text: modelData[0]
                                        color: theme.accent
                                        font.family: "monospace"
                                        font.pixelSize: 13
                                    }
                                    Label {
                                        text: modelData[1]
                                        font.pixelSize: 13
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        text: qsTr("Drag to turn the globe, scroll to zoom, double-click to zoom in there.")
                        font.pixelSize: 12
                        opacity: 0.55
                    }
                    Label {
                        text: qsTr("Stations: Radio Browser (radio-browser.info). Earth: Sentinel-2 cloudless by EOX. Cities: GeoNames.")
                        font.pixelSize: 11
                        opacity: 0.4
                    }
                }
            }
        }
    }
}
