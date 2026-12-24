/****************************************************************************
 *
 * DhakshaGroundControl: AI follow. Keeps a target the operator boxed on the video in the
 * middle of the picture by turning the gimbal.
 *
 * Works with every supported camera, because it needs only what all of them have: the video
 * on the screen and the gimbal speed command. Pictures are taken from the video item a few
 * times a second at a small size, DhakshaTrackerCore finds the target in each, and the offset
 * of the target from the middle becomes a yaw and pitch speed.
 *
 * Where object recognition is built in, it keeps the lock true: when the target is a recognised
 * object, the box is put back on that object twice a second, so it does not creep off the target
 * and it follows the target's size as it comes nearer or goes away.
 *
 ****************************************************************************/

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QRectF>
#include <QSharedPointer>
#include <QTimer>
#include <QLoggingCategory>
#include <QtQmlIntegration/QtQmlIntegration>

#include <QFutureWatcher>
#include <QVariantList>

#include "DhakshaObjectDetector.h"
#include "DhakshaTrackerCore.h"

Q_DECLARE_LOGGING_CATEGORY(DhakshaFollowLog)

class DhakshaTargetTracker : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit DhakshaTargetTracker(QObject* parent = nullptr);
    ~DhakshaTargetTracker() override;

    /// The item that shows the video; its picture is what is searched
    Q_PROPERTY(QQuickItem*  source  READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool         active  READ active                 NOTIFY activeChanged)   ///< A target is being followed
    Q_PROPERTY(bool         lost    READ lost                   NOTIFY lostChanged)     ///< Followed target not seen at the moment
    Q_PROPERTY(QRectF       target  READ target                 NOTIFY targetChanged)   ///< Target box, 0..1 of the source item
    /// Look for objects of the ticked categories while no target is followed
    Q_PROPERTY(bool         detecting   READ detecting  WRITE setDetecting  NOTIFY detectingChanged)
    /// Recognised objects: each has x, y, width, height (0..1 of the source item), label and score
    Q_PROPERTY(QVariantList detections  READ detections                     NOTIFY detectionsChanged)

    QQuickItem* source  () const { return _source; }
    void        setSource(QQuickItem* source);
    bool        active  () const { return _active; }
    bool        lost    () const { return _lost; }
    QRectF      target  () const { return _target; }
    bool        detecting() const { return _detecting; }
    void        setDetecting(bool detecting);
    QVariantList detections() const { return _detections; }

    /// Starts following what is inside the box (0..1 of the source item)
    Q_INVOKABLE void start(qreal x, qreal y, qreal width, qreal height);
    Q_INVOKABLE void stop ();

signals:
    void sourceChanged  ();
    void activeChanged  ();
    void lostChanged    ();
    void targetChanged  ();
    void detectingChanged();
    void detectionsChanged();
    void message        (const QString& text);  ///< Short text for the operator

private slots:
    void _grab      ();
    void _frameReady();
    void _detectGrab();
    void _detectFrameReady();
    void _detectDone();

private:
    void _steer     (const DhakshaTrackerCore::Result& result, int width, int height);
    void _stopGimbal();
    void _setLost   (bool lost);
    void _clearDetections();
    void _relock    (const QVector<DhakshaObjectDetector::Object>& objects);

    QPointer<QQuickItem>                    _source;
    QSharedPointer<QQuickItemGrabResult>    _grabResult;
    QTimer                                  _timer;
    DhakshaTrackerCore                      _core;
    QElapsedTimer                           _lostTime;
    QRectF                                  _target;
    QRectF                                  _pendingTarget;     ///< Box to pick from the next picture
    bool                                    _active     = false;
    bool                                    _lost       = false;
    bool                                    _gimbalMoving = false;
    int                                     _yawSent    = 0;
    int                                     _pitchSent  = 0;

    QSharedPointer<QQuickItemGrabResult>    _detectGrabResult;
    QFutureWatcher<QVector<DhakshaObjectDetector::Object>> _detectWatcher;
    DhakshaObjectDetector                   _detector;          ///< Used by one background job at a time
    QTimer                                  _detectTimer;
    QVariantList                            _detections;
    bool                                    _detecting  = false;
    int                                     _targetCategory = -1;   ///< Object category of the target, once recognised
    bool                                    _relocking  = false;    ///< _pendingTarget corrects the lock, it is not a new pick

    static constexpr int    _pictureWidth   = 320;  ///< Pictures are searched at this width
    static constexpr int    _detectWidth    = 416;  ///< Pictures given to the object recognition
    static constexpr int    _detectIntervalMSecs = 500;
    static constexpr double _learnOverlap   = 0.45; ///< A recognised object covering the box this well gives the target its category
    static constexpr double _relockOverlap  = 0.25; ///< The box is only moved on to an object it still shares this much with
    static constexpr double _relockChange   = 0.12; ///< ...and only when that moves or resizes it by more than this share of its size
    static constexpr int    _intervalMSecs  = 120;
    static constexpr int    _giveUpMSecs    = 5000; ///< Target not seen for this long: follow ends
    static constexpr int    _holdMSecs      = 600;  ///< Target not seen for this long: gimbal stops
    static constexpr double _deadZone       = 0.05; ///< Offset from the middle (of half the picture) that is left alone
    static constexpr double _gain           = 1.1;
};
