/****************************************************************************
 *
 * DhakshaGroundControl: follows a picked target from one video picture to the next.
 *
 * Plain C++ with no Qt, so that it can be tested by itself. The target is kept as a small
 * grey template. Each new picture is searched around the last position for the place that
 * matches the template best (zero-mean normalised cross-correlation, which tolerates changes
 * of brightness). The template is refreshed slowly while the match is good, so that the
 * target may turn or change gradually. It does not recognise object types and does not follow
 * a change of size.
 *
 ****************************************************************************/

#pragma once

#include <cstdint>
#include <vector>

class DhakshaTrackerCore
{
public:
    struct Result {
        bool    found   = false;    ///< false: nothing near the last position looks like the target
        float   x       = 0;        ///< Top left of the target, picture pixels
        float   y       = 0;
        float   width   = 0;
        float   height  = 0;
        float   score   = 0;        ///< 1 perfect match, 0 no likeness
    };

    /// Picks the target: a rectangle in a grey picture (one byte per pixel, rows of @a stride bytes).
    /// @return false when the rectangle is too small or has no detail to follow (e.g. plain sky)
    bool setTarget(const uint8_t* grey, int width, int height, int stride, int x, int y, int w, int h);

    /// Finds the target in the next picture, which must have the size given to setTarget.
    Result update(const uint8_t* grey, int width, int height, int stride);

    bool hasTarget() const { return !_template.empty(); }
    void clear();

    static constexpr int   minTargetSide   = 10;    ///< Picture pixels
    static constexpr float foundScore      = 0.55f; ///< Below this the target counts as not found
    static constexpr float refreshScore    = 0.80f; ///< Above this the template is refreshed

private:
    float _match(const uint8_t* grey, int stride, int left, int top) const;
    void  _sample(const uint8_t* grey, int stride, int left, int top, std::vector<float>& out) const;

    std::vector<float>  _template;          ///< Zero-mean samples, _cols x _rows
    float               _templateNorm = 0;  ///< Square root of the sum of squares of _template
    int                 _cols   = 0;
    int                 _rows   = 0;
    int                 _step   = 1;        ///< Picture pixels between template samples
    int                 _w      = 0;        ///< Target size, picture pixels
    int                 _h      = 0;
    int                 _x      = 0;        ///< Last position
    int                 _y      = 0;
    int                 _width  = 0;        ///< Picture size
    int                 _height = 0;
    int                 _reach  = 0;        ///< Search distance, grows while the target is not found

    static constexpr int   _maxSamplesPerSide = 40;
    static constexpr int   _fullSearchReach   = 24;    ///< Up to this search distance every position is tried
    static constexpr float _refreshShare      = 0.08f;
};
