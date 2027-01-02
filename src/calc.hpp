// Core of the graphing calculator: LaTeX parser, CPU evaluator, analysis, GLSL code generator.
#pragma once
#include <array>
#include <complex>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace calc {
using cd = std::complex<double>;

// Deriv {body}: d^num/d(name)^num of body.   Int {lo,hi,body}: integral over binder `name`.   Limit {target,body}: lim binder->target,
// num = -1 / 0 / +1 for left / both sides / right.   Deriv and Call with num > 0 (f', f'') exist only until expandCalculus().
// And {c1,c2}: both conditions.   Piece {c1,v1,c2,v2,...[,default]}: first true condition wins, no default -> NaN (undefined).
// List {items}.   Range {first[,second],last}.   Reduce {list}: name = total / mean / median / dispersion / stdev / range / ...
// Index {list, index}: 1-based.   For {body, source}: [body for name \in source].   approx() is a Piece named "approx".
// Solve {f...}: name = the unknowns "x" or "x,y".   Goal {f}: maximize / minimize row of a system.
// Series {f, center or half period, order}: name = taylor / fourier.   Plot {..}: name = gradient {fx, fy[, px, py]} / levels {f}.
// RegionInt {condition, f}: name = "x,y" or "x,y,z".   PathInt {path.., f..}: name = dz / ds / dr, num = kind of path.
// Search {lo,hi,body}: root (num 0), argmin (1) or argmax (2) of body for binder `name` on [lo, hi].
// Conditions are Rel / And nodes (chained comparisons 0<x<5 become And of two Rel); they compare real parts.
enum class K { Num, Var, Neg, Add, Sub, Mul, Div, Pow, Func, Call, Sum, Prod, Iter, Esc, Abs, Fact, Rel, Tuple, Deriv, Int, Limit, And, Piece, Or, Not, List, Range, Reduce, Index, For, Solve, Goal, Series, Plot, RegionInt, PathInt, Search };

enum F {
    F_SIN, F_COS, F_TAN, F_SEC, F_CSC, F_COT, F_ASIN, F_ACOS, F_ATAN, F_SINH, F_COSH, F_TANH,
    F_ASINH, F_ACOSH, F_ATANH, F_EXP, F_LN, F_LOG, F_SQRT, F_ABS, F_RE, F_IM, F_ARG, F_CONJ,
    F_FLOOR, F_CEIL, F_ROUND, F_SIGN, F_GAMMA, F_ZETA, F_MOD, F_MIN, F_MAX, F_ATAN2,
    // CPU only from here (special.cpp)
    F_ERF, F_ERFC, F_DIGAMMA, F_BETA, F_BESSELJ, F_BESSELY, F_BESSELI, F_POLYLOG, F_LAMBERTW, F_LAMBERTWM,
    F_ELLIPK, F_ELLIPE, F_ELLIPF, F_ELLIPEINC, F_COUNT
};
int funcId(const std::string& name);  // -1 if unknown
const char* funcName(int id);
int intern(const std::string& name);  // variable name -> small integer

struct Node;
using NodeP = std::shared_ptr<Node>;
struct Node {
    K k;
    double num = 0;
    int id = -1;                // Func: F_*,  Var: interned name
    std::string name;           // Var/Call/Func name; binder of big operators; relation op; "imp" for implicit Mul
    std::vector<NodeP> a;
    explicit Node(K kk) : k(kk) {}
};
NodeP mk(K k, std::vector<NodeP> a = {}, const std::string& name = "", double num = 0);

struct ParseError : std::runtime_error {
    int pos;
    ParseError(const std::string& m, int p) : std::runtime_error(m), pos(p) {}
};
struct Context { std::set<std::string> funcs; };
struct Parsed { NodeP root; std::string fname; std::vector<std::string> fparams; };
Parsed parseLine(const std::string& latex, const Context& ctx);  // throws ParseError
std::string definedFunc(const std::string& latex);               // "f" if the line is f(x)=..., else ""

