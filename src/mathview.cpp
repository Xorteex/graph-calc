#include "mathview.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "typeset.hpp"

using namespace mathedit;

namespace mathview {
namespace {
struct SL;
struct EL {
    float w = 0, asc = 0, desc = 0;
    std::vector<SL> kids;
    std::vector<ImVec2> kpos;  // child origin: x from the element's left edge, y = baseline offset (down is positive)
    float fsKid = 0;
};
struct SL {
    std::vector<EL> el;
    std::vector<float> x;  // x[i] = insertion x before element i; x[n] = end
    float w = 0, asc = 0, desc = 0;
};

enum Face { Up, It, Sym, Math };  // Math = Latin Modern Math symbols when that font is present, else Lato
ImFont* face(Face f) {
    ImFont* r = f == It ? typeset::fontIt : f == Sym ? typeset::fontSym : f == Math ? (typeset::fontMath ? typeset::fontMath : typeset::fontSym) : typeset::fontUp;
    return r ? r : ImGui::GetFont();
}
struct Txt { float w, base, es; ImFont* f; };
Txt measureText(const std::string& s, float fs, Face fc) {
    ImFont* f = face(fc);
    float es = (fc == Sym || fc == Math || !typeset::fontUp) ? fs : fs * 1.12f;
    ImVec2 sz = f->CalcTextSizeA(es, 1e9f, 0.0f, s.c_str());
    return {sz.x, f->Ascent * es / f->FontSize, es, f};
}
bool isOpChar(const Elem& e) {
    if (e.t != T::Char) return false;
    return e.disp == "+" || e.disp == "\xe2\x88\x92" || e.disp == "=" || e.disp == "<" || e.disp == ">" ||
           e.disp == "\xe2\x89\xa4" || e.disp == "\xe2\x89\xa5" || e.disp == "\xe2\x89\xa0";
}
Face charFace(const Elem& e) {
    if (e.t == T::Char) {
        if (e.disp.size() == 1 && std::isalpha(static_cast<unsigned char>(e.disp[0]))) return It;
        if (e.disp == "\xe2\x89\xa4" || e.disp == "\xe2\x89\xa5" || e.disp == "\xe2\x89\xa0") return Math;  // <= >= !=
        return Up;
    }
    if (e.disp == "\xe2\x88\x87" || e.disp == "\xe2\x88\x88" || e.disp == "\xe2\x88\x9e" || e.disp == "\xe2\x86\x92" || e.disp == "\xe2\x88\x82") return Math;  // infinity, arrow, partial: not in STIX Two Text
    return e.italic ? It : Up;
}

// Big operator symbol taken from a font, first match wins (order = CLAUDE.md "font priority"):
//   Sigma / Pi : STIX Two Text (Greek block), then Latin Modern Math (U+2211 / U+220F)
//   integrals  : Latin Modern Math (U+222B int, U+222C iint, U+222D iiint, U+222E oint), then Lato for the plain integral
// The glyph is scaled so that its ink height is `hf * fs`. Not ok when no face has it -> callers fall back to hand-drawn shapes.
struct OpGlyph { ImFont* f = nullptr; int copies = 1; bool ring = false; float k = 1, x0 = 0, x1 = 0, y0 = 0, y1 = 0, hf = 1.15f; const char* s = ""; bool ok = false; };
OpGlyph opGlyph(const Elem& e, float fs) {
    struct Cand { ImFont* face; ImWchar cp; const char* utf8; int copies = 1; bool ring = false; };
    std::vector<Cand> cands;
    OpGlyph o;
    const std::string& l = e.latex;
    if (l == "\\sum") cands = {{typeset::fontOp, 0x03A3, "\xce\xa3"}, {typeset::fontOpMath, 0x2211, "\xe2\x88\x91"}};
    else if (l == "\\prod") cands = {{typeset::fontOp, 0x03A0, "\xce\xa0"}, {typeset::fontOpMath, 0x220F, "\xe2\x88\x8f"}};
    else if (l == "\\int") cands = {{typeset::fontOpMath, 0x222B, "\xe2\x88\xab"}, {typeset::fontOpSym, 0x222B, "\xe2\x88\xab"}};
    else if (l == "\\iint") cands = {{typeset::fontOpMath, 0x222C, "\xe2\x88\xac"}, {typeset::fontOpSym, 0x222B, "\xe2\x88\xab", 2}};
    else if (l == "\\iiint") cands = {{typeset::fontOpMath, 0x222D, "\xe2\x88\xad"}, {typeset::fontOpSym, 0x222B, "\xe2\x88\xab", 3}};
    else if (l == "\\oint") cands = {{typeset::fontOpMath, 0x222E, "\xe2\x88\xae"}, {typeset::fontOpSym, 0x222B, "\xe2\x88\xab", 1, true}};
    if (l != "\\sum" && l != "\\prod") o.hf = 2.0f;
    for (const Cand& c : cands) {
        if (!c.face) continue;
        const ImFontGlyph* g = c.face->FindGlyph(c.cp);
        if (!g || g->Codepoint != c.cp || g->Y1 <= g->Y0) continue;
        o.f = c.face;
        o.copies = c.copies;
        o.ring = c.ring;
        o.s = c.utf8;
        o.k = fs * o.hf / (g->Y1 - g->Y0);
        o.x0 = g->X0; o.x1 = g->X1; o.y0 = g->Y0; o.y1 = g->Y1;
        o.ok = true;
        break;
    }
    return o;
}

SL layoutSeq(const Seq& s, float fs, bool root);

// The text of an element. Without a face that has the element-of sign, it shows the word.
const char* shown(const Elem& e) {
    if (e.latex == "\\in" && !face(Math)->FindGlyphNoFallback(0x2208)) return "in";
    if (e.latex == "\\nabla" && !face(Math)->FindGlyphNoFallback(0x2207)) return "grad";
    return e.disp.c_str();
}
bool isIntegral(const Elem& e) { return e.latex == "\\int" || e.latex == "\\oint" || e.latex == "\\iint" || e.latex == "\\iiint"; }

EL layoutElem(const Elem& e, float fs, bool unaryCtx) {
    EL L;
    switch (e.t) {
        case T::Char: case T::Name: case T::Raw: {
            Txt t = measureText(shown(e), fs, e.t == T::Raw ? Sym : charFace(e));
            float padL = 0, padR = 0;
            if (e.t == T::Char) {
                if (isOpChar(e)) {
                    bool unary = unaryCtx && (e.disp == "\xe2\x88\x92" || e.disp == "+");
                    if (!unary) padL = padR = fs * 0.2f;
                    else padR = fs * 0.04f;
                } else if (e.disp == "\xc2\xb7") padL = padR = fs * 0.1f;
                else if (e.disp == ",") padR = fs * 0.2f;
            } else if (e.t == T::Name && (e.latex == "\\land" || e.latex == "\\lor" || e.latex == "\\in" || e.latex == "\\operatorname{for}")) padL = padR = fs * 0.35f;
            else if (e.t == T::Name && (e.func || e.latex.rfind("\\operatorname", 0) == 0)) padR = fs * 0.14f;
            L.w = t.w + padL + padR;
            L.asc = fs * 0.72f;
            L.desc = fs * 0.24f;
            L.fsKid = padL;  // reuse: left padding
            break;
        }
        case T::Frac: {
            float f = fs * 0.92f;
            L.kids = {layoutSeq(e.kids[0], f, false), layoutSeq(e.kids[1], f, false)};
            const SL &n = L.kids[0], &d = L.kids[1];
            float axis = fs * 0.3f;
            L.w = std::max(n.w, d.w) + fs * 0.3f;
            L.asc = axis + 2 + n.asc + n.desc;
            L.desc = d.asc + d.desc + 2 - axis;
            L.kpos = {ImVec2((L.w - n.w) / 2, -(axis + 2 + n.desc)), ImVec2((L.w - d.w) / 2, -axis + 2 + d.asc)};
            L.fsKid = f;
            break;
        }
        case T::Sup: case T::Sub: {
            float f = fs * 0.68f;
            L.kids = {layoutSeq(e.kids[0], f, false)};
            const SL& k = L.kids[0];
            float shift = e.t == T::Sup ? fs * 0.42f : -fs * 0.2f;  // up is positive
            L.w = k.w + 1;
            L.asc = std::max(0.0f, shift + k.asc);
            L.desc = std::max(0.0f, k.desc - shift);
            L.kpos = {ImVec2(1, -shift)};
            L.fsKid = f;
            break;
        }
        case T::Sqrt: {
            L.kids = {layoutSeq(e.kids[0], fs, false)};
            const SL& k = L.kids[0];
            float rw = fs * 0.6f;
            L.w = rw + k.w + 3;
            L.asc = k.asc + 3;
            L.desc = k.desc;
            L.kpos = {ImVec2(rw + 1, 0)};
            L.fsKid = fs;
            break;
        }
        case T::Paren: case T::Abs: case T::Floor: case T::Ceil: case T::Brace: case T::Bracket: {
            L.kids = {layoutSeq(e.kids[0], fs, false)};
            const SL& k = L.kids[0];
            float pw = e.t == T::Abs ? fs * 0.26f : (e.t == T::Paren || e.t == T::Brace) ? fs * 0.34f : fs * 0.3f;
            L.w = k.w + 2 * pw;
            L.asc = k.asc + 1;
            L.desc = k.desc + 1;
            L.kpos = {ImVec2(pw, 0)};
            L.fsKid = fs;
            break;
        }
        case T::System: {  // rows under each other, centred on the math axis
            float total = 0, wmax = 0;
            const float gap = fs * 0.3f, pw = fs * 0.5f;
            for (const Seq& row : e.kids) {
                L.kids.push_back(layoutSeq(row, fs, false));
                total += L.kids.back().asc + L.kids.back().desc;
                wmax = std::max(wmax, L.kids.back().w);
            }
            total += gap * static_cast<float>(e.kids.size() - 1);
            L.asc = total / 2 + fs * 0.3f;
            L.desc = total - L.asc;
            float y = -L.asc;
            for (const SL& k : L.kids) {
                L.kpos.push_back(ImVec2(pw + 2, y + k.asc));
                y += k.asc + k.desc + gap;
            }
            L.w = pw + 2 + wmax + 2;
            L.fsKid = fs;
            break;
        }
        case T::Over: {
            L.kids = {layoutSeq(e.kids[0], fs, false)};
            const SL& k = L.kids[0];
            L.w = k.w;
            L.asc = k.asc + 3;
            L.desc = k.desc;
            L.kpos = {ImVec2(0, 0)};
            L.fsKid = fs;
            break;
        }
        case T::BigOp: {
            float f = fs * 0.7f;
            if (e.latex == "\\lim") {  // word with its limit underneath
                L.kids = {layoutSeq(e.kids[0], f, false)};
                const SL& lo = L.kids[0];
                Txt t = measureText(e.disp, fs, Up);
                L.w = std::max(t.w, lo.w) + 4 + fs * 0.16f;  // trailing space before the operand
                L.asc = fs * 0.72f;
                L.desc = fs * 0.24f + 2 + lo.asc + lo.desc;
                L.kpos = {ImVec2((L.w - fs * 0.16f - lo.w) / 2, fs * 0.24f + 2 + lo.asc)};
                L.fsKid = f;
                break;
            }
            L.kids = {layoutSeq(e.kids[0], f, false)};
            if (e.kids.size() > 1) L.kids.push_back(layoutSeq(e.kids[1], f, false));
            static const SL none;
            const SL &lo = L.kids[0], &hi = L.kids.size() > 1 ? L.kids[1] : none;
            if (isIntegral(e)) {  // limits to the right of the sign (display style of integrals)
                OpGlyph og = opGlyph(e, fs);
                float sw = og.ok ? (og.x1 - og.x0) * og.k * (1 + 0.55f * (og.copies - 1)) : fs * 0.5f, sh = fs * og.hf;
                float ym = -fs * 0.3f, top = ym - sh / 2, bot = ym + sh / 2;
                float hx = sw * 0.95f + 2, lx = sw * (e.latex == "\\int" ? 0.5f : 0.95f);  // a wide sign needs more room  // clear of the slanted stem: upper limit right of the top, lower limit right of the bottom
                float hiBase = top + sh * 0.42f - hi.desc, loBase = bot - sh * 0.12f + lo.asc;
                L.w = std::max({sw, hx + hi.w, lx + lo.w}) + 3;
                L.asc = std::max(-top, hi.asc - hiBase) + 2;
                L.desc = std::max(bot, loBase + lo.desc) + 2;
                L.kpos = {ImVec2(lx, loBase)};
                if (e.kids.size() > 1) L.kpos.push_back(ImVec2(hx, hiBase));
                L.fsKid = f;
                break;
            }
            bool word = !e.disp.empty();
            float sw, sh;
            if (word) { Txt t = measureText(e.disp, fs, Up); sw = t.w; sh = fs * 0.95f; }
            else { OpGlyph og = opGlyph(e, fs); sw = og.ok ? (og.x1 - og.x0) * og.k : fs * 0.95f; sh = fs * 1.15f; }
            float ym = -fs * 0.3f, top = ym - sh / 2, bot = ym + sh / 2;
            L.w = std::max({sw, lo.w, hi.w}) + 4;
            L.asc = -top + 2 + hi.asc + hi.desc;
            L.desc = bot + 2 + lo.asc + lo.desc;
            L.kpos = {ImVec2((L.w - lo.w) / 2, bot + 2 + lo.asc), ImVec2((L.w - hi.w) / 2, top - 2 - hi.desc)};
            L.fsKid = f;
            break;
        }
    }
    return L;
}

SL layoutSeq(const Seq& s, float fs, bool root) {
    SL L;
    float x = 0;
    for (size_t i = 0; i < s.el.size(); ++i) {
        bool unary = i == 0 || isOpChar(s.el[i - 1]) || (s.el[i - 1].t == T::Char && (s.el[i - 1].disp == "," || s.el[i - 1].disp == "\xc2\xb7"));
        EL e = layoutElem(s.el[i], fs, unary);
        L.x.push_back(x);
        x += e.w;
        L.asc = std::max(L.asc, e.asc);
        L.desc = std::max(L.desc, e.desc);
        L.el.push_back(std::move(e));
    }
    L.asc = std::max(L.asc, fs * 0.72f);
    L.desc = std::max(L.desc, fs * 0.24f);
    if (s.el.empty()) {
        float ph = root ? 4.0f : fs * 0.6f;
        L.x = {ph / 2};
        L.w = ph;
    } else {
        L.x.push_back(x);
        L.w = x;
    }
    return L;
}

struct Painter {
    ImDrawList* dl;
    ImU32 col;
    const Doc* doc;
    bool focused;
    float caretX = -1;
    std::vector<std::pair<int, int>> path;
    float rootFs;

