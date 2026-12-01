import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The app's settings: language, how stations look on the globe, and what's
// shown. Everything is stored in `prefs` (QtCore Settings) by Main.qml.
Popup {
    id: popup
    required property var prefs

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent ? parent.width - 40 : 460)
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Material.roundedScale: theme.radius

    background: Rectangle {
        color: "#13151c"
        radius: theme.radius
        border.color: Qt.rgba(1, 1, 1, 0.07)
    }

    // Empty means the theme's accent.
    readonly property var swatches: ["", "#FFD60A", "#FF9F0A", "#FF453A", "#FF375F", "#BF5AF2",
                                     "#5E5CE6", "#0A84FF", "#64D2FF", "#30D158", "#FFFFFF"]

    component SectionLabel: Label {
        font.pixelSize: 12
        font.weight: Font.DemiBold
        opacity: 0.55
        Layout.topMargin: 6
    }

    // A row of colour dots; the first is the theme accent.
    component ColorPicker: Flow {
        id: picker
        property string value: ""
        property bool accentFirst: true
        signal picked(string color)
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: popup.swatches
            delegate: Rectangle {
                required property string modelData
                readonly property bool isAccent: modelData === ""
                readonly property bool chosen: picker.value === modelData
                visible: picker.accentFirst || !isAccent
                width: 30
                height: 30
                radius: 15
                color: isAccent ? theme.accent : modelData
                border.width: chosen ? 3 : 1
                border.color: chosen ? "white" : Qt.rgba(1, 1, 1, 0.18)
                // The theme swatch says so, so it's clear it follows the theme.
                Label {
                    anchors.centerIn: parent
                    visible: parent.isAccent
                    text: "A"
                    font.pixelSize: 12
                    font.bold: true
                    color: theme.accentForeground
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: picker.picked(parent.modelData)
                }
                ToolTip.visible: isAccent && hoverHandler.hovered
                ToolTip.text: qsTr("Theme accent")
                HoverHandler { id: hoverHandler }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 10
        // Popups sit outside the window's mirrored root, so mirror here too
        // for right-to-left languages.
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            text: qsTr("Settings")
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        SectionLabel { text: qsTr("Language") }
        ComboBox {
            id: languageBox
            Layout.fillWidth: true
            // The model is the codes, which never change, so switching the
            // language (and so retranslating) keeps the selection.
            model: ["", "en", "de", "fr", "es", "it", "pt", "nl", "sv", "pl", "uk", "ru", "tr", "ar",
                    "zh-CN", "ja", "ko"]
            // Language names stay in their own language, as everywhere.
            readonly property var names: ({
                "en": "English", "de": "Deutsch", "fr": "Français", "es": "Español", "it": "Italiano",
                "pt": "Português", "nl": "Nederlands", "sv": "Svenska", "pl": "Polski", "uk": "Українська",
                "ru": "Русский", "tr": "Türkçe", "ar": "العربية", "zh-CN": "简体中文", "ja": "日本語",
                "ko": "한국어"
            })
            function nameOf(code) {
                translator.language
                return code === "" ? qsTr("Same as Omarchy") : names[code]
            }
            currentIndex: Math.max(0, model.indexOf(popup.prefs.language))
            displayText: nameOf(model[currentIndex])
            delegate: ItemDelegate {
                required property string modelData
                required property int index
                width: languageBox.width
                text: languageBox.nameOf(modelData)
                highlighted: languageBox.highlightedIndex === index
            }
            onActivated: function(index) { popup.prefs.language = model[index] }
        }

        SectionLabel { text: qsTr("Station points") }
        ColorPicker {
            value: popup.prefs.stationColor
            onPicked: function(color) { popup.prefs.stationColor = color }
        }

        SectionLabel { text: qsTr("Favorite points") }
        ColorPicker {
            accentFirst: false
            value: popup.prefs.favoriteColor
            onPicked: function(color) { popup.prefs.favoriteColor = color }
        }

        SectionLabel { text: qsTr("Point size") }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Slider {
                Layout.fillWidth: true
                from: 0.5
                to: 2.5
                stepSize: 0.1
                value: popup.prefs.pointScale
                onMoved: popup.prefs.pointScale = value
            }
            Label {
                Layout.preferredWidth: 44
                text: Math.round(popup.prefs.pointScale * 100) + "%"
                horizontalAlignment: Text.AlignRight
                opacity: 0.7
            }
        }

        SectionLabel { text: qsTr("Show") }
        Switch {
            text: qsTr("City names (C)")
            checked: popup.prefs.showCities
            onToggled: popup.prefs.showCities = checked
        }
        Switch {
            text: qsTr("Station list (L)")
            checked: popup.prefs.listShown
            onToggled: popup.prefs.listShown = checked
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 8
            Button {
                text: qsTr("Reset to defaults")
                flat: true
                onClicked: {
                    popup.prefs.language = ""
                    popup.prefs.stationColor = ""
                    popup.prefs.favoriteColor = "#FFFFFF"
                    popup.prefs.pointScale = 1.0
                    popup.prefs.showCities = true
                    popup.prefs.listShown = true
                }
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Done")
                highlighted: true
                onClicked: popup.close()
            }
        }
    }
}