// ---- static analysis ----
void freeVars(const Node& n, const std::set<std::string>& bound, std::set<std::string>& out);
bool dependsOn(const Node& n, const std::string& var);
bool realValued(const Node& n, const std::set<std::string>& realVars);
bool intLiteral(const Node& n, int& v);
bool isInfinity(const Node& n);

// ---- symbolic calculus (calculus.cpp) ----
struct UserFunc { std::vector<std::string> params; NodeP body; };
// Derivative of `n` with respect to variable `var` (other variables are constants). Throws std::runtime_error if unsupported.
NodeP differentiate(const NodeP& n, const std::string& var, const std::map<std::string, UserFunc>& funcs);
// Replaces every Deriv node and every f'(x) call by the explicit derivative expression; the result has no Deriv nodes.
NodeP expandCalculus(const NodeP& n, const std::map<std::string, UserFunc>& funcs);
bool hasCalculus(const Node& n);  // contains Deriv or f' calls
NodeP substituteVars(const NodeP& n, const std::map<std::string, NodeP>& m);  // simultaneous substitution, respects bound variables

// ---- contours and dashes (contour.cpp) ----
struct Polyline { std::vector<std::array<double, 2>> pts; bool closed = false; };
// Zero level set of f on [x0,x1]x[y0,y1] with nx*ny cells (marching squares, linear interpolation), joined into polylines.
// f may return NaN where it is undefined (those cells are skipped).
std::vector<Polyline> contourLines(const std::function<double(double, double)>& f, double x0, double y0, double x1, double y1, int nx, int ny);
// Dash pattern by true arc length: `on` drawn, `off` skipped, starting with a dash. Each dash is a short polyline.
std::vector<std::vector<std::array<double, 2>>> dashPolyline(const Polyline& pl, double on, double off);

// ---- animation and curve tracing (anim.cpp) ----
enum AnimMode { ANIM_LOOP, ANIM_PINGPONG, ANIM_ONCE };
struct Anim { bool playing = false; int mode = ANIM_LOOP; double seconds = 4.0; int dir = 1; double value = 0; };  // seconds: one pass lo -> hi
void animStart(Anim& a, double current, double lo, double hi);
void animStep(Anim& a, double lo, double hi, double dt);
struct CurveFrame { bool ok = false, hasTangent = false; double x = 0, y = 0, tx = 1, ty = 0; };  // point and unit tangent
// p(u, x, y) gives the curve point or returns false; h is the step of the numeric derivative.
CurveFrame curveFrame(const std::function<bool(double, double&, double&)>& p, double u, double h);

// ---- CPU evaluation ----
struct Env {
    std::vector<cd> vals;
    std::vector<char> def;
    const std::map<std::string, UserFunc>* funcs = nullptr;
    bool complexMode = false;
    int maxTerms = 2000;
    bool truncated = false;
    int depth = 0;
    std::set<std::string> listNames;  // every name that is a list, also one without a value yet
    int slotCount = 0;                // placeholders of the list evaluator; each needs its own name
    int forSteps = 0;                 // steps of all `for` loops of one evaluation (limits nested loops)
    void set(const std::string& name, cd v);
};
cd eval(const Node& n, Env& env);  // throws std::runtime_error
double realValue(cd v);            // v as a real number; NaN if it has an imaginary part (beyond rounding)
bool evalCondition(const Node& n, Env& env);  // Rel / And / Or / Not; compares real parts, NaN is false
cd gammaC(cd z);
cd zetaC(cd s);
// ---- special functions (special.cpp) ----
cd erfC(cd z);
cd erfcC(cd z);
cd digammaC(cd z);
cd betaC(cd a, cd b);
cd besselJ(cd n, cd z);
cd besselY(cd n, cd z);
cd besselI(cd n, cd z);
cd polylogC(cd s, cd z);
cd lambertW(cd z, int branch);
cd ellipticK(cd m);  // the parameter is m = k^2
cd ellipticE(cd m);
cd ellipticF(cd phi, cd m);
cd ellipticEinc(cd phi, cd m);
bool cpuOnlyFunc(int id);  // no GPU code yet
std::vector<double> zetaCoeffs(int n);  // (d_k - d_n)/d_n, Borwein
std::string fmtValue(cd v, bool complexMode);
std::string fmtExact(double v);  // shortest text that reads back as the same number; never scientific notation