    void drawElem(const Elem& e, const EL& L, float x, float yb, float fs) {
        ImU32 c = col;
        switch (e.t) {
            case T::Char: case T::Name: case T::Raw: {
                Txt t = measureText(shown(e), fs, e.t == T::Raw ? Sym : charFace(e));
                float xx = x + L.fsKid;  // left padding (0 for most names)
                dl->AddText(t.f, t.es, ImVec2(xx, yb - t.base), c, shown(e));
                break;
            }
            case T::Frac: {
                float axis = fs * 0.3f;
                dl->AddLine(ImVec2(x + 1, yb - axis), ImVec2(x + L.w - 1, yb - axis), c, 1.3f);
                break;
            }
            case T::Sqrt: {
                float rw = fs * 0.6f, top = yb - L.asc + 1, bot = yb + L.desc, h = bot - top;
                ImVec2 p[5] = {ImVec2(x, top + h * 0.58f), ImVec2(x + rw * 0.25f, top + h * 0.5f), ImVec2(x + rw * 0.5f, bot),
                               ImVec2(x + rw, top), ImVec2(x + L.w, top)};
                dl->AddPolyline(p, 5, c, 0, 1.3f);
                break;
            }
            case T::Paren: {
                float pw = L.kpos[0].x, top = yb - L.asc, bot = yb + L.desc, mid = (top + bot) / 2;
                // the control point sets the curve: the middle of a quadratic curve moves half of its offset
                float xl = x + pw * 0.8f, xr = x + L.w - pw * 0.8f, bulge = pw * 1.15f;
                dl->AddBezierQuadratic(ImVec2(xl, top), ImVec2(xl - bulge, mid), ImVec2(xl, bot), c, 1.3f);
                dl->AddBezierQuadratic(ImVec2(xr, top), ImVec2(xr + bulge, mid), ImVec2(xr, bot), c, 1.3f);
                break;
            }
            case T::Brace: case T::System: {  // stretchy curly braces (delimiters are drawn as shapes, like parentheses; fonts only have fixed sizes)
                float pw = e.t == T::System ? fs * 0.5f : L.kpos[0].x, top = yb - L.asc, bot = yb + L.desc, mid = (top + bot) / 2,
                      k = std::min((bot - top) * 0.14f, fs * 0.5f);
                auto side = [&](float xs, float dir) {  // dir +1: '{' starting at xs; -1: '}' ending at xs
                    float xl = xs + dir * pw * 0.12f, xc = xs + dir * pw * 0.52f, xr = xs + dir * pw * 0.9f, q = (xr - xc) * 0.3f, p = (xc - xl) * 0.3f;
                    dl->AddBezierCubic(ImVec2(xr, top), ImVec2(xc + q, top), ImVec2(xc, top + k * 0.25f), ImVec2(xc, top + k), c, 1.3f);
                    dl->AddLine(ImVec2(xc, top + k), ImVec2(xc, mid - k), c, 1.3f);
                    dl->AddBezierCubic(ImVec2(xc, mid - k), ImVec2(xc, mid - k * 0.25f), ImVec2(xl + p, mid), ImVec2(xl, mid), c, 1.3f);
                    dl->AddBezierCubic(ImVec2(xl, mid), ImVec2(xl + p, mid), ImVec2(xc, mid + k * 0.25f), ImVec2(xc, mid + k), c, 1.3f);
                    dl->AddLine(ImVec2(xc, mid + k), ImVec2(xc, bot - k), c, 1.3f);
                    dl->AddBezierCubic(ImVec2(xc, bot - k), ImVec2(xc, bot - k * 0.25f), ImVec2(xc + q, bot), ImVec2(xr, bot), c, 1.3f);
                };
                side(x, 1.0f);
                if (e.t == T::Brace) side(x + L.w, -1.0f);  // a system has only the left brace
                break;
            }
            case T::Abs: {
                float pw = L.kpos[0].x, top = yb - L.asc, bot = yb + L.desc;
                dl->AddLine(ImVec2(x + pw * 0.5f, top), ImVec2(x + pw * 0.5f, bot), c, 1.3f);
                dl->AddLine(ImVec2(x + L.w - pw * 0.5f, top), ImVec2(x + L.w - pw * 0.5f, bot), c, 1.3f);
                break;
            }
            case T::Bracket: {
                float pw = L.kpos[0].x, top = yb - L.asc, bot = yb + L.desc, a = x + pw * 0.45f, b = x + L.w - pw * 0.45f, t = pw * 0.45f;
                ImVec2 l[4] = {ImVec2(a + t, top), ImVec2(a, top), ImVec2(a, bot), ImVec2(a + t, bot)};
                ImVec2 r[4] = {ImVec2(b - t, top), ImVec2(b, top), ImVec2(b, bot), ImVec2(b - t, bot)};
                dl->AddPolyline(l, 4, c, 0, 1.3f);
                dl->AddPolyline(r, 4, c, 0, 1.3f);
                break;
            }
            case T::Floor: case T::Ceil: {
                float pw = L.kpos[0].x, top = yb - L.asc, bot = yb + L.desc, a = x + pw * 0.6f, b = x + L.w - pw * 0.6f, t = pw * 0.7f;
                bool fl = e.t == T::Floor;
                ImVec2 l[3] = {fl ? ImVec2(a + t, bot) : ImVec2(a + t, top), fl ? ImVec2(a, bot) : ImVec2(a, top), fl ? ImVec2(a, top) : ImVec2(a, bot)};
                ImVec2 r[3] = {fl ? ImVec2(b - t, bot) : ImVec2(b - t, top), fl ? ImVec2(b, bot) : ImVec2(b, top), fl ? ImVec2(b, top) : ImVec2(b, bot)};
                dl->AddPolyline(l, 3, c, 0, 1.3f);
                dl->AddPolyline(r, 3, c, 0, 1.3f);
                break;
            }
            case T::Over:
                dl->AddLine(ImVec2(x, yb - L.asc + 1), ImVec2(x + L.w, yb - L.asc + 1), c, 1.3f);
                break;
            case T::BigOp: {
                bool word = !e.disp.empty();
                float ym = yb - fs * 0.3f;
                float cx = x + (e.latex == "\\lim" ? (L.w - fs * 0.16f) / 2 : L.w / 2);
                if (isIntegral(e)) {
                    OpGlyph og = opGlyph(e, fs);
                    if (og.ok) {
                        const float step = (og.x1 - og.x0) * og.k * 0.55f;
                        for (int k = 0; k < og.copies; ++k)
                            dl->AddText(og.f, og.f->FontSize * og.k, ImVec2(x + 1 - og.x0 * og.k + step * k, ym - (og.y0 + og.y1) * 0.5f * og.k), c, og.s);
                        if (og.ring) dl->AddCircle(ImVec2(x + 1 + (og.x1 - og.x0) * og.k * 0.5f, ym), fs * 0.24f, c, 0, 1.3f);
                    } else {  // fallback when the glyph is missing: a slanted stroke
                        float sh = fs * og.hf;
                        dl->AddLine(ImVec2(x + fs * 0.1f, ym + sh / 2), ImVec2(x + fs * 0.4f, ym - sh / 2), c, 1.7f);
                    }
                    break;
                }
                if (word) {
                    Txt t = measureText(e.disp, fs, Up);
                    dl->AddText(t.f, t.es, ImVec2(cx - t.w / 2, yb - t.base), c, e.disp.c_str());
                } else {
                    OpGlyph og = opGlyph(e, fs);
                    if (og.ok) {  // ink box centred on (cx, ym)
                        float es = og.f->FontSize * og.k;
                        dl->AddText(og.f, es, ImVec2(cx - (og.x0 + og.x1) * 0.5f * og.k, ym - (og.y0 + og.y1) * 0.5f * og.k), c, og.s);
                        break;
                    }
                    float sw = fs * 0.95f, sh = fs * 1.15f, l = cx - sw / 2, r = cx + sw / 2, top = ym - sh / 2, bot = ym + sh / 2;
                    if (e.latex == "\\sum") {
                        ImVec2 p[5] = {ImVec2(r, top), ImVec2(l, top), ImVec2(l + sw * 0.55f, ym), ImVec2(l, bot), ImVec2(r, bot)};
                        dl->AddPolyline(p, 5, c, 0, 1.7f);
                    } else {
                        dl->AddLine(ImVec2(l, top), ImVec2(r, top), c, 1.7f);
                        dl->AddLine(ImVec2(l + sw * 0.2f, top), ImVec2(l + sw * 0.2f, bot), c, 1.7f);
                        dl->AddLine(ImVec2(r - sw * 0.2f, top), ImVec2(r - sw * 0.2f, bot), c, 1.7f);
                    }
                }
                break;
            }
            default: break;
        }
    }

