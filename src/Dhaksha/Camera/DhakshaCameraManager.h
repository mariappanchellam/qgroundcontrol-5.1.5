/****************************************************************************
 *
 * DhakshaGroundControl: owns the single active gimbal camera.
 *
 * The operator picks the camera (Skydroid or SIYI ZR10) plus its IP and
 * RTSP URL once; the choice is stored when applied and, on every start-up,
 * the manager creates the matching DhakshaGimbalCamera and points QGC's video
 * stream at the camera's RTSP URL so video starts automatically. Until a
 * camera has been applied the vendor is None and QGC's own video settings are
 * left untouched.
 *
 ****************************************************************************/

#pragma once

#include "DhakshaGimbalCamera.h"

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVector>
#include <QtQmlIntegration/QtQmlIntegration>

class QQmlEngine;
class QJSEngine;

class DhakshaCameraManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum Vendor {
        VendorNone = 0,
        VendorSkydroid,
        VendorZr10,             ///< SIYI ZR10 on the RC's Ethernet, SIYI's own protocol
        VendorZt6,              ///< SIYI ZT6 zoom + thermal on the RC's Ethernet, SIYI's own protocol
        VendorCount
    };
    Q_ENUM(Vendor)

    /// How the RTSP video is received
    enum VideoMode {
        VideoLowDelay = 0,      ///< QGC's Low Latency Mode with a 17 ms buffer; late packets are kept
        VideoSmooth,            ///< 150 ms jitter buffer that absorbs radio jitter; older video is dropped
        VideoReliable,          ///< TCP only, 100 ms buffer: nothing lost, a little more delay when the link is poor
    };
    Q_ENUM(VideoMode)

    /// How the fast player receives RTP from the camera
    enum NativeTransport {
        NativeTransportTcp = 0, ///< Interleaved on the RTSP connection: nothing lost, the camera makers' default
        NativeTransportUdp,
    };
    Q_ENUM(NativeTransport)

    Q_PROPERTY(QStringList          vendorNames READ vendorNames                    CONSTANT)
    Q_PROPERTY(int                  vendor      READ vendor     WRITE setVendor     NOTIFY vendorChanged)
    Q_PROPERTY(QString              cameraIp    READ cameraIp   WRITE setCameraIp   NOTIFY cameraIpChanged)
    Q_PROPERTY(QString              rtspUrl     READ rtspUrl    WRITE setRtspUrl    NOTIFY rtspUrlChanged)
    Q_PROPERTY(QString              nightRtspUrl READ nightRtspUrl WRITE setNightRtspUrl NOTIFY nightRtspUrlChanged)   ///< Thermal camera; empty when there is none
    Q_PROPERTY(bool                 nightView   READ nightView                      NOTIFY nightViewChanged)    ///< Night video on screen
    Q_PROPERTY(bool     pipAvailable    READ pipAvailable                       NOTIFY pipAvailableChanged)     ///< The camera has a second (night / day) stream for the PiP box
    Q_PROPERTY(bool     pipCamera       READ pipCamera      WRITE setPipCamera  NOTIFY pipCameraChanged)        ///< PiP box shows the other camera (true) or the map (false)
    Q_PROPERTY(bool     pipBoxShown     READ pipBoxShown    WRITE setPipBoxShown NOTIFY pipBoxShownChanged)     ///< The PiP box is on screen; the second stream only plays while it is
    Q_PROPERTY(int  skydroidGimbalStyle READ skydroidGimbalStyle WRITE setSkydroidGimbalStyle NOTIFY skydroidGimbalStyleChanged) ///< 0 YPR (C13), 1 GSY/GSP (C10); used from the next apply()
    Q_PROPERTY(DhakshaGimbalCamera* camera      READ camera                         NOTIFY cameraChanged)
    Q_PROPERTY(int  gimbalMaxSpeed  READ gimbalMaxSpeed WRITE setGimbalMaxSpeed NOTIFY gimbalMaxSpeedChanged)  ///< Degrees per second at full joystick, 10..60
    Q_PROPERTY(bool gimbalControlsShown READ gimbalControlsShown WRITE setGimbalControlsShown NOTIFY gimbalControlsShownChanged) ///< Joystick, centre and tilt-down buttons on the Fly View, saved
    Q_PROPERTY(bool splitView       READ splitView      WRITE setSplitView      NOTIFY splitViewChanged)       ///< Day and night video side by side on the main screen
    Q_PROPERTY(QQuickItem* videoItem READ videoItem     WRITE setVideoItem      NOTIFY videoItemChanged)       ///< The item showing the main video, for saving a frame
    Q_PROPERTY(QStringList photoFiles READ photoFiles                           NOTIFY photoFilesChanged)      ///< Saved frames as file URLs, newest first
    Q_PROPERTY(bool crosshairShown  READ crosshairShown WRITE setCrosshairShown NOTIFY crosshairShownChanged)   ///< Green crosshair at the centre of the video, saved
    Q_PROPERTY(bool aiFollowEnabled READ aiFollowEnabled WRITE setAiFollowEnabled NOTIFY aiFollowEnabledChanged)   ///< Operator may box a target on the video for the gimbal to follow
    Q_PROPERTY(bool aiFollowActive  READ aiFollowActive                           NOTIFY aiFollowActiveChanged)    ///< A target is being followed now
    Q_PROPERTY(bool         detectionSupported  READ detectionSupported     CONSTANT)                           ///< Object recognition is built into this app
    Q_PROPERTY(QStringList  detectionCategories READ detectionCategories    CONSTANT)                           ///< Object categories the model recognises
    Q_PROPERTY(QVariantList detectionEnabled    READ detectionEnabled       NOTIFY detectionEnabledChanged)     ///< One bool per category, saved
    Q_PROPERTY(int          detectionEnabledCount READ detectionEnabledCount NOTIFY detectionEnabledChanged)
    Q_PROPERTY(QStringList thermalPaletteNames READ thermalPaletteNames NOTIFY vendorChanged)   ///< The selected camera's night palettes
    Q_PROPERTY(int  thermalPalette  READ thermalPalette WRITE setThermalPalette NOTIFY thermalPaletteChanged)  ///< Night camera palette, saved; sent when chosen and when the camera connects
    Q_PROPERTY(int  videoMode       READ videoMode      WRITE setVideoMode      NOTIFY videoModeChanged)       ///< VideoMode, saved per camera; used from the next apply()
    Q_PROPERTY(bool nativeVideoSupported READ nativeVideoSupported CONSTANT)                                    ///< The fast player works on this platform (Android)
    Q_PROPERTY(bool nativeVideo     READ nativeVideo    WRITE setNativeVideo    NOTIFY nativeVideoChanged)     ///< Fast player chosen in the settings, saved
    Q_PROPERTY(bool nativeVideoActive READ nativeVideoActive                    NOTIFY nativeVideoChanged)     ///< The Fly View plays the main camera with the fast player
    Q_PROPERTY(QString mainVideoUrl READ mainVideoUrl                           NOTIFY mainVideoUrlChanged)    ///< Camera stream on the main screen (day or night)
    Q_PROPERTY(int  nativeTransport READ nativeTransport WRITE setNativeTransport NOTIFY nativeTransportChanged) ///< NativeTransport, saved; the fast player reconnects when it changes
    Q_PROPERTY(bool nativeTcp       READ nativeTcp                              NOTIFY nativeTransportChanged)
    Q_PROPERTY(QString nativeVideoStatus READ nativeVideoStatus WRITE setNativeVideoStatus NOTIFY nativeVideoStatusChanged) ///< What the fast player receives, set by the Fly View

    static DhakshaCameraManager* instance();
    static DhakshaCameraManager* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    QStringList             vendorNames () const;
    int                     vendor      () const { return _vendor; }
    QString                 cameraIp    () const { return _cameraIp; }
    QString                 rtspUrl     () const { return _rtspUrl; }
    QString                 nightRtspUrl() const { return _nightRtspUrl; }
    bool                    nightView   () const { return _nightView; }
    bool                    pipAvailable() const;
    bool                    pipCamera   () const { return _pipCamera; }
    void                    setPipCamera(bool camera);
    bool                    pipBoxShown () const { return _pipBoxShown; }
    void                    setPipBoxShown(bool shown);
    int                     skydroidGimbalStyle() const;
    void                    setSkydroidGimbalStyle(int style);
    int                     videoMode() const { return _videoMode; }
    void                    setVideoMode(int mode);
    static bool             nativeVideoSupported();
    bool                    nativeVideo () const { return _nativeVideo; }
    void                    setNativeVideo(bool native);
    bool                    nativeVideoActive() const;
    QString                 mainVideoUrl() const { return _mainVideoUrl; }
    int                     nativeTransport() const { return _nativeTransport; }
    void                    setNativeTransport(int transport);
    bool                    nativeTcp() const { return _nativeTransport == NativeTransportTcp; }
    QString                 nativeVideoStatus() const { return _nativeVideoStatus; }
    void                    setNativeVideoStatus(const QString& status);
    static int              defaultVideoMode(int vendor);
    int                     gimbalMaxSpeed() const;
    void                    setGimbalMaxSpeed(int degreesPerSecond);
    bool                    gimbalControlsShown() const;
    void                    setGimbalControlsShown(bool shown);
    bool                    splitView() const { return _splitView; }
    void                    setSplitView(bool split);
    QQuickItem*             videoItem() const { return _videoItem; }
    void                    setVideoItem(QQuickItem* item);
    QStringList             photoFiles() const { return _photoFiles; }
    /// Reads the folder of saved frames again
    Q_INVOKABLE void        refreshPhotos();
    /// A name for the next saved frame, from the date and time
    Q_INVOKABLE QString     defaultPhotoName() const;
    /// Where a frame with this name is saved: the name is cleaned, given .jpg and kept from overwriting a file
    Q_INVOKABLE QUrl        photoFileUrl(const QString& name) const;
    /// Where a video with this name is recorded: in the same folder as the saved frames, without the
    /// file extension, which the recorder adds
    Q_INVOKABLE QString     videoFileBase(const QString& name) const;
    bool                    crosshairShown() const;
    void                    setCrosshairShown(bool shown);
    bool                    aiFollowEnabled() const;
    void                    setAiFollowEnabled(bool enabled);
    bool                    aiFollowActive() const { return _aiFollowActive; }
    void                    setAiFollowActive(bool active);   ///< Set by the tracker
    static bool             detectionSupported();
    static QStringList      detectionCategories();
    QVariantList            detectionEnabled() const;
    int                     detectionEnabledCount() const { return _detectionEnabled.count(true); }
    QVector<bool>           detectionEnabledFlags() const { return _detectionEnabled; }
    Q_INVOKABLE void        setDetectionCategory(int category, bool enabled);
    Q_INVOKABLE void        setAllDetectionCategories(bool enabled);
    QStringList             thermalPaletteNames() const;
    int                     thermalPalette() const;
    void                    setThermalPalette(int palette);
    static constexpr int    kMinGimbalSpeed = 10;
    static constexpr int    kMaxGimbalSpeed = 60;
    DhakshaGimbalCamera*    camera      () const { return _camera; }

    /// Changing the vendor loads that vendor's saved IP / RTSP URL; call apply() to use them.
    void setVendor      (int vendor);
    /// Saved for this vendor at once, so the next start uses the last IP entered even without apply()
    void setCameraIp    (const QString& cameraIp);
    void setRtspUrl     (const QString& rtspUrl);
    void setNightRtspUrl(const QString& rtspUrl);

    /// Switches the video on screen between the day and the night (thermal) stream; apply() goes back to day.
    Q_INVOKABLE void toggleNightView();

    /// The operator takes the gimbal by hand: a follow in progress ends
    Q_INVOKABLE void stopAiFollow();

    /// Saves the settings, (re)creates the camera instance and starts its RTSP video stream.
    Q_INVOKABLE void apply();

    /// Start-up: same as apply() with the stored settings, without saving them.
    void start();

    /// Restores the selected vendor's default IP and RTSP URL (not saved until apply()).
    Q_INVOKABLE void restoreVendorDefaults();

    static QString defaultCameraIp  (int vendor);
    static QString defaultRtspUrl   (int vendor);
    static QString defaultNightRtspUrl(int vendor);

