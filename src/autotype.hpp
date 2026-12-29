// Desmos-style typing helpers for the LaTeX input line (pure text logic, no GUI dependency):
//   sum, prod, sqrt, frac, sin, pi, ...  ->  \sum_{n=1}^{}, \sqrt{}, \sin, \pi ...  with the caret in the first slot
//   ^ and _                              ->  ^{} and _{} with the caret inside
//   }                                    ->  typed over an existing } just steps past it
//   Tab                                  ->  jump to the next slot / leave the current group
//   Backspace on an empty ^{} _{}        ->  removes the whole empty group
#pragma once
#include <string>

namespace calc {
struct TextEdit {
    std::string text;
    int cursor = 0;
    int selA = -1, selB = -1;  // optional selection (placeholder content such as the n=1 of a sum)
};
// `prev` was edited into `cur` by the user; `caret` is the caret position in `cur`.
// Returns true if the text/caret should be changed to `out`.
bool autoFormat(const std::string& prev, const std::string& cur, int caret, TextEdit& out);
// Tab key: returns true and fills `out` when there is a slot to jump to.
bool jumpNext(const std::string& text, int caret, TextEdit& out);
}  // namespace calc
