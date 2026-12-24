/****************************************************************************
 *
 * DhakshaGroundControl: owns the single active gimbal camera.
 *
 ****************************************************************************/

#include "DhakshaCameraManager.h"
#include "DhakshaNativePlayer.h"
#include "DhakshaObjectDetector.h"
#include "SiyiGimbalCamera.h"
#include "SiyiZt6GimbalCamera.h"
#include "SkydroidGimbalCamera.h"

#ifndef DHAKSHA_CAMERA_NO_QGC
#include "AppSettings.h"
#include "Fact.h"
#include "SettingsManager.h"
#include "VideoManager.h"
#include "VideoSettings.h"
#endif

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSettings>

namespace {
    const char* kSettingsGroup  = "DhakshaCamera";
    const char* kConfiguredKey  = "configured";     // set once the operator applied a camera
    const char* kVendorKey      = "vendor";
    const char* kIpKey          = "ip";
    const char* kRtspKey        = "rtspUrl";
    const char* kNightRtspKey   = "nightRtspUrl";
    const char* kVideoModeKey   = "videoMode";
    // Read by GstSourceFactory when it opens the RTSP stream: TCP only (VideoReliable), keep late packets (VideoLowDelay)
    const char* kRtspTcpKey     = "DhakshaCamera/rtspTcp";
    const char* kRtspKeepLateKey = "DhakshaCamera/rtspKeepLate";
    // Day address saved by builds before the Skydroid's real one (port 554 stream=1) was known
    const char* kOldSkydroidRtsp = "rtsp://192.168.144.108:554/stream=0";
    const char* kGimbalSpeedKey = "DhakshaCamera/gimbalMaxSpeed";
    const char* kGimbalControlsKey = "DhakshaCamera/gimbalControlsShown";
    const char* kCrosshairKey   = "DhakshaCamera/crosshairShown";
    const char* kAiFollowKey    = "DhakshaCamera/aiFollowEnabled";
    const char* kDetectionKey   = "DhakshaCamera/detectionCategories";
    const char* kThermalPaletteKey = "DhakshaCamera/thermalPalette";
    const char* kZt6ThermalPaletteKey = "DhakshaCamera/thermalPaletteZt6";
    // Renamed from "pipCamera" so every install starts with the map in the box: a second camera stream
    // shares the radio link and the decoder with the main one, so it only plays when the pilot asks
    const char* kPipCameraKey   = "pipCameraOn";
    const char* kNativeVideoKey = "nativeVideo";
    const char* kNativeTransportKey = "nativeTransport";

    QString vendorKey(int vendor)
    {
        return QStringLiteral("vendor%1").arg(vendor);
    }
}

DhakshaCameraManager* DhakshaCameraManager::instance()
{
    static DhakshaCameraManager* manager = new DhakshaCameraManager();
    return manager;
}

DhakshaCameraManager* DhakshaCameraManager::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine)
{
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    DhakshaCameraManager* manager = instance();
    QJSEngine::setObjectOwnership(manager, QJSEngine::CppOwnership);
    return manager;
}

DhakshaCameraManager::DhakshaCameraManager(QObject* parent)
    : QObject(parent)
{
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    // The fleet flies the Skydroid camera, so a fresh install (or one whose settings were wiped by
    // reinstalling) starts with it; a vendor the operator applied is used as saved
    _vendor = VendorSkydroid;
    if (settings.value(kConfiguredKey, false).toBool()) {
        // Skydroid, ZR10 and ZT6; a camera type an earlier build saved (ViewPro, ZR10 over MAVLink) becomes Skydroid
        const int saved = settings.value(kVendorKey, VendorSkydroid).toInt();
        _vendor = (saved == VendorZr10 || saved == VendorZt6) ? saved : VendorSkydroid;
    }
    // Object categories for AI follow; a fresh install starts with people and road vehicles (the first five)
    _detectionEnabled.fill(false, DhakshaObjectDetector::categoryCount());
    const QStringList savedCategories = QSettings().value(kDetectionKey, QStringLiteral("0,1,2,3,4")).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& saved : savedCategories) {
        const int category = saved.toInt();
        if (category >= 0 && category < _detectionEnabled.size()) {
            _detectionEnabled[category] = true;
        }
    }
    _pipCamera = settings.value(kPipCameraKey, false).toBool();
    _nativeVideo = settings.value(kNativeVideoKey, true).toBool();
    _nativeTransport = settings.value(kNativeTransportKey, NativeTransportTcp).toInt() == NativeTransportUdp
                           ? NativeTransportUdp : NativeTransportTcp;
    settings.endGroup();
    _loadVendorSettings();
}

