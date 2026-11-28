// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "dragfilter.h"

#include "schmancyzones.h"

#include "input_event.h"
#include "window.h"
#include "workspace.h"

using namespace KWin;

DragFilter::DragFilter(SchmancyZones *zones)
    : InputEventFilter(InputFilterOrder::InteractiveMoveResize) // inserted before KWin's own filter of the same weight
    , m_zones(zones)
{
}

Window *DragFilter::managedWindow() const
{
    Window *window = workspace()->moveResizeWindow();
    if (!window || !window->isInteractiveMove() || !m_zones->isManagedDrag(window)) {
        return nullptr;
    }
    return window;
}

bool DragFilter::pointerMotion(PointerMotionEvent *event)
{
    if (!managedWindow()) {
        return false;
    }
    m_zones->dragUpdate(event->position, event->modifiers);
    event->modifiers &= ~Qt::ShiftModifier;
    return false; // let KWin move the window
}

bool DragFilter::pointerButton(PointerButtonEvent *event)
{
    if (!managedWindow()) {
        return false;
    }
    const bool pressed = event->state == PointerButtonState::Pressed;
    if (event->button == Qt::RightButton && m_zones->config().settings.mouseSwitch) {
        if (pressed) {
            m_zones->dragToggleZones();
        }
        return true;
    }
    if (event->button == Qt::MiddleButton && m_zones->config().settings.middleClickSpan) {
        if (pressed) {
            m_zones->dragToggleSelectMany();
        }
        return true;
    }
    event->modifiers &= ~Qt::ShiftModifier;
    return false;
}

bool DragFilter::keyboardKey(KeyboardKeyEvent *event)
{
    Window *window = managedWindow();
    if (!window) {
        return false;
    }

    switch (event->key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
        // Modifier state is already updated when filters run. Swallow the key so
        // KWin does not re-run its move logic with Shift held.
        m_zones->dragUpdate(input()->globalPointer(), input()->keyboardModifiers());
        return true;
    case Qt::Key_Escape:
        m_zones->dragCancelled();
        return false;
    default:
        break;
    }

    if (event->state != KeyboardKeyState::Released && (input()->keyboardModifiers() & Qt::ShiftModifier)) {
        // Keyboard moves during a drag (arrow keys) would hand KWin a Shift modifier; replay them without it.
        window->keyPressEvent(QKeyCombination(event->modifiers & ~Qt::ShiftModifier, event->key));
        if (window->isInteractiveMove()) {
            window->updateInteractiveMoveResize(input()->globalPointer(), input()->keyboardModifiers() & ~Qt::ShiftModifier);
        }
        return true;
    }
    return false;
}