// ---- lists (lists.cpp) ----
using ListMap = std::map<std::string, std::vector<cd>>;
struct ListValue { bool isList = false; std::vector<cd> v; };     // a number is v with one item
bool usesLists(const Node& n, const std::set<std::string>& names);     // contains a list, a list name or a list function
bool isListValued(const Node& n, const std::set<std::string>& names);  // the result is a list
ListValue evalList(const NodeP& n, Env& env, const ListMap& lists);    // throws std::runtime_error
std::string fmtList(const std::vector<cd>& v, bool complexMode, size_t maxShown = 8, bool boolean = false);
// Member i of a curve family: list parts become their item i. `count` becomes the length of the shortest list.
NodeP listMember(const NodeP& n, size_t i, Env& env, const ListMap& lists, const std::set<std::string>& names, size_t& count);
std::string fmtBool(cd v);                                             // "true" / "false" / "undefined"
bool isBoolean(const Node& n, const std::set<std::string>& names);     // made of approx(); `names` = boolean definitions

// ---- document analysis ----
struct ParamState {
    cd v{1.0, 0.0};
    bool slider = true;
    bool autoCreated = false;
    double lo = -10, hi = 10;
};
using ParamMap = std::map<std::string, ParamState>;

// Polar: r=f(theta) (expr = f); drawn on the CPU over the item's theta range. Relations that contain theta in any other form
// (r<f(theta), r^2=cos(2 theta), ...) become Implicit with r -> sqrt(x^2+y^2), theta -> atan2(y,x).
enum class LT { Empty, Error, Value, Const, FuncDef, Curve, Implicit, Field, Parametric, Point, Polar, List, Family, System, Flow, Gradient, Levels };  // Family: a curve with a list; System: two or more equations. Members follow
// One boundary of a system of relations: f = 0 counts only where `cond` holds (that is where it bounds the region).
struct Edge { NodeP f, cond; bool strict = false; };  // strict -> dashed
struct SystemInfo;
struct LineInfo {
    std::shared_ptr<SystemInfo> system;  // LT::System: what the analysis found
    NodeP region;             // system of relations (And / Or): boolean tree of the shaded region
    std::vector<Edge> edges;  // ... and its boundaries; empty for a single relation
    LT type = LT::Empty;
    std::string error;
    int errorPos = -1;
    NodeP ast, expr, lhs, rhs;
    std::string rel;                    // Implicit: = < > <= >=
    std::string name;                   // Const / FuncDef name
    std::vector<std::string> fparams;   // FuncDef
    std::vector<NodeP> tuple;           // Parametric / Point
    bool realField = false;
    bool literal = false;
    std::vector<cd> list;                        // List: the items
    std::vector<std::array<double, 2>> points;   // Point made from lists: the real points
    bool listPoints = false;                     // Point: draw `points`, not `tuple`
    bool boolean = false;                        // Value / Const / List: show as true / false
    int owner = -1;                              // member of a family (or a combined region): the source line
    int familySize = 0;                          // Family: number of members
    cd value;
    bool hasValue = false, truncated = false;
};
struct Analysis {
    std::vector<LineInfo> lines;
    std::map<std::string, UserFunc> funcs;
};
Analysis analyze(const std::vector<std::string>& src, bool complexMode, ParamMap& params, int valueTerms);

// One region for all inequality lines. Lines with equations do not take part. False if there is no inequality.
bool intersectRegions(const std::vector<const LineInfo*>& lines, LineInfo& out);
// Common points (x, y) of the equations f = 0 where `cond` holds, inside the rectangle. `infinite`: the set is not finite.
std::vector<std::array<double, 2>> solveSystem(const std::vector<Edge>& equations, const NodeP& cond, Env env, double x0, double y0, double x1,
                                               double y1, bool& infinite, int cells = 200);