    void drawSeq(const Seq& s, const SL& L, float ox, float yb, float fs, bool root) {
        bool here = focused && path == doc->c.path;
        if (s.el.empty() && !root) {
            ImU32 ph = (col & 0x00FFFFFF) | 0x50000000;
            float w = L.w;
            dl->AddRect(ImVec2(ox + 1, yb - fs * 0.62f), ImVec2(ox + w - 1, yb + fs * 0.14f), ph, 2.0f, 0, 1.0f);
        }
        if (here && doc->c.sel >= 0 && doc->c.sel != doc->c.idx) {
            int a = std::min(doc->c.sel, doc->c.idx), b = std::min<int>(std::max(doc->c.sel, doc->c.idx), static_cast<int>(s.el.size()));
            dl->AddRectFilled(ImVec2(ox + L.x[a] - 1, yb - L.asc - 1), ImVec2(ox + L.x[b] + 1, yb + L.desc + 1), IM_COL32(60, 130, 230, 70), 2.0f);
        }
        for (size_t i = 0; i < s.el.size(); ++i) {
            const Elem& e = s.el[i];
            const EL& el = L.el[i];
            float x = ox + L.x[i];
            drawElem(e, el, x, yb, fs);
            for (size_t k = 0; k < e.kids.size(); ++k) {
                path.push_back({static_cast<int>(i), static_cast<int>(k)});
                drawSeq(e.kids[k], el.kids[k], x + el.kpos[k].x, yb + el.kpos[k].y, el.fsKid, false);
                path.pop_back();
            }
        }
        if (here) {
            int idx = std::min<int>(doc->c.idx, static_cast<int>(s.el.size()));
            float cx = ox + L.x[idx];
            caretX = cx;
            dl->AddLine(ImVec2(cx, yb - L.asc - 1), ImVec2(cx, yb + L.desc + 1), IM_COL32(30, 30, 30, 255), 1.6f);
        }
    }
};

bool hitSeq(const Seq& s, const SL& L, float ox, float yb, ImVec2 m, std::vector<std::pair<int, int>>& path, int& idx) {
    for (size_t i = 0; i < s.el.size(); ++i) {
        const EL& el = L.el[i];
        float x = ox + L.x[i];
        if (s.el[i].kids.empty()) continue;
        if (m.x < x || m.x > x + el.w || m.y < yb - el.asc - 3 || m.y > yb + el.desc + 3) continue;
        for (size_t k = 0; k < s.el[i].kids.size(); ++k) {
            const SL& kl = el.kids[k];
            float kx = x + el.kpos[k].x, ky = yb + el.kpos[k].y;
            if (m.x >= kx - 3 && m.x <= kx + kl.w + 3 && m.y >= ky - kl.asc - 3 && m.y <= ky + kl.desc + 3) {
                path.push_back({static_cast<int>(i), static_cast<int>(k)});
                return hitSeq(s.el[i].kids[k], kl, kx, ky, m, path, idx);
            }
        }
    }
    int n = static_cast<int>(s.el.size());
    idx = 0;
    for (int i = 0; i < n; ++i)
        if (m.x > ox + L.x[i] + L.el[i].w * 0.5f) idx = i + 1;
    return true;
}
}  // namespace

Size measure(const Doc& d, float fs) {
    SL L = layoutSeq(d.root, fs, true);
    return {L.w, L.asc, L.desc};
}

void draw(ImDrawList* dl, const Doc& d, float ox, float oy, float fs, ImU32 col, bool focused, float* caretX) {
    SL L = layoutSeq(d.root, fs, true);
    Painter p{dl, col, &d, focused, -1, {}, fs};
    p.drawSeq(d.root, L, ox, oy, fs, true);
    if (caretX) *caretX = p.caretX;
}

bool hit(const Doc& d, float ox, float oy, float fs, ImVec2 mouse, Caret& out) {
    SL L = layoutSeq(d.root, fs, true);
    Caret c;
    c.sel = -1;
    if (!hitSeq(d.root, L, ox, oy, mouse, c.path, c.idx)) return false;
    out = c;
    return true;
}
}  // namespace mathview
