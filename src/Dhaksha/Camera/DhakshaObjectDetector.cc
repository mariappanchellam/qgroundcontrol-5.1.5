/****************************************************************************
 *
 * DhakshaGroundControl: object recognition for AI follow.
 *
 * The picture preparation and the decoding of the model's answers follow ncnn's own
 * NanoDet example (examples/nanodet.cpp, BSD 3-Clause).
 *
 ****************************************************************************/

#include "DhakshaObjectDetector.h"

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(DhakshaDetectLog, "Dhaksha.Detect")

#include <algorithm>
#include <array>
#include <cmath>

#ifdef DHAKSHA_NCNN
#include <ncnn/mat.h>
#include <ncnn/net.h>
#endif

namespace {

struct Category {
    const char* name;
    int         modelClass;     ///< The model's (COCO) class number
};

// Only classes the model was trained on. Names are shown to the operator as written here.
constexpr std::array<Category, 14> kCategories = {{
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Person"),      0 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Car"),         2 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Motorcycle"),  3 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Bus"),         5 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Truck"),       7 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Bicycle"),     1 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Boat"),        8 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Train"),       6 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Aeroplane"),   4 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Bird"),        14 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Dog"),         16 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Horse"),       17 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Sheep"),       18 },
    { QT_TRANSLATE_NOOP("DhakshaObjectDetector", "Cow"),         19 },
}};

#ifdef DHAKSHA_NCNN
constexpr int   kTargetSize     = 416;      // longer side of the picture given to the model
constexpr float kScoreThreshold = 0.40f;
constexpr float kOverlapLimit   = 0.50f;    // boxes of one category overlapping more than this are one object
constexpr int   kMaxObjects     = 12;

struct Proposal {
    float x0, y0, x1, y1;
    float score;
    int   category;
};

// One answer per grid cell: class scores, and for each box side a distribution over distances
void decode(const ncnn::Mat& scores, const ncnn::Mat& distances, int stride, int paddedWidth,
            const QVector<bool>& enabled, std::vector<Proposal>& proposals)
{
    const int gridX = paddedWidth / stride;
    if (gridX < 1) {
        return;
    }
    const int cells    = scores.h;
    const int classes  = scores.w;
    const int bins     = distances.w / 4;

    for (int cell = 0; cell < cells; cell++) {
        const float* cellScores = scores.row(cell);

        int   best = -1;
        float bestScore = kScoreThreshold;
        for (int c = 0; c < static_cast<int>(kCategories.size()); c++) {
            const int modelClass = kCategories[static_cast<size_t>(c)].modelClass;
            if (enabled.at(c) && modelClass < classes && cellScores[modelClass] >= bestScore) {
                best = c;
                bestScore = cellScores[modelClass];
            }
        }
        if (best < 0) {
            continue;
        }

        const float* cellDistances = distances.row(cell);
        float sides[4];
        for (int side = 0; side < 4; side++) {
            const float* bin = cellDistances + side * bins;
            const float highest = *std::max_element(bin, bin + bins);
            float sum = 0;
            float weighted = 0;
            for (int b = 0; b < bins; b++) {
                const float weight = std::exp(bin[b] - highest);
                sum += weight;
                weighted += weight * b;
            }
            sides[side] = weighted / sum * stride;
        }

        const float centreX = (cell % gridX + 0.5f) * stride;
        const float centreY = (cell / gridX + 0.5f) * stride;
        proposals.push_back({ centreX - sides[0], centreY - sides[1], centreX + sides[2], centreY + sides[3], bestScore, best });
    }
}

float overlap(const Proposal& a, const Proposal& b)
{
    const float width  = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
    const float height = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    if (width <= 0 || height <= 0) {
        return 0;
    }
    const float shared = width * height;
    const float total  = (a.x1 - a.x0) * (a.y1 - a.y0) + (b.x1 - b.x0) * (b.y1 - b.y0) - shared;
    return total > 0 ? shared / total : 0;
}
#endif

}  // namespace

DhakshaObjectDetector::DhakshaObjectDetector() = default;

DhakshaObjectDetector::~DhakshaObjectDetector()
{
#ifdef DHAKSHA_NCNN
    delete _net;
#endif
}

bool DhakshaObjectDetector::supported()
{
#ifdef DHAKSHA_NCNN
    return true;
#else
    return false;
#endif
}

int DhakshaObjectDetector::categoryCount()
{
    return static_cast<int>(kCategories.size());
}

QStringList DhakshaObjectDetector::categoryNames()
{
    QStringList names;
    for (const Category& category : kCategories) {
        names.append(QCoreApplication::translate("DhakshaObjectDetector", category.name));
    }
    return names;
}