// Points where two boundaries of a region meet, inside the given rectangle.
std::vector<std::array<double, 2>> cornerPoints(const std::vector<Edge>& edges, const NodeP& region, Env env, double x0, double y0, double x1, double y1);
// Smallest multiple of pi (up to 24 pi) after which r = f(theta) draws the same curve again; 0 if there is none.
double polarPeriod(const std::function<double(double)>& r);

// ---- regression and tables (fit.cpp) ----
enum FitKind { FIT_LINEAR, FIT_QUADRATIC, FIT_CUBIC, FIT_EXP };
struct Fit {
    bool ok = false;
    FitKind kind = FIT_LINEAR;
    std::vector<double> c;    // polynomial: c[i] x^i.   Exponential: c[0] e^{c[1] x}
    double r2 = 0;
    std::string latex, error;  // latex is a line that the parser reads
    double value(double x) const;
};
Fit fitCurve(const std::vector<std::array<double, 2>>& points, FitKind kind);
std::string tableLatex(const std::vector<std::array<double, 2>>& points);      // ([x...],[y...])
bool literalTable(const Node& line, std::vector<std::array<double, 2>>& out);  // a table of numbers can be edited

// ---- systems of equations (systems.cpp) ----
std::string exactForm(double x);  // "3/4", "(1+\u221a5)/2", ...; "" if no simple form is recognized
struct LinearResult {
    bool linear = false;
    int kind = 0;  // 0 one solution, 1 infinitely many, 2 none
    std::vector<std::string> steps;  // Gauss-Jordan elimination
    std::vector<double> solution;
    std::string answer;
};
LinearResult solveLinear(const std::vector<NodeP>& f, const std::vector<std::string>& vars, Env env);  // each f = 0
struct LinearProgram {
    bool ok = false;
    std::vector<std::array<double, 2>> corners;
    std::array<double, 2> at{};
    double value = 0;
    std::string answer;
};
// Each constraint is f <= 0, or f = 0 where `equal`. The goal and the constraints are linear in x, y.
LinearProgram solveLinearProgram(const std::vector<Edge>& constraints, const NodeP& goal, bool maximize, const std::vector<bool>& equal, Env env);
bool polynomial(const NodeP& n, const std::string& var, Env& env, std::vector<cd>& coefficients);
std::vector<cd> polynomialRoots(const std::vector<cd>& coefficients);
std::vector<cd> solveOne(const NodeP& f, const std::string& var, Env env, bool complexMode);
std::vector<std::vector<cd>> solveComplex(const std::vector<NodeP>& f, const std::vector<std::string>& vars, Env env);
std::string equilibriumKind(double a, double b, double c, double d);
struct SystemInfo {
    std::vector<std::string> unknowns;
    bool linear = false, differential = false;
    std::vector<std::string> steps;
    std::string answer;                             // linear, linear program or complex roots
    std::vector<std::array<double, 2>> marks;       // points to show that the analysis already knows
    std::vector<std::vector<cd>> roots;             // Complex mode
    std::vector<cd> locus;                          // Complex mode: roots while one slider runs over its range
};

// ---- series (series.cpp) ----
NodeP expandSeries(const Node& series, Env env);      // the polynomial or the trigonometric sum; throws std::runtime_error
NodeP replaceSeries(const NodeP& n, const Env& env);  // expands each Series node

// ---- flows and level curves (flow.cpp) ----
using Field2 = std::function<bool(double x, double y, double& u, double& v)>;  // false where undefined
// The solution curve from (x, y), forwards (+1) or backwards (-1), until it leaves the box or stops.
std::vector<std::array<double, 2>> traceFlow(const Field2& field, double x, double y, int direction, double step, double x0, double y0,
                                             double x1, double y1);
std::vector<double> levelValues(double lo, double hi, int about);  // round numbers between lo and hi

// ---- integrals over regions and closed paths (integrals.cpp) ----
cd evalRegionIntegral(const Node& n, Env& env);
cd evalPathIntegral(const Node& n, Env& env);

