/****************************************************************************
 *
 * DhakshaGroundControl: AI follow. Keeps a target the operator boxed on the video in the
 * middle of the picture by turning the gimbal.
 *
 ****************************************************************************/

#include "DhakshaTargetTracker.h"
#include "DhakshaCameraManager.h"
#include "DhakshaGimbalCamera.h"

#include <QImage>
#include <QtConcurrent>
#include <QtMath>

Q_LOGGING_CATEGORY(DhakshaFollowLog, "Dhaksha.Follow")

DhakshaTargetTracker::DhakshaTargetTracker(QObject* parent)
    : QObject(parent)
{
    _timer.setInterval(_intervalMSecs);
    connect(&_timer, &QTimer::timeout, this, &DhakshaTargetTracker::_grab);
    _detectTimer.setInterval(_detectIntervalMSecs);
    connect(&_detectTimer, &QTimer::timeout, this, &DhakshaTargetTracker::_detectGrab);
    connect(&_detectWatcher, &QFutureWatcher<QVector<DhakshaObjectDetector::Object>>::finished, this, &DhakshaTargetTracker::_detectDone);
    connect(DhakshaCameraManager::instance(), &DhakshaCameraManager::aiFollowStopRequested, this, &DhakshaTargetTracker::stop);
    connect(DhakshaCameraManager::instance(), &DhakshaCameraManager::cameraChanged,         this, &DhakshaTargetTracker::stop);
}

DhakshaTargetTracker::~DhakshaTargetTracker()
{
    stop();
    // The background job uses _detector
    _detectWatcher.waitForFinished();
}

void DhakshaTargetTracker::setSource(QQuickItem* source)
{
    if (source != _source) {
        stop();
        _source = source;
        emit sourceChanged();
    }
}

void DhakshaTargetTracker::start(qreal x, qreal y, qreal width, qreal height)
{
    if (!_source || !DhakshaCameraManager::instance()->camera()) {
        return;
    }
    stop();
    _pendingTarget = QRectF(x, y, width, height).intersected(QRectF(0, 0, 1, 1));
    if (_pendingTarget.isEmpty()) {
        return;
    }
    _target = _pendingTarget;
    emit targetChanged();
    _clearDetections();
    _active = true;
    emit activeChanged();
    DhakshaCameraManager::instance()->setAiFollowActive(true);
    _timer.start();
    _grab();
}

void DhakshaTargetTracker::stop()
{
    if (!_active) {
        return;
    }
    _timer.stop();
    _grabResult.reset();
    _core.clear();
    _pendingTarget = QRectF();
    _relocking = false;
    _targetCategory = -1;
    _stopGimbal();
    _setLost(false);
    _active = false;
    emit activeChanged();
    DhakshaCameraManager::instance()->setAiFollowActive(false);
}

void DhakshaTargetTracker::_grab()
{
    // One picture at a time: a slow device skips pictures instead of queueing them
    if (!_active || _grabResult) {
        return;
    }
    if (!_source || !_source->isVisible() || _source->width() < 1 || _source->height() < 1) {
        stop();
        return;
    }
    const int height = qMax(2, qRound(_pictureWidth * _source->height() / _source->width()));
    _grabResult = _source->grabToImage(QSize(_pictureWidth, height));
    if (_grabResult) {
        connect(_grabResult.data(), &QQuickItemGrabResult::ready, this, &DhakshaTargetTracker::_frameReady);
    }
}