QStringList DhakshaCameraManager::vendorNames() const
{
    return { tr("None"), QStringLiteral("Skydroid"), QStringLiteral("ZR10"), QStringLiteral("ZT6") };
}

QString DhakshaCameraManager::defaultCameraIp(int vendor)
{
    switch (vendor) {
    case VendorSkydroid:    return QStringLiteral("192.168.144.108");
    case VendorZr10:        return QStringLiteral("192.168.144.25");
    case VendorZt6:         return QStringLiteral("192.168.144.25");
    default:                return QString();
    }
}

QString DhakshaCameraManager::defaultRtspUrl(int vendor)
{
    switch (vendor) {
    case VendorSkydroid:    return QStringLiteral("rtsp://192.168.144.108:554/stream=1");
    case VendorZr10:        return QStringLiteral("rtsp://192.168.144.25:8554/main.264");
    // Main stream: the zoom camera, once SiyiZt6GimbalCamera set the stitching mode
    case VendorZt6:         return QStringLiteral("rtsp://192.168.144.25:8554/video1");
    default:                return QString();
    }
}

QString DhakshaCameraManager::defaultNightRtspUrl(int vendor)
{
    switch (vendor) {
    case VendorSkydroid:    return QStringLiteral("rtsp://192.168.144.108:555/stream=2");
    // Sub stream: the thermal camera
    case VendorZt6:         return QStringLiteral("rtsp://192.168.144.25:8554/video2");
    default:                return QString();
    }
}

void DhakshaCameraManager::_loadVendorSettings()
{
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    settings.beginGroup(vendorKey(_vendor));
    _loadingVendorSettings = true;
    setCameraIp(settings.value(kIpKey, defaultCameraIp(_vendor)).toString());
    _loadingVendorSettings = false;
    QString rtspUrl = settings.value(kRtspKey, defaultRtspUrl(_vendor)).toString();
    if (_vendor == VendorSkydroid && rtspUrl == QLatin1String(kOldSkydroidRtsp)) {
        rtspUrl = defaultRtspUrl(_vendor);
    }
    setRtspUrl(rtspUrl);
    setNightRtspUrl(settings.value(kNightRtspKey, defaultNightRtspUrl(_vendor)).toString());
    setVideoMode(settings.value(kVideoModeKey, defaultVideoMode(_vendor)).toInt());
}

void DhakshaCameraManager::_saveSettings()
{
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    settings.setValue(kConfiguredKey, true);
    settings.setValue(kVendorKey, _vendor);
    settings.beginGroup(vendorKey(_vendor));
    settings.setValue(kIpKey, _cameraIp);
    settings.setValue(kRtspKey, _rtspUrl);
    settings.setValue(kNightRtspKey, _nightRtspUrl);
    settings.setValue(kVideoModeKey, _videoMode);
}

void DhakshaCameraManager::setVendor(int vendor)
{
    vendor = qBound(0, vendor, VendorCount - 1);
    if (vendor != _vendor) {
        _vendor = vendor;
        emit vendorChanged();
        emit pipAvailableChanged();
        emit thermalPaletteChanged();
        _loadVendorSettings();
    }
}

void DhakshaCameraManager::setCameraIp(const QString& cameraIp)
{
    const QString trimmed = cameraIp.trimmed();
    if (trimmed != _cameraIp) {
        _cameraIp = trimmed;
        emit cameraIpChanged();
        if (!_loadingVendorSettings && _vendor != VendorNone && !trimmed.isEmpty()) {
            QSettings settings;
            settings.beginGroup(kSettingsGroup);
            settings.beginGroup(vendorKey(_vendor));
            settings.setValue(kIpKey, trimmed);
        }
    }
}