// ---- zeros, poles, residues (complexanalysis.cpp) ----
using ComplexFn = std::function<cd(cd)>;
struct Singularity { cd at; int order; };  // order > 0: zero, order < 0: pole
// Zeros and poles in the rectangle. Seeds come from an nx by ny grid. `complete` is false after `seconds` or 100 points.
std::vector<Singularity> findZerosPoles(const ComplexFn& f, double x0, double y0, double x1, double y1, int nx, int ny, double seconds, bool& complete);
bool residueAt(const ComplexFn& f, cd a, cd& out);  // false if no radius gives a stable value
// Turns of f(path(t)) around 0 for t from 0 to 2 pi. False if f is zero or undefined on the path.
bool windingNumber(const ComplexFn& f, const std::function<cd(double)>& path, int& turns);
NodeP findPath(const NodeP& n);                     // the first closed path integral in n; null if there is none
cd pathPoint(const Node& n, Env& env, double t);    // the point of its path; sets t in env

// ---- key points of a graph (flow.cpp) ----
struct GraphPoint { double x, y; const char* kind; };  // "zero", "max", "min", "inflection"
std::vector<GraphPoint> keyPoints(const std::function<double(double)>& f, const std::function<double(double)>& d1,
                                  const std::function<double(double)>& d2, double x0, double x1);  // d2 can be empty

// ---- asymptotes and curvature (flow.cpp) ----
struct Asymptote { bool vertical; double m, b; };  // vertical: x = b.  Else y = m x + b.
// Vertical asymptotes between x0 and x1, then horizontal and slant ones towards -infinity and +infinity.
std::vector<Asymptote> asymptotes(const std::function<double(double)>& f, double x0, double x1);
double curvature(const std::function<double(double)>& f, double x);  // signed, of y = f(x)

// ---- number formats (exact.cpp) ----
enum class NumFormat { Decimal, Fraction, Scientific, Digits32 };
struct Formatted {
    bool ok = false;     // false: this format is not available for this line
    bool exact = true;   // false: a fraction or root that only matches the digits
    std::string text;
};
Formatted formatValue(const Analysis& a, const NodeP& expr, cd value, NumFormat format, bool complexMode, const Env& env);

// ---- trace of curves (trace.cpp) ----
struct TracePoint { bool ok = false; double x = 0, y = 0, u = 0, slope = 0, curvature = 0; };
TracePoint traceParametric(const std::function<bool(double, double&, double&)>& p, double u0, double u1, double mx, double my);
TracePoint traceImplicit(const std::function<double(double, double)>& f, double mx, double my);  // f = 0; curvature >= 0

// ---- series tools (seriestools.cpp) ----
struct SeriesReport {
    bool ok = false;
    std::string variable, verdict;
    double first = 0;
    std::vector<cd> partial;          // S_first, S_first+1, ...
    double ratio = 0, root = 0;       // limits of the two tests; NaN if there is none
    bool power = false;               // a power series in x
    double center = 0, radius = 0;    // radius can be infinity
};
NodeP findSeries(const NodeP& n);  // the first sum with an upper limit of infinity; null if there is none
SeriesReport analyzeSeries(const Node& sum, Env env, int count);

// ---- draggable points (drag.cpp) ----
struct Drag {
    std::map<size_t, std::string> lines;   // new text, by source line
    std::map<std::string, double> params;  // new values of automatic sliders
};
// Point `index` of source line `line` moves to (x, y). `pixel` is the size of a screen pixel: it limits the digits.
// The result is empty if the point cannot move.
Drag dragPoint(const Analysis& a, const std::vector<std::string>& src, const ParamMap& params, size_t line, size_t index, double x, double y,
               double pixel);

// ---- GLSL code generation ----
enum class Tier { F32, F64, DD };
struct GenRequest {
    bool complexMode = false;
    Tier tier = Tier::F32;
    const Analysis* an = nullptr;
    const std::map<std::string, int>* slots = nullptr;  // param name -> slot (complex number each)
    const ParamMap* params = nullptr;
    int fieldLine = -1;                  // complex mode: the line drawn as field
    std::vector<int> relLines;           // real mode: implicit relations to draw
    bool probe = false;                  // testing: output the raw value (R,G) instead of a color
};
struct GenResult { std::string glsl, error; };
GenResult generate(const GenRequest& rq);
std::string vertexShaderSource();
}  // namespace calc
