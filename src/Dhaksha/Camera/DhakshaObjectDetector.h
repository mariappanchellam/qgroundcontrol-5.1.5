/****************************************************************************
 *
 * DhakshaGroundControl: object recognition for AI follow.
 *
 * Finds objects of the categories the operator ticked in a picture of the video, so a
 * recognised object can be picked for following with one touch. The model is NanoDet-m
 * (COCO classes) run with ncnn; both are built in only when ncnn is available at build
 * time (DHAKSHA_NCNN). Without it supported() is false and nothing is offered.
 *
 ****************************************************************************/

#pragma once

#include <QByteArray>
#include <QImage>
#include <QRectF>
#include <QStringList>
#include <QVector>

#ifdef DHAKSHA_NCNN
namespace ncnn { class Net; }
#endif

class DhakshaObjectDetector
{
public:
    DhakshaObjectDetector();
    ~DhakshaObjectDetector();

    struct Object {
        int     category = 0;   ///< Index into categoryNames()
        float   score    = 0;   ///< 0..1
        QRectF  rect;           ///< 0..1 of the picture
    };

    /// The model is built into this app
    static bool supported();

    /// Categories offered to the operator: the model's own classes that matter from a drone
    static QStringList categoryNames();
    static int categoryCount();

    /// Objects of the enabled categories in the picture, best first. enabled has one entry per category.
    QVector<Object> detect(const QImage& picture, const QVector<bool>& enabled);

private:
    bool _load();

#ifdef DHAKSHA_NCNN
    ncnn::Net*  _net = nullptr;
    QByteArray  _weights;       ///< The net reads its weights from here, so it must stay alive
#endif
    bool        _loadTried = false;
    bool        _loaded    = false;
};
