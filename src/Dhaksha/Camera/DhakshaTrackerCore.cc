/****************************************************************************
 *
 * DhakshaGroundControl: follows a picked target from one video picture to the next.
 *
 ****************************************************************************/

#include "DhakshaTrackerCore.h"

#include <algorithm>
#include <cmath>

void DhakshaTrackerCore::clear()
{
    _template.clear();
    _templateNorm = 0;
}

void DhakshaTrackerCore::_sample(const uint8_t* grey, int stride, int left, int top, std::vector<float>& out) const
{
    out.resize(static_cast<size_t>(_cols) * _rows);
    double sum = 0;
    size_t i = 0;
    for (int r = 0; r < _rows; r++) {
        const uint8_t* row = grey + static_cast<size_t>(top + r * _step) * stride + left;
        for (int c = 0; c < _cols; c++) {
            const float v = row[c * _step];
            out[i++] = v;
            sum += v;
        }
    }
    const float mean = static_cast<float>(sum / out.size());
    for (float& v : out) {
        v -= mean;
    }
}

bool DhakshaTrackerCore::setTarget(const uint8_t* grey, int width, int height, int stride, int x, int y, int w, int h)
{
    clear();
    x = std::max(0, x);
    y = std::max(0, y);
    w = std::min(w, width - x);
    h = std::min(h, height - y);
    if (!grey || w < minTargetSide || h < minTargetSide) {
        return false;
    }

    _width  = width;
    _height = height;
    _w = w;
    _h = h;
    _x = x;
    _y = y;
    _step = std::max(1, (std::max(w, h) + _maxSamplesPerSide - 1) / _maxSamplesPerSide);
    _cols = std::max(1, w / _step);
    _rows = std::max(1, h / _step);

    _sample(grey, stride, x, y, _template);
    double squares = 0;
    for (float v : _template) {
        squares += static_cast<double>(v) * v;
    }
    _templateNorm = static_cast<float>(std::sqrt(squares));
    // A flat patch (sky, water, a wall) matches everywhere: refuse it instead of drifting
    if (_templateNorm < 4.0f * std::sqrt(static_cast<float>(_template.size()))) {
        clear();
        return false;
    }
    _reach = std::max(12, std::max(w, h) / 2);
    return true;
}

float DhakshaTrackerCore::_match(const uint8_t* grey, int stride, int left, int top) const
{
    double sum = 0;
    double squares = 0;
    double cross = 0;
    size_t i = 0;
    for (int r = 0; r < _rows; r++) {
        const uint8_t* row = grey + static_cast<size_t>(top + r * _step) * stride + left;
        for (int c = 0; c < _cols; c++) {
            const double v = row[c * _step];
            sum += v;
            squares += v * v;
            cross += v * _template[i++];
        }
    }
    // The template is zero-mean, so the picture's mean drops out of the cross term
    const double variance = squares - sum * sum / static_cast<double>(_template.size());
    if (variance <= 1e-6) {
        return 0;
    }
    return static_cast<float>(cross / (std::sqrt(variance) * _templateNorm));
}

DhakshaTrackerCore::Result DhakshaTrackerCore::update(const uint8_t* grey, int width, int height, int stride)
{
    Result result;
    if (!hasTarget() || !grey || width != _width || height != _height) {
        return result;
    }

    const int maxX = width - _w;
    const int maxY = height - _h;
    const int x0 = std::max(0, _x - _reach);
    const int x1 = std::min(maxX, _x + _reach);
    const int y0 = std::max(0, _y - _reach);
    const int y1 = std::min(maxY, _y + _reach);

    // Near the last position every place is tried. While the target is not found the search is wide,
    // so every second place is tried first and then the places around the best one.
    const int stride2 = (_reach <= _fullSearchReach) ? 1 : 2;
    float best = -1;
    int bestX = _x;
    int bestY = _y;
    for (int y = y0; y <= y1; y += stride2) {
        for (int x = x0; x <= x1; x += stride2) {
            const float score = _match(grey, stride, x, y);
            if (score > best) {
                best = score;
                bestX = x;
                bestY = y;
            }
        }
    }
    const int coarseX = bestX;
    const int coarseY = bestY;
    for (int y = std::max(0, coarseY - 1); y <= std::min(maxY, coarseY + 1); y++) {
        for (int x = std::max(0, coarseX - 1); x <= std::min(maxX, coarseX + 1); x++) {
            const float score = _match(grey, stride, x, y);
            if (score > best) {
                best = score;
                bestX = x;
                bestY = y;
            }
        }
    }

    result.score  = std::max(0.0f, best);
    result.width  = static_cast<float>(_w);
    result.height = static_cast<float>(_h);
    if (best < foundScore) {
        // Keep the last position and look further out next time
        result.x = static_cast<float>(_x);
        result.y = static_cast<float>(_y);
        _reach = std::min(std::max(width, height) / 3, _reach + _reach / 2 + 2);
        return result;
    }

    result.found = true;
    _x = bestX;
    _y = bestY;
    result.x = static_cast<float>(_x);
    result.y = static_cast<float>(_y);
    _reach = std::max(12, std::max(_w, _h) / 2);

    if (best >= refreshScore) {
        std::vector<float> now;
        _sample(grey, stride, _x, _y, now);
        double squares = 0;
        for (size_t i = 0; i < _template.size(); i++) {
            _template[i] += _refreshShare * (now[i] - _template[i]);
            squares += static_cast<double>(_template[i]) * _template[i];
        }
        _templateNorm = static_cast<float>(std::sqrt(squares));
    }
    return result;
}
