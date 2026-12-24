import QtQuick

import QGroundControl
import QGroundControl.Controls

Item {
    id: _root

    property Item pipView
    property Item pipState: videoPipState

    // DhakshaGroundControl AI follow: the operator boxes a target on the video (or touches a recognised
    // object) and the gimbal keeps it in the middle. Offered when it is switched on under the camera settings.
    // Not offered side by side: the video then fills only half of the area a box is drawn on
    readonly property bool _aiFollowOffered: DhakshaCameraManager.aiFollowEnabled && DhakshaCameraManager.camera
                                             && DhakshaCameraManager.camera.controlSupported && !_splitView
                                             && pipState.state === pipState.fullState && videoStreaming.visible

    // Day and night side by side: this video keeps the left half, DhakshaPipCamera shows the other camera
    // in the right half
    readonly property bool _splitView: DhakshaCameraManager.splitView && pipState.state === pipState.fullState

    on_AiFollowOfferedChanged: if (!_aiFollowOffered) targetTracker.stop()

    DhakshaTargetTracker {
        id:         targetTracker
        source:     videoStreaming
        // Recognised objects of the ticked categories are boxed while no target is followed
        detecting:  _root._aiFollowOffered && DhakshaCameraManager.detectionEnabledCount > 0
        onMessage:  (text) => followMessage.show(text)
    }

    // The photo screen saves a frame of this item
    Component.onCompleted: DhakshaCameraManager.videoItem = videoStreaming

    // Which camera is in the left half
    QGCLabel {
        anchors.left:       parent.left
        anchors.top:        parent.top
        anchors.leftMargin: ScreenTools.defaultFontPixelHeight * 5
        anchors.topMargin:  ScreenTools.defaultFontPixelHeight * 3.5
        visible:            _root._splitView
        text:               DhakshaCameraManager.nightView ? qsTr("NIGHT") : qsTr("DAY")
        color:              "white"
        font.bold:          true
        font.pointSize:     ScreenTools.mediumFontPointSize
        style:              Text.Outline
        styleColor:         "black"
        z:                  1
    }

    PipState {
        id:         videoPipState
        pipView:    _root.pipView
        isDark:     true

        onWindowAboutToOpen: {
            QGroundControl.videoManager.stopVideo()
            videoStartDelay.start()
        }

        onWindowAboutToClose: {
            QGroundControl.videoManager.stopVideo()
            videoStartDelay.start()
        }

        onStateChanged: {
            if (pipState.state !== pipState.fullState) {
                QGroundControl.videoManager.fullScreen = false
            }
        }
    }

    Timer {
        id:           videoStartDelay
        interval:     2000;
        running:      false
        repeat:       false
        onTriggered:  QGroundControl.videoManager.startVideo()
    }

    //-- Video Streaming
    FlightDisplayViewVideo {
        id:             videoStreaming
        anchors.left:   parent.left
        anchors.top:    parent.top
        anchors.bottom: parent.bottom
        width:          _root._splitView ? parent.width / 2 : parent.width
        useSmallFont:   _root.pipState.state !== _root.pipState.fullState
        visible:        QGroundControl.videoManager.isStreamSource || QGroundControl.videoManager.isUvc
    }

    QGCLabel {
        text: qsTr("Double-click to exit full screen")
        font.pointSize: ScreenTools.largeFontPointSize
        visible: QGroundControl.videoManager.fullScreen
        anchors.centerIn: parent

        onVisibleChanged: {
            if (visible) {
                labelAnimation.start()
            }
        }

        PropertyAnimation on opacity {
            id: labelAnimation
            duration: 10000
            from: 1.0
            to: 0.0
            easing.type: Easing.InExpo
        }
    }

    OnScreenGimbalController {
        id:                      onScreenGimbalController
        anchors.fill:            parent
        cameraTrackingEnabled:   !!(videoStreaming._camera && videoStreaming._camera.trackingEnabled)
    }

    OnScreenCameraTrackingController {
        id:                      cameraTrackingController
        anchors.fill:            parent
        camera:                  videoStreaming._camera
        videoWidth:              videoStreaming.getWidth()
        videoHeight:             videoStreaming.getHeight()
    }

    MouseArea {
        id:                         flyViewVideoMouseArea
        anchors.fill:               parent
        enabled:                    pipState.state === pipState.fullState

        property real _pressX:      0
        property real _pressY:      0
        property bool _dragging:    false
        property bool _doubleClicked: false
        readonly property real _dragThreshold: 10

        // DhakshaGroundControl: with the on-screen gimbal joystick hidden, dragging on the video turns the
        // gimbal. The press point is the centre of an invisible joystick: the further the finger moves from
        // it, the faster the gimbal turns, and lifting the finger stops it.
        readonly property var  _dhakshaCamera:      DhakshaCameraManager.camera
        // With AI follow on, a drag draws the target box instead
        readonly property bool _dhakshaGesture:     _dhakshaCamera && _dhakshaCamera.controlSupported && !DhakshaCameraManager.gimbalControlsShown
                                                    && !_root._aiFollowOffered
        property bool   _boxing:    false
        property point  _boxFrom:   Qt.point(0, 0)
        property point  _boxTo:     Qt.point(0, 0)
        readonly property real _dhakshaFullDrag:    Math.max(ScreenTools.defaultFontPixelHeight * 6, height * 0.3)
        property bool _dhakshaTurning:  false
        property int  _dhakshaYawSent:  0
        property int  _dhakshaPitchSent: 0

        preventStealing: _dhakshaGesture || _root._aiFollowOffered

        function _dhakshaSpeed(distance) {
            var fraction = Math.max(-1, Math.min(1, distance / _dhakshaFullDrag))
            return Math.round((fraction < 0 ? -1 : 1) * fraction * fraction * 100)
        }

        function _dhakshaTurn(x, y) {
            var limit = DhakshaCameraManager.gimbalMaxSpeed / 60
            var yaw   = Math.round(_dhakshaSpeed(x - _pressX) * limit)
            var pitch = Math.round(_dhakshaSpeed(_pressY - y) * limit)
            _dhakshaTurning = true
            gestureMark.fingerX = x
            gestureMark.fingerY = y
            if (yaw !== _dhakshaYawSent || pitch !== _dhakshaPitchSent) {
                _dhakshaYawSent   = yaw
                _dhakshaPitchSent = pitch
                _dhakshaCamera.gimbalSpeed(yaw, pitch)
            }
        }

        function _dhakshaStop() {
            if (_dhakshaTurning) {
                _dhakshaTurning   = false
                _dhakshaYawSent   = 0
                _dhakshaPitchSent = 0
                if (_dhakshaCamera) {
                    _dhakshaCamera.gimbalStop()
                }
            }
        }

        // The box drawn round a target, or a touch on a recognised object, starts the follow
        function _dhakshaBoxDone() {
            _boxing = false
            var x = Math.min(_boxFrom.x, _boxTo.x)
            var y = Math.min(_boxFrom.y, _boxTo.y)
            var w = Math.abs(_boxTo.x - _boxFrom.x)
            var h = Math.abs(_boxTo.y - _boxFrom.y)
            var smallest = ScreenTools.defaultFontPixelHeight * 1.5
            if (w >= smallest && h >= smallest) {
                targetTracker.start(x / width, y / height, w / width, h / height)
                return
            }
            // A tap or a tiny drag is not a box; a tap on a recognised object follows that object
            var tapX = _boxTo.x / width
            var tapY = _boxTo.y / height
            var found = targetTracker.detections
            for (var i = 0; i < found.length; i++) {
                var object = found[i]
                if (tapX >= object.x && tapX <= object.x + object.width && tapY >= object.y && tapY <= object.y + object.height) {
                    followMessage.show(qsTr("Locked on %1").arg(object.label))
                    targetTracker.start(object.x, object.y, object.width, object.height)
                    return
                }
            }
        }

        on_DhakshaGestureChanged:   if (!_dhakshaGesture) _dhakshaStop()
        onCanceled:                 { _dhakshaStop(); _dragging = false; _boxing = false }

        // Defer single-click handling so a double-click (fullscreen toggle) doesn't also
        // fire an unintended gimbal click-to-point/tracking command on its first click.
        Timer {
            id:         singleClickTimer
            interval:   Qt.styleHints.mouseDoubleClickInterval
            repeat:     false

            property real clickX: 0
            property real clickY: 0

            onTriggered: {
                onScreenGimbalController.mouseClicked(clickX, clickY)
                cameraTrackingController.mouseClicked(clickX, clickY)
            }
        }

        onDoubleClicked: {
            // Fires on the second press of a double-click. The second release still emits
            // onReleased, so flag it to prevent re-arming the single-click timer.
            _doubleClicked = true
            singleClickTimer.stop()
            QGroundControl.videoManager.fullScreen = !QGroundControl.videoManager.fullScreen
        }

        onPressed: (mouse) => {
            _pressX = mouse.x
            _pressY = mouse.y
            _dragging = false
            // Clear any stale flag (e.g. double-click followed by drag releases through the
            // drag branch without consuming it). Safe: pressed is emitted before doubleClicked.
            _doubleClicked = false
            if (_root._aiFollowOffered) {
                _boxing  = true
                _boxFrom = Qt.point(mouse.x, mouse.y)
                _boxTo   = _boxFrom
            }
        }

        onPositionChanged: (mouse) => {
            if (_boxing) {
                _boxTo = Qt.point(mouse.x, mouse.y)
                return
            }
            if (!_dragging && (Math.abs(mouse.x - _pressX) >= _dragThreshold || Math.abs(mouse.y - _pressY) >= _dragThreshold)) {
                _dragging = true
                onScreenGimbalController.mouseDragStart(_pressX, _pressY)
                cameraTrackingController.mouseDragStart(_pressX, _pressY)
            }
            if (_dragging) {
                onScreenGimbalController.mouseDragPositionChanged(mouse.x, mouse.y)
                cameraTrackingController.mouseDragPositionChanged(mouse.x, mouse.y)
                if (_dhakshaGesture) {
                    _dhakshaTurn(mouse.x, mouse.y)
                }
            }
        }

        onReleased: (mouse) => {
            _dhakshaStop()
            if (_boxing) {
                _dhakshaBoxDone()
                _dragging = false
                return
            }
            if (_dragging) {
                onScreenGimbalController.mouseDragEnd()
                cameraTrackingController.mouseDragEnd(mouse.x, mouse.y)
            } else if (_doubleClicked) {
                // Second release of a double-click - fullscreen toggle already handled
                _doubleClicked = false
            } else {
                singleClickTimer.clickX = mouse.x
                singleClickTimer.clickY = mouse.y
                singleClickTimer.restart()
            }
            _dragging = false
        }
    }

    // Where the gimbal drag started and where the finger is now
    Item {
        id:             gestureMark
        anchors.fill:   parent
        visible:        flyViewVideoMouseArea._dhakshaTurning

        property real fingerX: 0
        property real fingerY: 0
        readonly property real _ring: ScreenTools.defaultFontPixelHeight * 2
        readonly property real _dot:  ScreenTools.defaultFontPixelHeight * 0.9

        Rectangle {
            x:              flyViewVideoMouseArea._pressX - width / 2
            y:              flyViewVideoMouseArea._pressY - height / 2
            width:          gestureMark._ring
            height:         width
            radius:         width / 2
            color:          "transparent"
            border.color:   "white"
            border.width:   2
            opacity:        0.7
        }
        Rectangle {
            x:          gestureMark.fingerX - width / 2
            y:          gestureMark.fingerY - height / 2
            width:      gestureMark._dot
            height:     width
            radius:     width / 2
            color:      "#F26522"
        }
    }

    // Green crosshair at the exact centre of the video; switched on and off under the camera settings
    Item {
        id:                 crosshair
        anchors.centerIn:   videoStreaming
        width:              ScreenTools.defaultFontPixelHeight * 5
        height:             width
        visible:            DhakshaCameraManager.crosshairShown && DhakshaCameraManager.camera
                            && pipState.state === pipState.fullState && videoStreaming.visible

        readonly property real  _gap:   width * 0.14
        readonly property real  _line:  2
        readonly property color _green: "#00FF00"

        Rectangle {
            anchors.centerIn:   parent
            width:              parent.width * 0.5
            height:             width
            radius:             width / 2
            color:              "transparent"
            border.color:       crosshair._green
            border.width:       crosshair._line
        }
        Rectangle { color: crosshair._green; height: crosshair._line; width: parent.width / 2 - crosshair._gap; anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter }
        Rectangle { color: crosshair._green; height: crosshair._line; width: parent.width / 2 - crosshair._gap; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter }
        Rectangle { color: crosshair._green; width: crosshair._line; height: parent.height / 2 - crosshair._gap; anchors.top: parent.top; anchors.horizontalCenter: parent.horizontalCenter }
        Rectangle { color: crosshair._green; width: crosshair._line; height: parent.height / 2 - crosshair._gap; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter }
        Rectangle { color: crosshair._green; width: crosshair._line * 2; height: width; radius: width / 2; anchors.centerIn: parent }
    }

    // Drawn beside the video item, never inside it: the tracker looks at the video item's picture
    Item {
        id:             followOverlay
        anchors.fill:   parent
        visible:        _root._aiFollowOffered

        Rectangle {
            visible:        flyViewVideoMouseArea._boxing
            x:              Math.min(flyViewVideoMouseArea._boxFrom.x, flyViewVideoMouseArea._boxTo.x)
            y:              Math.min(flyViewVideoMouseArea._boxFrom.y, flyViewVideoMouseArea._boxTo.y)
            width:          Math.abs(flyViewVideoMouseArea._boxTo.x - flyViewVideoMouseArea._boxFrom.x)
            height:         Math.abs(flyViewVideoMouseArea._boxTo.y - flyViewVideoMouseArea._boxFrom.y)
            color:          "transparent"
            border.color:   "white"
            border.width:   2
        }

        // Recognised objects: touch one to follow it
        Repeater {
            model: targetTracker.active ? [] : targetTracker.detections

            Rectangle {
                required property var modelData

                x:              modelData.x * followOverlay.width
                y:              modelData.y * followOverlay.height
                width:          modelData.width * followOverlay.width
                height:         modelData.height * followOverlay.height
                color:          "transparent"
                border.color:   "#FFD600"
                border.width:   2

                QGCLabel {
                    anchors.bottom:     parent.top
                    anchors.left:       parent.left
                    text:               parent.modelData.label + " " + parent.modelData.score + "%"
                    color:              "#FFD600"
                    font.pointSize:     ScreenTools.smallFontPointSize
                    style:              Text.Outline
                    styleColor:         "black"
                }
            }
        }

        Rectangle {
            visible:        targetTracker.active
            x:              targetTracker.target.x * parent.width
            y:              targetTracker.target.y * parent.height
            width:          targetTracker.target.width * parent.width
            height:         targetTracker.target.height * parent.height
            color:          "transparent"
            border.color:   targetTracker.lost ? "#E53935" : "#43A047"
            border.width:   3

            // Close (X) at the top right corner of the box: ends the follow and removes the box
            Rectangle {
                anchors.top:        parent.top
                anchors.right:      parent.right
                width:              ScreenTools.defaultFontPixelHeight * 1.5
                height:             width
                radius:             width / 2
                color:              followCloseArea.pressed ? "#E53935" : "#C0202020"
                border.color:       "white"
                border.width:       1

                QGCLabel {
                    anchors.centerIn:   parent
                    text:               "\u00D7"
                    color:              "white"
                    font.bold:          true
                }

                MouseArea {
                    id:                 followCloseArea
                    anchors.fill:       parent
                    anchors.margins:    -ScreenTools.defaultFontPixelHeight * 0.4
                    preventStealing:    true
                    onClicked: {
                        targetTracker.stop()
                        followMessage.show(qsTr("Target lock released"))
                    }
                }
            }

            QGCLabel {
                anchors.bottom:     parent.top
                anchors.left:       parent.left
                text:               targetTracker.lost ? qsTr("Reacquiring") : qsTr("Locked")
                color:              "white"
                font.bold:          true
                style:              Text.Outline
                styleColor:         "black"
            }
        }
    }

    QGCLabel {
        anchors.horizontalCenter:   parent.horizontalCenter
        // Low on the video: clear of the camera buttons and the objects panel at the top, above the values bar
        anchors.bottom:             parent.bottom
        anchors.bottomMargin:       ScreenTools.defaultFontPixelHeight * 5.5
        visible:                    _root._aiFollowOffered && !targetTracker.active && !followMessage.visible
        text:                       targetTracker.detections.length > 0 ? qsTr("AI Target Lock: touch a boxed object, or drag a box round the target")
                                                                         : qsTr("AI Target Lock: drag a box round the target")
        color:                      "white"
        style:                      Text.Outline
        styleColor:                 "black"
    }

    QGCLabel {
        id:                         followMessage
        anchors.horizontalCenter:   parent.horizontalCenter
        // Low on the video: clear of the camera buttons and the objects panel at the top, above the values bar
        anchors.bottom:             parent.bottom
        anchors.bottomMargin:       ScreenTools.defaultFontPixelHeight * 5.5
        visible:                    false
        color:                      "white"
        font.bold:                  true
        style:                      Text.Outline
        styleColor:                 "black"

        function show(message) {
            text = message
            visible = true
            followMessageTimer.restart()
        }

        Timer {
            id:             followMessageTimer
            interval:       4000
            onTriggered:    followMessage.visible = false
        }
    }

    ProximityRadarVideoView{
        anchors.fill:   parent
        vehicle:        QGroundControl.multiVehicleManager.activeVehicle
    }

    ObstacleDistanceOverlayVideo {
        id: obstacleDistance
        showText: pipState.state === pipState.fullState
    }
}