bool DhakshaObjectDetector::_load()
{
    if (_loadTried) {
        return _loaded;
    }
    _loadTried = true;
#ifdef DHAKSHA_NCNN
    QFile paramFile(QStringLiteral(":/DhakshaDetect/nanodet_m.param"));
    QFile weightsFile(QStringLiteral(":/DhakshaDetect/nanodet_m.bin"));
    if (!paramFile.open(QIODevice::ReadOnly) || !weightsFile.open(QIODevice::ReadOnly)) {
        qCWarning(DhakshaDetectLog) << "model files are not in the app";
        return false;
    }
    const QByteArray param = paramFile.readAll();
    _weights = weightsFile.readAll();

    _net = new ncnn::Net;
    _net->opt.use_vulkan_compute = false;
    _net->opt.num_threads = 2;
    if (_net->load_param_mem(param.constData()) != 0
            || _net->load_model(reinterpret_cast<const unsigned char*>(_weights.constData())) == 0) {
        qCWarning(DhakshaDetectLog) << "the model could not be loaded";
        delete _net;
        _net = nullptr;
        return false;
    }
    _loaded = true;
#endif
    return _loaded;
}

QVector<DhakshaObjectDetector::Object> DhakshaObjectDetector::detect(const QImage& picture, const QVector<bool>& enabled)
{
    QVector<Object> objects;
#ifdef DHAKSHA_NCNN
    if (picture.isNull() || enabled.size() != categoryCount() || !enabled.contains(true) || !_load()) {
        return objects;
    }
    const QImage rgb = picture.convertToFormat(QImage::Format_RGB888);
    const int width  = rgb.width();
    const int height = rgb.height();
    if (width < 32 || height < 32) {
        return objects;
    }

    // Longer side to kTargetSize, then padded to a multiple of 32 as the model needs
    const float scale = static_cast<float>(kTargetSize) / std::max(width, height);
    const int scaledWidth  = std::max(32, static_cast<int>(width * scale));
    const int scaledHeight = std::max(32, static_cast<int>(height * scale));
    ncnn::Mat in = ncnn::Mat::from_pixels_resize(rgb.constBits(), ncnn::Mat::PIXEL_RGB2BGR, width, height,
                                                 rgb.bytesPerLine(), scaledWidth, scaledHeight);
    const int padX = (scaledWidth + 31) / 32 * 32 - scaledWidth;
    const int padY = (scaledHeight + 31) / 32 * 32 - scaledHeight;
    ncnn::Mat padded;
    ncnn::copy_make_border(in, padded, padY / 2, padY - padY / 2, padX / 2, padX - padX / 2, ncnn::BORDER_CONSTANT, 0.f);

    const float mean[3] = { 103.53f, 116.28f, 123.675f };
    const float norm[3] = { 0.017429f, 0.017507f, 0.017125f };
    padded.substract_mean_normalize(mean, norm);

    ncnn::Extractor extractor = _net->create_extractor();
    extractor.input("input.1", padded);

    // The model's three answer pairs (class scores, box distances) for strides 8, 16 and 32
    static const struct { const char* scores; const char* distances; int stride; } kOutputs[] = {
        { "792", "795", 8 }, { "814", "817", 16 }, { "836", "839", 32 },
    };
    std::vector<Proposal> proposals;
    for (const auto& output : kOutputs) {
        ncnn::Mat scores;
        ncnn::Mat distances;
        if (extractor.extract(output.scores, scores) != 0 || extractor.extract(output.distances, distances) != 0) {
            return objects;
        }
        decode(scores, distances, output.stride, padded.w, enabled, proposals);
    }

    std::sort(proposals.begin(), proposals.end(), [](const Proposal& a, const Proposal& b) { return a.score > b.score; });
    std::vector<Proposal> kept;
    for (const Proposal& proposal : proposals) {
        const bool duplicate = std::any_of(kept.begin(), kept.end(), [&proposal](const Proposal& other) {
            return other.category == proposal.category && overlap(other, proposal) > kOverlapLimit;
        });
        if (!duplicate) {
            kept.push_back(proposal);
            if (static_cast<int>(kept.size()) >= kMaxObjects) {
                break;
            }
        }
    }

    for (const Proposal& proposal : kept) {
        // Back to the unpadded picture, as 0..1
        const float x0 = qBound(0.f, (proposal.x0 - padX / 2) / scale / width,  1.f);
        const float y0 = qBound(0.f, (proposal.y0 - padY / 2) / scale / height, 1.f);
        const float x1 = qBound(0.f, (proposal.x1 - padX / 2) / scale / width,  1.f);
        const float y1 = qBound(0.f, (proposal.y1 - padY / 2) / scale / height, 1.f);
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        Object object;
        object.category = proposal.category;
        object.score    = proposal.score;
        object.rect     = QRectF(x0, y0, x1 - x0, y1 - y0);
        objects.append(object);
    }
#else
    Q_UNUSED(picture)
    Q_UNUSED(enabled)
#endif
    return objects;
}
