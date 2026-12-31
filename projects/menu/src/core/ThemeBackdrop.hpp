#pragma once

#include "ThemePreset.hpp"
#include "widgets/WaraWaraBackground.hpp"

#include <algorithm>

// A theme's background as HOME draws it (and the theme editor's preview).

inline WaraWaraBackground::Layout toBackgroundLayout(ThemeBackgroundLayout layout) {
    switch (layout) {
        case ThemeBackgroundLayout::Grid:
            return WaraWaraBackground::Layout::Grid;
        case ThemeBackgroundLayout::Rain:
            return WaraWaraBackground::Layout::Rain;
        case ThemeBackgroundLayout::Snowfall:
            return WaraWaraBackground::Layout::Snowfall;
        case ThemeBackgroundLayout::Floating:
        default:
            return WaraWaraBackground::Layout::Floating;
    }
}

inline WaraWaraBackground::ShapeSet toBackgroundShapeSet(ThemeBackgroundShapeSet shapeSet) {
    switch (shapeSet) {
        case ThemeBackgroundShapeSet::Circle:
            return WaraWaraBackground::ShapeSet::Circle;
        case ThemeBackgroundShapeSet::Triangle:
            return WaraWaraBackground::ShapeSet::Triangle;
        case ThemeBackgroundShapeSet::Square:
            return WaraWaraBackground::ShapeSet::Square;
        case ThemeBackgroundShapeSet::Diamond:
            return WaraWaraBackground::ShapeSet::Diamond;
        case ThemeBackgroundShapeSet::Hexagon:
            return WaraWaraBackground::ShapeSet::Hexagon;
        case ThemeBackgroundShapeSet::Mixed:
        default:
            return WaraWaraBackground::ShapeSet::Mixed;
    }
}

inline WaraWaraBackground::Symmetry toBackgroundSymmetry(ThemeBackgroundSymmetry symmetry) {
    switch (symmetry) {
        case ThemeBackgroundSymmetry::MirrorX:
            return WaraWaraBackground::Symmetry::MirrorHorizontal;
        case ThemeBackgroundSymmetry::MirrorY:
            return WaraWaraBackground::Symmetry::MirrorVertical;
        case ThemeBackgroundSymmetry::Quad:
            return WaraWaraBackground::Symmetry::Quad;
        case ThemeBackgroundSymmetry::None:
        default:
            return WaraWaraBackground::Symmetry::None;
    }
}

inline WaraWaraBackground::Config themeBackdropConfig(const ThemeBackgroundConfig& from) {
    WaraWaraBackground::Config to;
    to.layout = toBackgroundLayout(from.layout);
    to.shapeSet = toBackgroundShapeSet(from.shapeSet);
    to.symmetry = toBackgroundSymmetry(from.symmetry);
    to.shapeCount = std::max(1, from.shapeCount);
    to.gridColumns = from.gridColumns;
    to.gridRows = from.gridRows;
    to.spacingX = from.spacingX;
    to.spacingY = from.spacingY;
    to.sizeMin = from.sizeMin;
    to.sizeMax = from.sizeMax;
    to.speedMin = from.speedMin;
    to.speedMax = from.speedMax;
    to.wobble = from.wobble;
    to.opacity = from.opacity;
    to.rotationSpeed = from.rotationSpeed;
    to.fixedOrientation = from.fixedOrientation;
    to.orientationDegrees = from.orientationDegrees;
    to.cornerRoundness = from.cornerRoundness;
    to.twinkle = from.twinkle;
    to.twinkleSpeed = from.twinkleSpeed;
    to.glow = from.glow;
    to.imageOpacity = from.imageOpacity;
    to.imageCover = from.imageCover;
    to.imageFocusX = from.imageFocusX;
    to.imageFocusY = from.imageFocusY;
    return to;
}