void DhakshaTargetTracker::_frameReady()
{
    if (!_grabResult) {
        return;
    }
    const QImage grey = _grabResult->image().convertToFormat(QImage::Format_Grayscale8);
    _grabResult.reset();
    if (!_active || grey.isNull()) {
        return;
    }
    const int width  = grey.width();
    const int height = grey.height();

    if (!_pendingTarget.isEmpty() && _relocking) {
        // The recognised object's box replaces the one being followed; if it cannot be used the lock stays
        // as it was
        const QRectF box = _pendingTarget;
        _pendingTarget = QRectF();
        _relocking = false;
        DhakshaTrackerCore corrected;
        if (corrected.setTarget(grey.constBits(), width, height, grey.bytesPerLine(),
                                qRound(box.x() * width), qRound(box.y() * height),
                                qRound(box.width() * width), qRound(box.height() * height))) {
            _core = corrected;
            _setLost(false);
            _target = box;
            emit targetChanged();
            return;
        }
    }

    if (!_pendingTarget.isEmpty()) {
        const QRectF box = _pendingTarget;
        _pendingTarget = QRectF();
        const bool picked = _core.setTarget(grey.constBits(), width, height, grey.bytesPerLine(),
                                            qRound(box.x() * width), qRound(box.y() * height),
                                            qRound(box.width() * width), qRound(box.height() * height));
        if (!picked) {
            emit message(tr("Nothing to lock on in that box. Box a larger area with some detail."));
            stop();
            return;
        }
        if (DhakshaGimbalCamera* camera = DhakshaCameraManager::instance()->camera()) {
            camera->autoFocus();
        }
        qCDebug(DhakshaFollowLog) << "target picked" << box;
        return;
    }

    const DhakshaTrackerCore::Result result = _core.update(grey.constBits(), width, height, grey.bytesPerLine());
    if (result.found) {
        _setLost(false);
        _target = QRectF(result.x / width, result.y / height, result.width / width, result.height / height);
        emit targetChanged();
        _steer(result, width, height);
        return;
    }

    if (!_lost) {
        _setLost(true);
        _lostTime.start();
    }
    if (_lostTime.elapsed() > _holdMSecs) {
        _stopGimbal();
    }
    if (_lostTime.elapsed() > _giveUpMSecs) {
        qCDebug(DhakshaFollowLog) << "target lost";
        emit message(tr("Target lost. Box it again to lock on."));
        stop();
    }
}

void DhakshaTargetTracker::_steer(const DhakshaTrackerCore::Result& result, int width, int height)
{
    DhakshaGimbalCamera* camera = DhakshaCameraManager::instance()->camera();
    if (!camera) {
        stop();
        return;
    }
    // Offset of the target's middle from the picture's middle: -1 left or bottom edge, +1 right or top edge
    const double offsetX = (result.x + result.width  / 2) / width  * 2 - 1;
    const double offsetY = 1 - (result.y + result.height / 2) / height * 2;

    // Same scale as the on-screen joystick: 100 is the speed set under the camera settings
    const double limit = DhakshaCameraManager::instance()->gimbalMaxSpeed() / 60.0;
    auto speed = [limit](double offset) {
        if (qAbs(offset) < _deadZone) {
            return 0;
        }
        const double percent = qBound(-100.0, offset * _gain * 100, 100.0) * limit;
        // Small speeds are below what the gimbals answer to
        return static_cast<int>(percent > 0 ? qMax(3.0, percent) : qMin(-3.0, percent));
    };
    const int yaw   = speed(offsetX);
    const int pitch = speed(offsetY);

    if (yaw == 0 && pitch == 0) {
        _stopGimbal();
    } else if (!_gimbalMoving || yaw != _yawSent || pitch != _pitchSent) {
        camera->gimbalSpeed(yaw, pitch);
        _gimbalMoving = true;
        _yawSent = yaw;
        _pitchSent = pitch;
    }
}

void DhakshaTargetTracker::_stopGimbal()
{
    if (_gimbalMoving) {
        _gimbalMoving = false;
        _yawSent = 0;
        _pitchSent = 0;
        if (DhakshaGimbalCamera* camera = DhakshaCameraManager::instance()->camera()) {
            camera->gimbalStop();
        }
    }
}

void DhakshaTargetTracker::_setLost(bool lost)
{
    if (lost != _lost) {
        _lost = lost;
        emit lostChanged();
    }
}

// ---------------------------------------------------------------------------- Object recognition

void DhakshaTargetTracker::setDetecting(bool detecting)
{
    detecting = detecting && DhakshaObjectDetector::supported();
    if (detecting == _detecting) {
        return;
    }
    _detecting = detecting;
    emit detectingChanged();
    if (_detecting) {
        _detectTimer.start();
    } else {
        _detectTimer.stop();
        _detectGrabResult.reset();
        _clearDetections();
    }
}

void DhakshaTargetTracker::_clearDetections()
{
    if (!_detections.isEmpty()) {
        _detections.clear();
        emit detectionsChanged();
    }
}