void DhakshaCameraManager::setRtspUrl(const QString& rtspUrl)
{
    const QString trimmed = rtspUrl.trimmed();
    if (trimmed != _rtspUrl) {
        _rtspUrl = trimmed;
        emit rtspUrlChanged();
        emit pipAvailableChanged();
    }
}

void DhakshaCameraManager::setNightRtspUrl(const QString& rtspUrl)
{
    const QString trimmed = rtspUrl.trimmed();
    if (trimmed != _nightRtspUrl) {
        _nightRtspUrl = trimmed;
        emit nightRtspUrlChanged();
        emit pipAvailableChanged();
    }
}

int DhakshaCameraManager::skydroidGimbalStyle() const
{
    return QSettings().value(SkydroidGimbalCamera::kGimbalStyleKey, SkydroidGimbalCamera::kDefaultGimbalStyle).toInt();
}

void DhakshaCameraManager::setSkydroidGimbalStyle(int style)
{
    if (style != skydroidGimbalStyle()) {
        QSettings().setValue(SkydroidGimbalCamera::kGimbalStyleKey, style);
        emit skydroidGimbalStyleChanged();
    }
}

int DhakshaCameraManager::defaultVideoMode(int vendor)
{
    // The ZR10 over the SIYI link froze with QGC's 17 ms buffer; Skydroid plays well with it. The ZT6 uses
    // the same SIYI link as the ZR10
    return (vendor == VendorZr10 || vendor == VendorZt6) ? VideoSmooth : VideoLowDelay;
}

void DhakshaCameraManager::setVideoMode(int mode)
{
    mode = qBound(static_cast<int>(VideoLowDelay), mode, static_cast<int>(VideoReliable));
    if (mode != _videoMode) {
        _videoMode = mode;
        emit videoModeChanged();
    }
}

int DhakshaCameraManager::gimbalMaxSpeed() const
{
    return qBound(kMinGimbalSpeed, QSettings().value(kGimbalSpeedKey, kMaxGimbalSpeed).toInt(), kMaxGimbalSpeed);
}

void DhakshaCameraManager::setGimbalMaxSpeed(int degreesPerSecond)
{
    degreesPerSecond = qBound(kMinGimbalSpeed, degreesPerSecond, kMaxGimbalSpeed);
    if (degreesPerSecond != gimbalMaxSpeed()) {
        QSettings().setValue(kGimbalSpeedKey, degreesPerSecond);
        emit gimbalMaxSpeedChanged();
    }
}

bool DhakshaCameraManager::crosshairShown() const
{
    return QSettings().value(kCrosshairKey, true).toBool();
}

void DhakshaCameraManager::setCrosshairShown(bool shown)
{
    if (shown != crosshairShown()) {
        QSettings().setValue(kCrosshairKey, shown);
        emit crosshairShownChanged();
    }
}

bool DhakshaCameraManager::detectionSupported()
{
    return DhakshaObjectDetector::supported();
}

QStringList DhakshaCameraManager::detectionCategories()
{
    return DhakshaObjectDetector::categoryNames();
}

QVariantList DhakshaCameraManager::detectionEnabled() const
{
    QVariantList enabled;
    for (const bool category : _detectionEnabled) {
        enabled.append(category);
    }
    return enabled;
}

void DhakshaCameraManager::setDetectionCategory(int category, bool enabled)
{
    if (category < 0 || category >= _detectionEnabled.size() || _detectionEnabled.at(category) == enabled) {
        return;
    }
    _detectionEnabled[category] = enabled;
    _saveDetectionCategories();
}

void DhakshaCameraManager::setAllDetectionCategories(bool enabled)
{
    if (_detectionEnabled.count(enabled) == _detectionEnabled.size()) {
        return;
    }
    _detectionEnabled.fill(enabled);
    _saveDetectionCategories();
}

void DhakshaCameraManager::_saveDetectionCategories()
{
    QStringList saved;
    for (int category = 0; category < _detectionEnabled.size(); category++) {
        if (_detectionEnabled.at(category)) {
            saved.append(QString::number(category));
        }
    }
    QSettings().setValue(kDetectionKey, saved.join(QLatin1Char(',')));
    emit detectionEnabledChanged();
}

