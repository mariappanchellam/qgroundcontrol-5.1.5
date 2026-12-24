/****************************************************************************
 *
 * DhakshaGroundControl: gimbal camera controls on the Fly View.
 *
 * Laid out like the camera makers' own apps, for a 5.5 inch screen: round
 * icon buttons split around the video instead of one panel.
 *   left:        AI objects, zoom in / out, record and photo, with the gimbal
 *                joystick to their right (drag the knob; the further from the
 *                centre, the faster the gimbal turns, up to the speed set
 *                under settings)
 *   right:       centre, full down, maximum zoom in, minimum zoom out, photos
 *                (saved frames, saving the current one, recording the video
 *                on this unit), day + night side
 *                by side (cameras with a night stream) and settings
 *                AI objects button at the top of the left column while AI
 *                follow is on; it opens the list of object categories
 * The joystick can be hidden under settings; the gimbal is then turned by
 * dragging on the video (FlyViewVideo.qml).
 *   top centre:  connection, day / night camera (when there is a night camera),
 *                laser rangefinder (Skydroid C14) with the distance under it
 * A small label under the top row shows recording time and other
 * confirmations. Works with any DhakshaGimbalCamera; the vendor protocol
 * lives in the C++ camera classes.
 *
 ****************************************************************************/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

Item {
    id:         root
    visible:    _camera && _camera.controlSupported

    // Space taken by other Fly View widgets, set by the parent layer
    property real leftInset:        0   ///< right edge of the tool strip
    property real topInset:         0
    property real rightTopInset:    0   ///< bottom of the instrument panel at the top right

    property var    _camera:        DhakshaCameraManager.camera
    // The controls grow and shrink with the screen so the left column always fits between the tool strip
    // and the small map / video box: 1.0 on a screen 30 text lines high, limited so they stay usable
    readonly property real _fit:    Math.max(0.65, Math.min(1.5, height / (ScreenTools.defaultFontPixelHeight * 30)))
    property real   _margin:        ScreenTools.defaultFontPixelHeight / 2 * _fit
    property real   _buttonSize:    ScreenTools.defaultFontPixelHeight * 3.2 * _fit
    property real   _smallButton:   ScreenTools.defaultFontPixelHeight * 2.6 * _fit
    property real   _joystickSize:  ScreenTools.defaultFontPixelHeight * 5.5 * _fit
    property int    _recordSeconds: 0

    readonly property string _iconPath: "/res/DhakshaCamera/"
    readonly property color  _orange:   "#F26522"
    readonly property color  _red:      "#D0B71C1C"

    // ------------------------------------------------------------------ Building blocks

    // Round icon button; holdAction runs while pressed, releaseAction when let go
    component IconButton: Rectangle {
        id:             button
        width:          _buttonSize
        height:         width
        radius:         width / 2
        color:          active ? activeColor : (touch.down ? "#C0404040" : "#A0202020")
        border.color:   "#60FFFFFF"
        border.width:   1

        property string icon
        property bool   active:         false
        property color  activeColor:    _orange
        property var    clickAction:    null
        property var    holdAction:     null
        property var    releaseAction:  null

        QGCColoredImage {
            anchors.centerIn:   parent
            width:              parent.width * 0.62
            height:             width
            source:             _iconPath + button.icon + ".svg"
            sourceSize.height:  height
            fillMode:           Image.PreserveAspectFit
            color:              "white"
        }

        // Touch handling as in QGC's own on-screen joysticks: on Android a MouseArea here lost the
        // touch after a few milliseconds, so held buttons stopped at once
        MultiPointTouchArea {
            id:                 touch
            anchors.fill:       parent
            maximumTouchPoints: 1

            property bool down: false

            onPressed: {
                down = true
                if (button.holdAction) button.holdAction()
            }
            onReleased: {
                down = false
                if (button.releaseAction) button.releaseAction()
                var point = touchPoints[0]
                if (button.clickAction && point && point.x >= 0 && point.y >= 0 && point.x <= width && point.y <= height) {
                    button.clickAction()
                }
            }
            onCanceled: {
                down = false
                if (button.releaseAction) button.releaseAction()
            }
        }
    }

    function notify(text) {
        toastText.text = text
        toast.opacity = 1
        toastTimer.restart()
    }

    // ------------------------------------------------------------------ Status label timers

    Timer {
        id:             toastTimer
        interval:       2000
        onTriggered:    toast.opacity = 0
    }

    Timer {
        interval:       1000
        repeat:         true
        running:        _camera && _camera.recording
        onTriggered:    _recordSeconds++
    }

    Connections {
        target: _camera
        function onRecordingChanged() {
            _recordSeconds = 0
            notify(_camera.recording ? qsTr("Recording") : qsTr("Recording saved"))
        }
        function onNotice(text) {
            notify(text)
        }
    }

    // ------------------------------------------------------------------ Top centre

    Column {
        anchors.top:                parent.top
        anchors.topMargin:          topInset + _margin
        anchors.horizontalCenter:   parent.horizontalCenter
        spacing:                    _margin / 2

        Row {
            anchors.horizontalCenter:   parent.horizontalCenter
            spacing:                    _margin

            // Connection: green when the camera answers
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width:                  ScreenTools.defaultFontPixelHeight * 0.7
                height:                 width
                radius:                 width / 2
                color:                  _camera && _camera.connected ? "lime" : "red"
            }
            IconButton {
                width:          _smallButton
                visible:        DhakshaCameraManager.nightRtspUrl !== ""
                icon:           DhakshaCameraManager.nightView ? "day" : "night"
                active:         DhakshaCameraManager.nightView
                clickAction:    function() {
                    DhakshaCameraManager.toggleNightView()
                    notify(DhakshaCameraManager.nightView ? qsTr("Night camera") : qsTr("Day camera"))
                }
            }
            // Laser rangefinder (Skydroid C14): on = continuous ranging, the distance shows below
            IconButton {
                width:          _smallButton
                visible:        _camera && _camera.rangefinderSupported
                icon:           "laser"
                active:         _camera && _camera.rangingActive
                activeColor:    _red
                clickAction:    function() {
                    _camera.toggleRanging()
                    notify(_camera.rangingActive ? qsTr("Laser on") : qsTr("Laser off"))
                }
            }
        }

        // Recording time stays; other confirmations fade after 2 s
        Row {
            anchors.horizontalCenter:   parent.horizontalCenter
            spacing:                    _margin

            Rectangle {
                visible:        _camera && _camera.recording
                width:          recordText.width + height
                height:         recordText.height + _margin
                radius:         height / 2
                color:          _red

                QGCLabel {
                    id:                 recordText
                    anchors.centerIn:   parent
                    color:              "white"
                    font.bold:          true
                    text:               "● REC " + Math.floor(_recordSeconds / 60) + ":" + ("0" + (_recordSeconds % 60)).slice(-2)
                }
            }
            Rectangle {
                visible:        _camera && _camera.rangingActive && _camera.distanceText !== ""
                width:          rangeText.width + height
                height:         rangeText.height + _margin
                radius:         height / 2
                color:          "#C0202020"
                border.color:   _red

                QGCLabel {
                    id:                 rangeText
                    anchors.centerIn:   parent
                    color:              "white"
                    font.bold:          true
                    text:               _camera ? qsTr("Laser %1").arg(_camera.distanceText) : ""
                    width:              Math.min(implicitWidth, ScreenTools.defaultFontPixelWidth * 60)
                    wrapMode:           Text.WordWrap
                }
            }
            Rectangle {
                visible:        _camera && (_camera.sdCardStatus === "none" || _camera.sdCardStatus === "full")
                width:          sdText.width + height
                height:         sdText.height + _margin
                radius:         height / 2
                color:          "#C0B26A00"

                QGCLabel {
                    id:                 sdText
                    anchors.centerIn:   parent
                    color:              "white"
                    text:               _camera && _camera.sdCardStatus === "full" ? qsTr("SD card full") : qsTr("No SD card")
                }
            }
            Rectangle {
                id:             toast
                opacity:        0
                visible:        opacity > 0
                width:          toastText.width + height
                height:         toastText.height + _margin
                radius:         height / 2
                color:          "#C0202020"

                Behavior on opacity { NumberAnimation { duration: 250 } }

                QGCLabel {
                    id:                 toastText
                    anchors.centerIn:   parent
                    color:              "white"
                }
            }
        }
    }

    // ------------------------------------------------------------------ Left: zoom, record and photo, joystick to their right

    Column {
        id:                     captureButtons
        anchors.left:           parent.left
        anchors.leftMargin:     leftInset + _margin
        anchors.verticalCenter: joystick.verticalCenter
        spacing:                _margin

        // Shown while AI follow is on: opens the list of object categories to look for
        IconButton {
            icon:           "objects"
            visible:        DhakshaCameraManager.aiFollowEnabled && DhakshaCameraManager.detectionSupported
            active:         objectChooser.visible
            clickAction:    function() { objectChooser.visible = true }
        }
        // Zoom runs while the button is held; the camera stops at its own zoom limits
        IconButton {
            icon:           "zoom_in"
            holdAction:     function() { _camera.cancelZoomTravel(); _camera.zoomIn() }
            releaseAction:  function() { _camera.zoomStop() }
        }
        IconButton {
            icon:           "zoom_out"
            holdAction:     function() { _camera.cancelZoomTravel(); _camera.zoomOut() }
            releaseAction:  function() { _camera.zoomStop() }
        }
        IconButton {
            icon:           "record"
            active:         _camera && _camera.recording
            activeColor:    _red
            clickAction:    function() { _camera.toggleRecording() }
        }
        IconButton {
            icon:           "photo"
            clickAction:    function() { _camera.takePhoto() }
        }
    }

    Item {
        id:                     joystick
        width:                  _joystickSize
        height:                 width
        anchors.left:           captureButtons.right
        anchors.leftMargin:     _margin
        anchors.verticalCenter: parent.verticalCenter
        z:                      1
        visible:                DhakshaCameraManager.gimbalControlsShown

        property real   _range:     (width - knob.width) / 2
        property real   _dx:        0
        property real   _dy:        0
        property int    _yawSent:   0
        property int    _pitchSent: 0

        // Dead zone in the middle, then speed grows with the square of the distance for fine aiming
        function speed(fraction) {
            var magnitude = Math.max(0, (Math.abs(fraction) - 0.12) / 0.88)
            return Math.round((fraction < 0 ? -1 : 1) * magnitude * magnitude * 100)
        }

        // Full deflection = the gimbal speed set under settings (10..60 deg/s); 60 is the cameras' full speed
        function sendSpeed() {
            var limit = DhakshaCameraManager.gimbalMaxSpeed / 60
            var yaw   = Math.round(speed(_dx / _range) * limit)
            var pitch = Math.round(speed(-_dy / _range) * limit)
            if (yaw !== _yawSent || pitch !== _pitchSent) {
                _yawSent   = yaw
                _pitchSent = pitch
                _camera.gimbalSpeed(yaw, pitch)
            }
        }

        Rectangle {
            anchors.fill:   parent
            radius:         width / 2
            color:          "#40000000"
            border.color:   "white"
            border.width:   2
        }

        Rectangle {
            id:         knob
            width:      joystick.width * 0.18
            height:     width
            radius:     width / 2
            color:      _orange
            x:          (joystick.width - width) / 2 + joystick._dx
            y:          (joystick.height - height) / 2 + joystick._dy

            Behavior on x { enabled: !joystickArea.active; NumberAnimation { duration: 120 } }
            Behavior on y { enabled: !joystickArea.active; NumberAnimation { duration: 120 } }
        }

        // Touch handling as in QGC's own on-screen joysticks (JoystickThumbPad): a MouseArea lost the
        // touch on Android after about 80 ms, which stopped the gimbal right after every start
        MultiPointTouchArea {
            id:                 joystickArea
            anchors.fill:       parent
            minimumTouchPoints: 1
            maximumTouchPoints: 1
            touchPoints:        [ TouchPoint { id: thumb } ]

            property bool active: false

            function move(touchX, touchY) {
                var dx = touchX - width / 2
                var dy = touchY - height / 2
                var distance = Math.sqrt(dx * dx + dy * dy)
                if (distance > joystick._range) {
                    dx *= joystick._range / distance
                    dy *= joystick._range / distance
                }
                joystick._dx = dx
                joystick._dy = dy
                joystick.sendSpeed()
            }

            function release() {
                active = false
                joystick._dx = 0
                joystick._dy = 0
                joystick._yawSent = 0
                joystick._pitchSent = 0
                _camera.gimbalStop()
            }

            onPressed: {
                // The operator takes the gimbal by hand
                DhakshaCameraManager.stopAiFollow()
                active = true
                move(thumb.x, thumb.y)
            }
            onUpdated:  if (active) move(thumb.x, thumb.y)
            onReleased: release()
            onCanceled: release()
        }
    }

    // ------------------------------------------------------------------ Right: gimbal and zoom limits, at the top

    // Lights the button of a one-press command for a moment, so the operator sees it was taken
    property string _pressedCommand: ""

    Timer {
        id:             pressedTimer
        interval:       1500
        onTriggered:    _pressedCommand = ""
    }

    function showPressed(command) {
        _pressedCommand = command
        pressedTimer.restart()
    }

    Grid {
        anchors.right:          parent.right
        anchors.rightMargin:    _margin
        anchors.top:            parent.top
        anchors.topMargin:      (rightTopInset > 0 ? rightTopInset : topInset) + _margin / 2
        columns:                2
        spacing:                _margin

        IconButton {
            icon:           "center"
            active:         _pressedCommand === icon
            clickAction:    function() {
                DhakshaCameraManager.stopAiFollow()
                _camera.gimbalCenter()
                showPressed(icon)
                notify(qsTr("Gimbal centre"))
            }
        }
        IconButton {
            icon:           "zoom_max"
            active:         _pressedCommand === icon
            clickAction:    function() { _camera.zoomToMax(); showPressed(icon); notify(qsTr("Maximum zoom in")) }
        }
        IconButton {
            icon:           "down"
            active:         _pressedCommand === icon
            clickAction:    function() {
                DhakshaCameraManager.stopAiFollow()
                _camera.gimbalDown()
                showPressed(icon)
                notify(qsTr("Full down"))
            }
        }
        IconButton {
            icon:           "zoom_min"
            active:         _pressedCommand === icon
            clickAction:    function() { _camera.zoomToMin(); showPressed(icon); notify(qsTr("Minimum zoom out")) }
        }
        // Saved frames, and saving the frame now on screen under a name
        IconButton {
            icon:           "gallery"
            active:         photoScreen.visible
            clickAction:    function() { photoScreen.open() }
        }
        // Day and night cameras side by side
        IconButton {
            icon:           "split"
            visible:        DhakshaCameraManager.pipAvailable
            active:         DhakshaCameraManager.splitView
            clickAction:    function() {
                DhakshaCameraManager.splitView = !DhakshaCameraManager.splitView
                notify(DhakshaCameraManager.splitView ? qsTr("Day and night side by side") : qsTr("One camera"))
            }
        }
        IconButton {
            icon:           "settings"
            active:         speedSettings.visible
            clickAction:    function() { speedSettings.open() }
        }
    }

    // ------------------------------------------------------------------ Photos: saved frames, and saving the current one

    // Opens with the frame that was on screen at that moment, ready to be saved under a name the operator
    // can change, beside the frames saved before (newest first). Touching a saved frame shows it large.
    Rectangle {
        id:             photoScreen
        anchors.fill:   parent
        visible:        false
        color:          "#90000000"
        z:              2

        property var    _frame:     null    ///< The captured frame (a grab result), kept until saved or replaced
        property string _shown:     ""      ///< Saved frame shown large; empty shows the captured frame
        readonly property real _thumb: ScreenTools.defaultFontPixelWidth * 18

        function open() {
            visible = true
            DhakshaCameraManager.refreshPhotos()
            capture()
        }

        function capture() {
            var item = DhakshaCameraManager.videoItem
            _shown = ""
            if (!item || item.width < 1 || item.height < 1) {
                _frame = null
                return
            }
            // Saved at a fixed width whatever the screen size
            var frameWidth = 1280
            item.grabToImage(function(result) {
                photoScreen._frame = result
                nameField.text = DhakshaCameraManager.defaultPhotoName()
            }, Qt.size(frameWidth, Math.round(frameWidth * item.height / item.width)))
        }

        function save() {
            if (!_frame) {
                return
            }
            var file = DhakshaCameraManager.photoFileUrl(nameField.text)
            if (_frame.saveToFile(file)) {
                var path = file.toString()
                notify(qsTr("Saved %1").arg(path.substring(path.lastIndexOf("/") + 1)))
                DhakshaCameraManager.refreshPhotos()
                nameField.text = DhakshaCameraManager.defaultPhotoName()
            } else {
                notify(qsTr("Could not save the photo"))
            }
        }

        MouseArea {
            anchors.fill:   parent
            onClicked:      photoScreen.visible = false
        }

        Rectangle {
            anchors.fill:       parent
            anchors.margins:    _margin * 2
            radius:             _margin
            color:              "#E0202020"
            border.color:       _orange

            MouseArea { anchors.fill: parent }  // keep touches on the sheet from closing it

            // Left: name and buttons at the top, clear of the small map / camera box at the bottom left of the
            // screen, then the saved frames
            Item {
                id:                 listPane
                anchors.left:       parent.left
                anchors.top:        parent.top
                anchors.bottom:     parent.bottom
                anchors.margins:    _margin
                width:              parent.width * 0.4

                Column {
                    id:             frameControls
                    anchors.left:   parent.left
                    anchors.right:  parent.right
                    anchors.top:    parent.top
                    spacing:        _margin

                    Row {
                        spacing: _margin

                        QGCLabel {
                            anchors.verticalCenter: parent.verticalCenter
                            color:                  "white"
                            text:                   qsTr("Name")
                        }
                        QGCTextField {
                            id:                     nameField
                            anchors.verticalCenter: parent.verticalCenter
                            width:                  frameControls.width - x
                            enabled:                photoScreen._shown === "" && photoScreen._frame !== null
                        }
                    }
                    Row {
                        spacing: _margin

                        QGCButton {
                            text:       qsTr("Capture")
                            onClicked:  photoScreen.capture()
                        }
                        QGCButton {
                            text:       qsTr("Save")
                            primary:    true
                            enabled:    photoScreen._shown === "" && photoScreen._frame !== null
                            onClicked:  photoScreen.save()
                        }
                        QGCButton {
                            text:       qsTr("Close")
                            onClicked:  photoScreen.visible = false
                        }
                    }
                    // The running video saved as a file on this unit, in the folder of the saved frames and
                    // under the name above. The video is
                    // written by the standard player; the fast player draws straight from the decoder and
                    // has nothing to write a file from.
                    Row {
                        spacing: _margin

                        QGCButton {
                            text:       QGroundControl.videoManager.recording ? qsTr("Stop recording") : qsTr("Record video")
                            onClicked: {
                                if (QGroundControl.videoManager.recording) {
                                    QGroundControl.videoManager.stopRecording()
                                    notify(qsTr("Video saved"))
                                } else if (DhakshaCameraManager.nativeVideoActive) {
                                    notify(qsTr("To record here, set Video Player to Standard in the camera settings"))
                                } else {
                                    QGroundControl.videoManager.startRecording(DhakshaCameraManager.videoFileBase(nameField.text))
                                }
                            }
                        }
                        QGCLabel {
                            anchors.verticalCenter: parent.verticalCenter
                            visible:                QGroundControl.videoManager.recording
                            color:                  "#FF5252"
                            font.bold:              true
                            text:                   qsTr("● Recording")
                        }
                    }
                    QGCLabel {
                        color:      "white"
                        font.bold:  true
                        text:       qsTr("Saved photos (%1)").arg(DhakshaCameraManager.photoFiles.length)
                    }
                    QGCLabel {
                        visible:    DhakshaCameraManager.photoFiles.length === 0
                        color:      "white"
                        text:       qsTr("None yet")
                    }
                }

                GridView {
                    anchors.top:        frameControls.bottom
                    anchors.topMargin:  _margin
                    anchors.left:       parent.left
                    anchors.right:      parent.right
                    anchors.bottom:     parent.bottom
                    clip:               true
                    cellWidth:          photoScreen._thumb + _margin
                    cellHeight:         photoScreen._thumb * 0.75 + ScreenTools.defaultFontPixelHeight * 1.4
                    model:              DhakshaCameraManager.photoFiles
                    // The last row can be scrolled up from under the box at the bottom left of the screen
                    footer:             Item { width: 1; height: listPane.height * 0.3 }

                    delegate: Item {
                        required property string modelData

                        width:  photoScreen._thumb
                        height: photoScreen._thumb * 0.75 + ScreenTools.defaultFontPixelHeight * 1.2

                        Rectangle {
                            id:             thumbFrame
                            width:          parent.width
                            height:         photoScreen._thumb * 0.75
                            color:          "black"
                            border.color:   photoScreen._shown === parent.modelData ? _orange : "#60FFFFFF"
                            border.width:   photoScreen._shown === parent.modelData ? 2 : 1

                            Image {
                                anchors.fill:       parent
                                anchors.margins:    2
                                fillMode:           Image.PreserveAspectFit
                                asynchronous:       true
                                sourceSize.width:   photoScreen._thumb * 2
                                source:             parent.parent.modelData
                            }
                        }
                        QGCLabel {
                            anchors.top:    thumbFrame.bottom
                            width:          parent.width
                            color:          "white"
                            elide:          Text.ElideMiddle
                            font.pointSize: ScreenTools.smallFontPointSize
                            text:           parent.modelData.substring(parent.modelData.lastIndexOf("/") + 1)
                        }
                        MouseArea {
                            anchors.fill:   parent
                            onClicked:      photoScreen._shown = parent.modelData
                        }
                    }
                }
            }

            // Right: the captured frame, or the saved one that was touched
            Item {
                anchors.left:       listPane.right
                anchors.right:      parent.right
                anchors.top:        parent.top
                anchors.bottom:     parent.bottom
                anchors.margins:    _margin

                QGCLabel {
                    id:         frameTitle
                    width:      parent.width
                    color:      "white"
                    font.bold:  true
                    elide:      Text.ElideMiddle
                    text:       photoScreen._shown !== "" ? photoScreen._shown.substring(photoScreen._shown.lastIndexOf("/") + 1)
                                                          : qsTr("Current frame")
                }
                Image {
                    id:                 frameImage
                    anchors.left:       parent.left
                    anchors.right:      parent.right
                    anchors.top:        frameTitle.bottom
                    anchors.topMargin:  _margin / 2
                    anchors.bottom:     parent.bottom
                    fillMode:           Image.PreserveAspectFit
                    cache:              false
                    source:             photoScreen._shown !== "" ? photoScreen._shown
                                                                 : (photoScreen._frame ? photoScreen._frame.url : "")
                }
                QGCLabel {
                    anchors.centerIn:   frameImage
                    visible:            frameImage.source == ""
                    color:              "white"
                    text:               qsTr("No video to capture")
                }
            }
        }
    }

    // ------------------------------------------------------------------ AI objects: categories to look for

    // See-through sheet over the video with every category the model recognises, all on screen at once.
    // Ticks apply at once and are saved; a touch outside the sheet, or Close, puts it away.
    Rectangle {
        id:             objectChooser
        anchors.fill:   parent
        visible:        false
        color:          "#60000000"
        z:              2

        readonly property real _cellWidth: ScreenTools.defaultFontPixelWidth * 16

        MouseArea {
            anchors.fill:   parent
            onClicked:      objectChooser.visible = false
        }

        Rectangle {
            anchors.centerIn:   parent
            width:              objectSheet.width + _margin * 4
            height:             objectSheet.height + _margin * 3
            radius:             _margin
            color:              "#A0202020"
            border.color:       _orange

            MouseArea { anchors.fill: parent }  // keep touches on the sheet from closing it

            Column {
                id:                 objectSheet
                anchors.centerIn:   parent
                spacing:            _margin

                QGCLabel {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    color:                      "white"
                    font.bold:                  true
                    text:                       qsTr("AI objects (%1 of %2)").arg(DhakshaCameraManager.detectionEnabledCount).arg(DhakshaCameraManager.detectionCategories.length)
                }
                Grid {
                    columns:        4
                    columnSpacing:  _margin
                    rowSpacing:     _margin / 2

                    Repeater {
                        model: DhakshaCameraManager.detectionCategories

                        QGCCheckBox {
                            required property int    index
                            required property string modelData

                            width:      objectChooser._cellWidth
                            text:       modelData
                            textColor:  "white"
                            checked:    DhakshaCameraManager.detectionEnabled[index]
                            onClicked:  DhakshaCameraManager.setDetectionCategory(index, checked)
                        }
                    }
                }
                Row {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    spacing:                    _margin * 2

                    QGCButton {
                        text:       qsTr("Select all")
                        onClicked:  DhakshaCameraManager.setAllDetectionCategories(true)
                    }
                    QGCButton {
                        text:       qsTr("Clear all")
                        onClicked:  DhakshaCameraManager.setAllDetectionCategories(false)
                    }
                    QGCButton {
                        text:       qsTr("Close")
                        primary:    true
                        onClicked:  objectChooser.visible = false
                    }
                }
            }
        }

        // AI follow switched off: the sheet goes with it
        Connections {
            target: DhakshaCameraManager
            function onAiFollowEnabledChanged() {
                if (!DhakshaCameraManager.aiFollowEnabled) {
                    objectChooser.visible = false
                }
            }
        }
    }

    // ------------------------------------------------------------------ Settings: gimbal speed, night palette, joystick, crosshair, AI follow

    Rectangle {
        id:             speedSettings
        anchors.fill:   parent
        visible:        false
        color:          "#80000000"
        z:              2

        property int _speed: DhakshaCameraManager.gimbalMaxSpeed

        function open() {
            _speed = DhakshaCameraManager.gimbalMaxSpeed
            visible = true
        }

        // Touches outside the panel close it without saving
        MouseArea {
            anchors.fill:   parent
            onClicked:      speedSettings.visible = false
        }

        Rectangle {
            anchors.centerIn:   parent
            width:              speedColumn.width + _margin * 4
            height:             speedColumn.height + _margin * 3
            radius:             _margin
            color:              "#E0202020"
            border.color:       _orange

            MouseArea { anchors.fill: parent }  // keep touches on the panel from closing it

            Column {
                id:                 speedColumn
                anchors.centerIn:   parent
                spacing:            _margin

                QGCLabel {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    text:                       qsTr("Gimbal speed")
                    color:                      "white"
                    font.bold:                  true
                }
                QGCLabel {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    text:                       qsTr("%1 °/s").arg(speedSettings._speed)
                    color:                      _orange
                    font.bold:                  true
                    font.pointSize:             ScreenTools.largeFontPointSize
                }
                Row {
                    spacing: _margin
                    QGCLabel { anchors.verticalCenter: parent.verticalCenter; text: "10"; color: "white" }
                    Slider {
                        width:      ScreenTools.defaultFontPixelWidth * 28
                        from:       10
                        to:         60
                        stepSize:   5
                        snapMode:   Slider.SnapAlways
                        value:      speedSettings._speed
                        onMoved:    speedSettings._speed = Math.round(value)
                    }
                    QGCLabel { anchors.verticalCenter: parent.verticalCenter; text: "60"; color: "white" }
                }
                // Night (thermal) camera colours; sent at once so the effect shows on the video, also kept in
                // Application Settings > General > Gimbal Camera
                Row {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    spacing:                    _margin
                    visible:                    _camera && _camera.thermalPaletteSupported
                    QGCLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        text:                   qsTr("Night palette")
                        color:                  "white"
                        font.bold:              true
                    }
                    QGCComboBox {
                        width:          ScreenTools.defaultFontPixelWidth * 18
                        model:          DhakshaCameraManager.thermalPaletteNames
                        currentIndex:   DhakshaCameraManager.thermalPalette
                        onActivated: (index) => {
                            DhakshaCameraManager.thermalPalette = index
                            notify(qsTr("Night palette: %1").arg(DhakshaCameraManager.thermalPaletteNames[index]))
                        }
                    }
                }
                // The three below are applied at once and saved, unlike the speed which waits for Confirm
                QGCCheckBox {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    text:                       qsTr("Show gimbal joystick on screen")
                    textColor:                  "white"
                    checked:                    DhakshaCameraManager.gimbalControlsShown
                    onClicked: {
                        DhakshaCameraManager.gimbalControlsShown = checked
                        notify(checked ? qsTr("Gimbal joystick shown") : qsTr("Gimbal joystick hidden: drag on the video to turn the gimbal"))
                    }
                }
                QGCCheckBox {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    text:                       qsTr("Show crosshair at the centre")
                    textColor:                  "white"
                    checked:                    DhakshaCameraManager.crosshairShown
                    onClicked: {
                        DhakshaCameraManager.crosshairShown = checked
                        notify(checked ? qsTr("Crosshair shown") : qsTr("Crosshair hidden"))
                    }
                }
                QGCCheckBox {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    text:                       qsTr("AI Target Lock: box a target on the video")
                    textColor:                  "white"
                    checked:                    DhakshaCameraManager.aiFollowEnabled
                    onClicked: {
                        DhakshaCameraManager.aiFollowEnabled = checked
                        notify(checked ? qsTr("AI Target Lock on: drag a box round the target") : qsTr("AI Target Lock off"))
                    }
                }
                Row {
                    anchors.horizontalCenter:   parent.horizontalCenter
                    spacing:                    _margin * 2
                    QGCButton {
                        text:       qsTr("Cancel")
                        onClicked:  speedSettings.visible = false
                    }
                    QGCButton {
                        text:       qsTr("Confirm")
                        primary:    true
                        onClicked: {
                            DhakshaCameraManager.gimbalMaxSpeed = speedSettings._speed
                            speedSettings.visible = false
                            notify(qsTr("Gimbal speed %1 °/s saved").arg(speedSettings._speed))
                        }
                    }
                }
            }
        }
    }
}