signals:
    void vendorChanged  ();
    void cameraIpChanged();
    void rtspUrlChanged ();
    void nightRtspUrlChanged();
    void nightViewChanged();
    void pipAvailableChanged();
    void pipCameraChanged();
    void pipBoxShownChanged();
    void skydroidGimbalStyleChanged();
    void gimbalMaxSpeedChanged();
    void gimbalControlsShownChanged();
    void crosshairShownChanged();
    void splitViewChanged();
    void videoItemChanged();
    void photoFilesChanged();
    void aiFollowEnabledChanged();
    void aiFollowActiveChanged();
    void aiFollowStopRequested();   ///< The tracker stops following
    void detectionEnabledChanged();
    void thermalPaletteChanged();
    void videoModeChanged();
    void cameraChanged  ();
    void nativeVideoChanged();
    void mainVideoUrlChanged();
    void nativeTransportChanged();
    void nativeVideoStatusChanged();
    /// apply(): the fast player reconnects to the camera
    void videoRestartRequested();

private:
    explicit DhakshaCameraManager(QObject* parent = nullptr);

    void _loadVendorSettings    ();
    /// Where the selected camera's night palette is saved; each camera has its own palette list
    QString _thermalPaletteKey  () const;
    void _saveDetectionCategories();
    QString _photoFolder        () const;
    QString _cleanFileName      (const QString& name) const;
    void _saveSettings          ();
    void _createCamera          ();
    void _applyNativeVideo      ();
    void _startVideoStream      ();
    void _showVideo             (const QString& rtspUrl);
    void _applyVideoMode        ();
    void _updatePipVideo        ();

    int                     _vendor     = VendorNone;
    QString                 _cameraIp;
    QString                 _rtspUrl;
    QString                 _nightRtspUrl;
    int                     _videoMode  = VideoLowDelay;
    bool                    _nightView  = false;
    bool                    _pipCamera  = false;
    bool                    _pipBoxShown = false;
    bool                    _nativeVideo = true;
    bool                    _loadingVendorSettings = false;
    QString                 _mainVideoUrl;
    int                     _nativeTransport = NativeTransportTcp;
    QString                 _nativeVideoStatus;
    DhakshaGimbalCamera*    _camera     = nullptr;
    bool                    _aiFollowActive = false;
    bool                    _splitView  = false;
    QPointer<QQuickItem>    _videoItem;
    QStringList             _photoFiles;
    QVector<bool>           _detectionEnabled;      ///< One entry per object category
};
