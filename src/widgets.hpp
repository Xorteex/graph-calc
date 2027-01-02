// Look of the user interface: light and dark colors, and widgets that ImGui does not have.
#pragma once
#include "imgui.h"

namespace ui {
struct Palette {
    ImU32 card, field, fieldFocus, border, accent, ink, muted, error, label, grid;
};
const Palette& palette(bool dark);
void applyStyle(bool dark, float scale);  // resets the ImGui style, then sets colors and sizes
bool toggle(const char* label, bool* value);  // an on/off switch: it cannot be taken for a button
// A track with a round handle, unlike a button. The value text is beside the track, never under the handle.
// `width` covers both; 0 takes all the space. `format` can be null (no text).
bool slider(const char* id, float* value, float lo, float hi, float width, const char* format = nullptr, bool logarithmic = false);
void divider();                           // a thin line between two groups of controls
void heading(const char* text);           // a title above a group of controls
}  // namespace ui