bool DhakshaCameraManager::aiFollowEnabled() const
{
    return QSettings().value(kAiFollowKey, false).toBool();
}

void DhakshaCameraManager::setAiFollowEnabled(bool enabled)
{
    if (enabled != aiFollowEnabled()) {
        QSettings().setValue(kAiFollowKey, enabled);
        if (!enabled) {
            stopAiFollow();
        }
        emit aiFollowEnabledChanged();
    }
}

void DhakshaCameraManager::setAiFollowActive(bool active)
{
    if (active != _aiFollowActive) {
        _aiFollowActive = active;
        emit aiFollowActiveChanged();
    }
}

void DhakshaCameraManager::stopAiFollow()
{
    if (_aiFollowActive) {
        emit aiFollowStopRequested();
    }
}

bool DhakshaCameraManager::gimbalControlsShown() const
{
    return QSettings().value(kGimbalControlsKey, true).toBool();
}

void DhakshaCameraManager::setGimbalControlsShown(bool shown)
{
    if (shown != gimbalControlsShown()) {
        QSettings().setValue(kGimbalControlsKey, shown);
        emit gimbalControlsShownChanged();
    }
}

QStringList DhakshaCameraManager::thermalPaletteNames() const
{
    if (_vendor == VendorZt6) {
        return SiyiZt6GimbalCamera::paletteNames();
    }
    // In the order of the camera's palette numbers (Topotek IMG command 00..07)
    return { tr("White hot"), tr("Black hot"), tr("Ironbow"), tr("Rainbow"),
             tr("Glowbow"), tr("Autumn"), tr("Winter"), tr("Hot metal") };
}

QString DhakshaCameraManager::_thermalPaletteKey() const
{
    return QLatin1String(_vendor == VendorZt6 ? kZt6ThermalPaletteKey : kThermalPaletteKey);
}

int DhakshaCameraManager::thermalPalette() const
{
    const int palette = QSettings().value(_thermalPaletteKey(), 0).toInt();
    return (palette >= 0 && palette < thermalPaletteNames().size()) ? palette : 0;
}

void DhakshaCameraManager::setThermalPalette(int palette)
{
    if (palette < 0 || palette >= thermalPaletteNames().size()) {
        return;
    }
    QSettings().setValue(_thermalPaletteKey(), palette);
    emit thermalPaletteChanged();
    // Sent even when unchanged, so choosing it again fixes a camera that was changed elsewhere
    if (_camera) {
        _camera->setThermalPalette(palette);
    }
}

void DhakshaCameraManager::restoreVendorDefaults()
{
    setCameraIp(defaultCameraIp(_vendor));
    setRtspUrl(defaultRtspUrl(_vendor));
    setNightRtspUrl(defaultNightRtspUrl(_vendor));
}

void DhakshaCameraManager::toggleNightView()
{
    if (_vendor == VendorNone || (!_nightView && _nightRtspUrl.isEmpty())) {
        return;
    }
    _nightView = !_nightView;
    emit nightViewChanged();
    _showVideo(_nightView ? _nightRtspUrl : _rtspUrl);
    _updatePipVideo();
}

bool DhakshaCameraManager::pipAvailable() const
{
    return _vendor != VendorNone && !_nightRtspUrl.isEmpty() && !_rtspUrl.isEmpty();
}

void DhakshaCameraManager::setPipCamera(bool camera)
{
    if (camera != _pipCamera) {
        _pipCamera = camera;
        QSettings settings;
        settings.beginGroup(kSettingsGroup);
        settings.setValue(kPipCameraKey, camera);
        emit pipCameraChanged();
        _updatePipVideo();
    }
}

void DhakshaCameraManager::setPipBoxShown(bool shown)
{
    if (shown != _pipBoxShown) {
        _pipBoxShown = shown;
        emit pipBoxShownChanged();
        _updatePipVideo();
    }
}

void DhakshaCameraManager::setSplitView(bool split)
{
    split = split && pipAvailable();
    if (split != _splitView) {
        _splitView = split;
        emit splitViewChanged();
        _updatePipVideo();
    }
}

