// Font globals shared by the editor view (set in main.cpp initImGui).
#pragma once
#include "imgui.h"

namespace typeset {
extern bool greekFont;  // true when the loaded fonts have Greek letters and math symbols
extern ImFont* fontUp;   // upright math face (numbers, functions, operators)
extern ImFont* fontIt;   // italic math face (variables)
extern ImFont* fontSym;  // face for symbols the math face lacks (infinity, <=, >=, !=)
extern ImFont* fontOp;     // large STIX Two Text face with only the big-operator glyphs it has: U+03A3 Sigma, U+03A0 Pi
extern ImFont* fontOpSym;  // large Lato face with the big-operator glyphs STIX lacks: U+222B integral (fallback for fontOpMath)
extern ImFont* fontMath;   // Latin Modern Math (optional, fonts/): arrows, partial, infinity, comparison signs, nabla, ... ; nullptr if absent
extern ImFont* fontOpMath; // large Latin Modern Math face: integral family and Sigma/Pi alternatives; nullptr if absent
}  // namespace typeset
