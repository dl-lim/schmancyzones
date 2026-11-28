// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "input.h"

class SchmancyZones;

/**
 * Sits directly in front of KWin's interactive move filter. While a window we
 * manage is being dragged it:
 *  - feeds pointer position and modifiers to the zone logic,
 *  - strips Shift before KWin sees it, so KWin's built-in Shift tiling stays out of the way,
 *  - takes right click (toggle zones) and middle click (toggle multi-zone selection).
 */
class DragFilter : public KWin::InputEventFilter
{
public:
    explicit DragFilter(SchmancyZones *zones);

    bool pointerMotion(KWin::PointerMotionEvent *event) override;
    bool pointerButton(KWin::PointerButtonEvent *event) override;
    bool keyboardKey(KWin::KeyboardKeyEvent *event) override;

private:
    KWin::Window *managedWindow() const;

    SchmancyZones *m_zones;
};