void DhakshaTargetTracker::_detectGrab()
{
    // One picture is worked on at a time. While a target is followed the answer keeps the lock on it
    if (!_detecting || _detectGrabResult || _detectWatcher.isRunning()) {
        return;
    }
    if (!_source || !_source->isVisible() || _source->width() < 1 || _source->height() < 1) {
        _clearDetections();
        return;
    }
    const int height = qMax(2, qRound(_detectWidth * _source->height() / _source->width()));
    _detectGrabResult = _source->grabToImage(QSize(_detectWidth, height));
    if (_detectGrabResult) {
        connect(_detectGrabResult.data(), &QQuickItemGrabResult::ready, this, &DhakshaTargetTracker::_detectFrameReady);
    }
}

void DhakshaTargetTracker::_detectFrameReady()
{
    if (!_detectGrabResult) {
        return;
    }
    const QImage picture = _detectGrabResult->image();
    _detectGrabResult.reset();
    if (!_detecting || picture.isNull() || _detectWatcher.isRunning()) {
        return;
    }
    const QVector<bool> enabled = DhakshaCameraManager::instance()->detectionEnabledFlags();
    DhakshaObjectDetector* detector = &_detector;
    _detectWatcher.setFuture(QtConcurrent::run([detector, picture, enabled]() { return detector->detect(picture, enabled); }));
}

void DhakshaTargetTracker::_detectDone()
{
    if (!_detecting) {
        return;
    }
    if (_active) {
        _relock(_detectWatcher.result());
        return;
    }
    const QStringList names = DhakshaObjectDetector::categoryNames();
    const QVector<bool> enabled = DhakshaCameraManager::instance()->detectionEnabledFlags();
    QVariantList detections;
    for (const DhakshaObjectDetector::Object& object : _detectWatcher.result()) {
        // A category unticked while the picture was being worked on is dropped
        if (object.category < 0 || object.category >= enabled.size() || !enabled.at(object.category)) {
            continue;
        }
        QVariantMap detection;
        detection[QStringLiteral("x")]      = object.rect.x();
        detection[QStringLiteral("y")]      = object.rect.y();
        detection[QStringLiteral("width")]  = object.rect.width();
        detection[QStringLiteral("height")] = object.rect.height();
        detection[QStringLiteral("label")]  = names.value(object.category);
        detection[QStringLiteral("score")]  = qRound(object.score * 100);
        detections.append(detection);
    }
    if (detections.isEmpty() && _detections.isEmpty()) {
        return;
    }
    _detections = detections;
    emit detectionsChanged();
}

// Keeps the lock on a recognised object. The first time an object of a ticked category covers the box
// well, that category becomes the target's; from then on the box is moved on to the object of that
// category that best matches it, which corrects creep and follows the target's size. A target that is
// not a recognised object is followed by its picture alone, as before.
void DhakshaTargetTracker::_relock(const QVector<DhakshaObjectDetector::Object>& objects)
{
    if (!_pendingTarget.isEmpty() || _target.isEmpty()) {
        return;
    }
    auto overlap = [this](const QRectF& box) {
        const QRectF shared = box.intersected(_target);
        if (shared.isEmpty()) {
            return 0.0;
        }
        const double sharedArea = shared.width() * shared.height();
        return sharedArea / (box.width() * box.height() + _target.width() * _target.height() - sharedArea);
    };

    const DhakshaObjectDetector::Object* best = nullptr;
    double bestOverlap = 0;
    for (const DhakshaObjectDetector::Object& object : objects) {
        if (_targetCategory >= 0 && object.category != _targetCategory) {
            continue;
        }
        const double shared = overlap(object.rect);
        if (shared > bestOverlap) {
            bestOverlap = shared;
            best = &object;
        }
    }
    if (!best) {
        return;
    }
    if (_targetCategory < 0) {
        if (bestOverlap < _learnOverlap) {
            return;
        }
        _targetCategory = best->category;
        qCDebug(DhakshaFollowLog) << "target recognised as category" << _targetCategory;
    }
    if (bestOverlap < _relockOverlap) {
        return;
    }
    // Left alone when the box already sits on the object
    const QPointF shift = best->rect.center() - _target.center();
    const double moved   = qMax(qAbs(shift.x()) / _target.width(), qAbs(shift.y()) / _target.height());
    const double resized = qMax(qAbs(best->rect.width() / _target.width() - 1), qAbs(best->rect.height() / _target.height() - 1));
    if (moved < _relockChange && resized < _relockChange) {
        return;
    }
    _pendingTarget = best->rect;
    _relocking = true;
}
