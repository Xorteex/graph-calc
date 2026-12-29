// ImGui view of a mathedit::Doc: styled math with caret, selection and mouse placement.
#pragma once
#include "imgui.h"
#include "mathedit.hpp"

namespace mathview {
struct Size { float w, asc, desc; };
Size measure(const mathedit::Doc& d, float fs);
// Draws the expression with its baseline starting at (ox, oy). When `focused`, also the selection and caret.
// caretX (optional) receives the caret's absolute x position.
void draw(ImDrawList* dl, const mathedit::Doc& d, float ox, float oy, float fs, ImU32 col, bool focused, float* caretX = nullptr);
// Finds the caret position under `mouse` for an expression drawn at (ox, oy).
bool hit(const mathedit::Doc& d, float ox, float oy, float fs, ImVec2 mouse, mathedit::Caret& out);
}  // namespace mathview