void DhakshaCameraManager::setVideoItem(QQuickItem* item)
{
    if (item != _videoItem) {
        _videoItem = item;
        emit videoItemChanged();
    }
}

// ---------------------------------------------------------------------------- Saved frames

QString DhakshaCameraManager::_photoFolder() const
{
#ifndef DHAKSHA_CAMERA_NO_QGC
    const QString folder = SettingsManager::instance()->appSettings()->photoSavePath();
#else
    const QString folder;
#endif
    return folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : folder;
}

void DhakshaCameraManager::refreshPhotos()
{
    QStringList files;
    const QDir folder(_photoFolder());
    const QFileInfoList found = folder.entryInfoList({ QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png") },
                                                      QDir::Files, QDir::Time);
    for (const QFileInfo& file : found) {
        files.append(QUrl::fromLocalFile(file.absoluteFilePath()).toString());
    }
    if (files != _photoFiles) {
        _photoFiles = files;
        emit photoFilesChanged();
    }
}

QString DhakshaCameraManager::defaultPhotoName() const
{
    return QStringLiteral("DHK_") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
}

QUrl DhakshaCameraManager::photoFileUrl(const QString& name) const
{
    const QString base = _cleanFileName(name);
    QDir folder(_photoFolder());
    folder.mkpath(QStringLiteral("."));
    QString file = base + QStringLiteral(".jpg");
    for (int copy = 2; folder.exists(file); copy++) {
        file = QStringLiteral("%1 (%2).jpg").arg(base).arg(copy);
    }
    return QUrl::fromLocalFile(folder.absoluteFilePath(file));
}

QString DhakshaCameraManager::_cleanFileName(const QString& name) const
{
    // Only characters every file system takes; an empty name gets the date and time
    static const QRegularExpression unsafe(QStringLiteral("[^A-Za-z0-9 _.()-]"));
    QString base = name.trimmed();
    base.remove(unsafe);
    while (base.endsWith(QLatin1Char('.'))) {
        base.chop(1);
    }
    for (const QString& extension : { QStringLiteral(".jpg"), QStringLiteral(".jpeg"), QStringLiteral(".png") }) {
        if (base.endsWith(extension, Qt::CaseInsensitive)) {
            base.chop(extension.size());
        }
    }
    return base.isEmpty() ? defaultPhotoName() : base;
}

QString DhakshaCameraManager::videoFileBase(const QString& name) const
{
    QDir folder(_photoFolder());
    folder.mkpath(QStringLiteral("."));
    return folder.absoluteFilePath(_cleanFileName(name));
}

void DhakshaCameraManager::_updatePipVideo()
{
    // The box shows whichever camera is not on the main screen. The second stream stops with the map in
    // the box or the box hidden, so the radio and the decoder only carry it while it is on screen. Side by
    // side, it is on screen whatever the box shows
    const QString url = (_splitView || (_pipCamera && _pipBoxShown)) && pipAvailable() ? (_nightView ? _rtspUrl : _nightRtspUrl) : QString();
#ifndef DHAKSHA_CAMERA_NO_QGC
    VideoManager::instance()->setSecondaryRtspUrl(url);
#else
    Q_UNUSED(url)
#endif
}

void DhakshaCameraManager::apply()
{
    _saveSettings();
    start();
}

void DhakshaCameraManager::start()
{
    _createCamera();
    if (_splitView && !pipAvailable()) {
        setSplitView(false);
    }
    _applyVideoMode();
    _applyNativeVideo();
    _startVideoStream();
    _updatePipVideo();
    emit videoRestartRequested();
}

bool DhakshaCameraManager::nativeVideoSupported()
{
    return DhakshaNativePlayer::supported();
}

bool DhakshaCameraManager::nativeVideoActive() const
{
    return nativeVideoSupported() && _nativeVideo && (_vendor != VendorNone);
}

void DhakshaCameraManager::setNativeVideo(bool native)
{
    if (native != _nativeVideo) {
        _nativeVideo = native;
        QSettings settings;
        settings.beginGroup(kSettingsGroup);
        settings.setValue(kNativeVideoKey, native);
        _applyNativeVideo();
    }
}

void DhakshaCameraManager::setNativeTransport(int transport)
{
    transport = transport == NativeTransportUdp ? NativeTransportUdp : NativeTransportTcp;
    if (transport != _nativeTransport) {
        _nativeTransport = transport;
        QSettings settings;
        settings.beginGroup(kSettingsGroup);
        settings.setValue(kNativeTransportKey, transport);
        emit nativeTransportChanged();
    }
}

void DhakshaCameraManager::_applyNativeVideo()
{
#ifndef DHAKSHA_CAMERA_NO_QGC
    VideoManager::instance()->setMainVideoExternal(nativeVideoActive());
#endif
    emit nativeVideoChanged();
}

void DhakshaCameraManager::setNativeVideoStatus(const QString& status)
{
    if (status != _nativeVideoStatus) {
        _nativeVideoStatus = status;
        emit nativeVideoStatusChanged();
    }
}

void DhakshaCameraManager::_createCamera()
{
    if (_camera) {
        _camera->deleteLater();
        _camera = nullptr;
    }

    switch (_vendor) {
    case VendorSkydroid:
        _camera = new SkydroidGimbalCamera(_cameraIp, _rtspUrl, this);
        break;
    case VendorZr10:
        _camera = new SiyiGimbalCamera(_cameraIp, _rtspUrl, this);
        break;
    case VendorZt6:
        _camera = new SiyiZt6GimbalCamera(_cameraIp, _rtspUrl, this);
        break;
    default:
        break;
    }
    if (_camera && _camera->thermalPaletteSupported()) {
        // The saved night palette, each time the camera (re)connects, e.g. after it was powered off
        connect(_camera, &DhakshaGimbalCamera::connectedChanged, this, [this, camera = _camera]() {
            if (camera == _camera && camera->connected()) {
                camera->setThermalPalette(thermalPalette());
            }
        });
    }
    emit cameraChanged();
}

void DhakshaCameraManager::_startVideoStream()
{
    if (_nightView) {
        _nightView = false;
        emit nightViewChanged();
    }
    if (_vendor != VendorNone) {
        _showVideo(_rtspUrl);
    }
}

void DhakshaCameraManager::_showVideo(const QString& rtspUrl)
{
    if (!rtspUrl.isEmpty() && (rtspUrl != _mainVideoUrl)) {
        _mainVideoUrl = rtspUrl;
        emit mainVideoUrlChanged();
    }
#ifndef DHAKSHA_CAMERA_NO_QGC
    if (rtspUrl.isEmpty()) {
        return;
    }
    VideoSettings* videoSettings = SettingsManager::instance()->videoSettings();
    videoSettings->rtspUrl()->setRawValue(rtspUrl);
    videoSettings->videoSource()->setRawValue(VideoSettings::videoSourceRTSP);
#else
    Q_UNUSED(rtspUrl)
#endif
}

void DhakshaCameraManager::_applyVideoMode()
{
    // Only the Standard player uses the video mode; the fast player keeps no buffer at all
    // QGC restarts the stream itself when these settings change
    const bool tcp = _videoMode == VideoReliable;
    QSettings settings;
    settings.setValue(kRtspTcpKey, tcp);
    // Low delay shows late video instead of dropping it, as in 4.2: a dropped packet breaks the picture
    // (smears, blocks) until the camera's next key frame
    settings.setValue(kRtspKeepLateKey, _videoMode == VideoLowDelay);
#ifndef DHAKSHA_CAMERA_NO_QGC
    VideoSettings* videoSettings = SettingsManager::instance()->videoSettings();
    // Low delay holds packets 17 ms at most, as the 4.2 build did; otherwise it kept whatever buffer an earlier mode set
    const uint latencyMs = _videoMode == VideoSmooth ? 150 : _videoMode == VideoReliable ? 100 : 17;
    videoSettings->lowLatencyMode()->setRawValue(_videoMode == VideoLowDelay);
    videoSettings->rtpJitterLatencyMs()->setRawValue(latencyMs);
#endif
}
