/****************************************************************************
 *
 * Dhaksha boot screen.
 *
 * Continues the static Android launch image (same colour, same logo size and
 * position): the logo goes faint, a quadcopter is built over it from arms
 * that come in from the corners, turns once and flies straight up, and the
 * logo comes back, with a simulated loading bar. Then it fades out and emits
 * finished(). Tap anywhere to skip.
 *
 ****************************************************************************/

import QtQuick

Rectangle {
    id:     root
    color:  "#99FF33"

    signal finished()

    /// Total length of the simulated boot sequence (ms), excluding the fade out.
    property int duration: 4500

    property real   _progress:  0
    property bool   _finishing: false
    readonly property real _minDim: Math.min(width, height)

    function finish() {
        if (_finishing) {
            return
        }
        _finishing = true
        bootSequence.stop()
        fadeOut.start()
    }

    // Swallow all input while visible; a tap skips the animation.
    MouseArea {
        anchors.fill:   parent
        onClicked:      root.finish()
    }

    // Matches android/res/drawable-nodpi/splash_logo.png (420 x 364 px, centred)
    // so the hand-over from the static launch image is seamless.
    Image {
        id:                 logo
        anchors.centerIn:   parent
        width:              Math.min(420, root.width * 0.8, root.height * 0.55 * 420 / 364)
        height:             width * 364 / 420
        source:             "/res/DhakshaSplashLogo.svg"
        sourceSize.width:   width
        sourceSize.height:  height
        fillMode:           Image.PreserveAspectFit
        smooth:             true
        mipmap:             true
        // Faint while the drone is built over it, back to full once the drone has left
        opacity:            root._t < 1 ? 1 - 0.82 * root._part(0.05, 0.3) : 0.18 + 0.82 * root._part(3.0, 3.6)
    }

    // ---------------------------------------------------------------- Drone

    // The drone is built in the middle of the screen, over the faint logo: the body is waiting, the four
    // arms arrive one at a time from the corners and click on, the propellers spin up, the drone makes
    // one full turn and then flies straight up and out of the top. Everything is worked out from _t, the
    // time in seconds since the animation began.
    property real _t: 0

    function _part(from, to) { return Math.max(0, Math.min(1, (_t - from) / (to - from))) }
    function _easeOut(x)     { return 1 - Math.pow(1 - x, 3) }
    function _easeIn(x)      { return x * x * x }
    function _easeInOut(x)   { return x < 0.5 ? 2 * x * x : 1 - Math.pow(-2 * x + 2, 2) / 2 }

    readonly property real _unit:   root._minDim * 0.2                       // length of one arm
    readonly property real _spinUp: _part(1.5, 2.0)
    readonly property real _turn:   _easeInOut(_part(2.0, 2.8))
    readonly property real _climb:  _easeIn(_part(2.8, 3.5))
    readonly property color _ink:   "#000000"

    Item {
        id:         drone
        x:          root.width / 2
        y:          root.height / 2 - root._climb * root.height * 0.95
        rotation:   root._turn * 360
        scale:      1 + 0.15 * root._spinUp

        Repeater {
            // Top left, top right, bottom right, bottom left
            model: [ -135, -45, 45, 135 ]

            Item {
                id: arm

                required property int  index
                required property real modelData

                readonly property real _angle:   modelData * Math.PI / 180
                readonly property real _arrived: root._easeOut(root._part(0.15 + index * 0.3, 0.45 + index * 0.3))
                readonly property real _click:   root._part(0.45 + index * 0.3, 0.7 + index * 0.3)
                readonly property real _away:    root.width * 0.62 * (1 - _arrived)

                // A ring where the arm clicks on to the body
                Rectangle {
                    x:              Math.cos(arm._angle) * root._unit * 0.3 - width / 2
                    y:              Math.sin(arm._angle) * root._unit * 0.3 - height / 2
                    width:          root._unit * (0.2 + 0.8 * arm._click)
                    height:         width
                    radius:         width / 2
                    color:          "transparent"
                    border.color:   root._ink
                    border.width:   3
                    opacity:        0.5 * (1 - arm._click)
                    visible:        arm._click > 0 && arm._click < 1
                }

                Item {
                    x:          Math.cos(arm._angle) * arm._away
                    y:          Math.sin(arm._angle) * arm._away
                    rotation:   arm.modelData

                    Rectangle {
                        x:      root._unit * 0.28
                        y:      -height / 2
                        width:  root._unit * 0.54
                        height: root._unit * 0.13
                        radius: height / 2
                        color:  root._ink
                    }
                    Rectangle {
                        x:      root._unit * 0.82 - width / 2
                        y:      -height / 2
                        width:  root._unit * 0.3
                        height: width
                        radius: width / 2
                        color:  root._ink
                    }
                    Image {
                        x:                  root._unit * 0.82 - width / 2
                        y:                  -height / 2
                        width:              root._unit * 0.92
                        height:             width
                        source:             "/res/DhakshaDronePropeller.svg"
                        sourceSize.width:   width
                        sourceSize.height:  height
                        smooth:             true
                        // Slow at first, faster and faster once the drone is built
                        rotation:           (arm.index % 2 ? -1 : 1) * (root._t * 200 + Math.pow(Math.max(0, root._t - 1.5), 2) * 3000)
                    }
                    Rectangle {
                        x:      root._unit * 0.82 - width / 2
                        y:      -height / 2
                        width:  root._unit * 0.1
                        height: width
                        radius: width / 2
                        color:  root.color
                    }
                }
            }
        }

        Rectangle {
            x:      -width / 2
            y:      -height / 2
            width:  root._unit * 0.74
            height: root._unit * 0.52
            radius: root._unit * 0.18
            color:  root._ink

            Rectangle {
                x:      root._unit * 0.13
                y:      (parent.height - height) / 2
                width:  root._unit * 0.28
                height: root._unit * 0.12
                radius: height / 2
                color:  root.color
            }
        }
    }

    // ---------------------------------------------------------- Loading bar
    Column {
        id:                         loadingColumn
        anchors.horizontalCenter:   parent.horizontalCenter
        anchors.bottom:             parent.bottom
        anchors.bottomMargin:       Math.max(24, root.height * 0.07)
        spacing:                    Math.max(6, root._minDim * 0.015)

        Rectangle {
            id:             track
            width:          Math.min(root.width * 0.5, 560)
            height:         Math.max(8, root._minDim * 0.014)
            radius:         height / 2
            color:          "transparent"
            border.color:   "#000000"
            border.width:   Math.max(1.5, height * 0.2)

            Rectangle {
                x:          track.border.width
                y:          track.border.width
                height:     track.height - 2 * track.border.width
                width:      Math.max(height, (track.width - 2 * track.border.width) * root._progress)
                radius:     height / 2
                color:      "#000000"
            }
        }

        Row {
            anchors.horizontalCenter:   parent.horizontalCenter
            spacing:                    track.height

            Text {
                text:           root._progress < 0.20 ? qsTr("Starting Dhaksha GCS…")
                              : root._progress < 0.45 ? qsTr("Initializing communication links…")
                              : root._progress < 0.70 ? qsTr("Loading maps and flight tools…")
                              : root._progress < 0.95 ? qsTr("Preparing for takeoff…")
                              :                         qsTr("Ready")
                color:          "#000000"
                font.pixelSize: Math.max(12, root._minDim * 0.03)
            }

            Text {
                text:           Math.round(root._progress * 100) + "%"
                color:          "#000000"
                font.pixelSize: Math.max(12, root._minDim * 0.03)
                font.bold:      true
            }
        }
    }

    // ------------------------------------------------------------- Timeline
    SequentialAnimation {
        id:         bootSequence
        running:    true

        // Hold the static frame briefly so the switch from the launch image is invisible.
        PauseAnimation { duration: 250 }

        ParallelAnimation {
            NumberAnimation {
                target:         root
                property:       "_progress"
                from:           0
                to:             1
                duration:       root.duration - 250
                easing.type:    Easing.InOutQuad
            }
            NumberAnimation {
                target:         root
                property:       "_t"
                from:           0
                to:             (root.duration - 250) / 1000
                duration:       root.duration - 250
            }
        }

        PauseAnimation { duration: 250 }
        ScriptAction {
            script: {
                root._finishing = true
                fadeOut.start()
            }
        }
    }

    OpacityAnimator {
        id:         fadeOut
        target:     root
        from:       1
        to:         0
        duration:   450
        onFinished: root.finished()
    }
}
