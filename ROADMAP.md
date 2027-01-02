# ROADMAP — Vulkan Graphing Calculator

**Read this file first.** It is the map of the project. It shows each file, its function and the file to open for each task.
Use it to open only one or two files. The rules for assistants are in `CLAUDE.md`.
To find a symbol, use `tools/where.sh <name>`. To list a file, use `tools/where.sh --list src/x.cpp`.

## 1. The product
A graphing calculator, similar to Desmos, in C++17. The target is Windows (Vulkan, GLFW, Dear ImGui).

It has two modes:
- **Real:** `y=f(x)`, polar and implicit curves, inequalities, parametric curves and values.
- **Complex:** domain coloring, fractals and complex functions.

The user writes math in an editor that shows the result immediately. The program reads each line.
Then it calculates the line on the CPU, or it compiles a **GPU fragment shader** at run time (shaderc).
The program includes infinite sums and products, `iter` and `esc` loops, Γ, ζ and calculus operators.
In Complex mode, the precision changes automatically: float32, float64, double-double (approximately 1e27x zoom).

## 2. Data flow
```
keys/mouse ─► main.cpp mathEditor ─► mathedit::Doc (tree + cursor) ─► Doc::latex() ─► Item.text (LaTeX = primary data)
                         ▲ mathview draws it (layout/draw/hit-test)
Item.text[] ─► calc::analyze() ─► Analysis{LineInfo[], funcs} + ParamMap (sliders)
                 │  (latex.cpp makes the AST; calculus.cpp removes derivatives; analyze.cpp gives each line a type)
                 ├─ CPU path: calc::eval() ─► main.cpp computeOverlays/drawOverlays
                 │             (y=f(x), polar and parametric curves, points, dashed boundaries, axis labels)
                 └─ GPU path: calc::generate() ─► GLSL ─► shaderc ─► VkPipeline (main.cpp buildVariant)
                               (implicit curves and inequalities, complex fields)
                               one UBO for each frame (main.cpp fillUBO) ─► full-screen triangle
```

## 3. Files
```
vk-fractals/
├─ CMakeLists.txt           build: imgui and calc libraries, graphcalc program, test programs
├─ README.md                user documentation
├─ ROADMAP.md               this map
├─ CLAUDE.md                instructions for assistants
├─ TODO.md                  ideas and planned features
├─ tools/where.sh           finds the file and line of a symbol
├─ tools/render_editor.cpp  draws the editor to an image with the real fonts (no GPU)
├─ fonts/                   Lato, STIX Two Text, optional Latin Modern Math, licenses (binary: do not open)
├─ src/
│  ├─ calc.hpp              public interface of the math engine                              ~145 lines
│  ├─ latex.cpp             LaTeX lexer and parser                                           ~830
│  ├─ anim.cpp              parameter animation, traced point and tangent                        ~60
│  ├─ calculus.cpp          symbolic derivatives                                             ~300
│  ├─ contour.cpp           contour lines and dash patterns                                  ~100
│  ├─ eval.cpp              CPU calculation: Γ, ζ, loops, integrals, limits                  ~480
│  ├─ lists.cpp             lists, ranges, list functions                                  ~170
│  ├─ systems.cpp           exact forms, Gauss, linear programming, roots                    ~450
│  ├─ series.cpp            Taylor and Fourier series                                        ~220
│  ├─ flow.cpp              solution curves, levels, asymptotes                                    ~55
│  ├─ integrals.cpp         integrals over regions and closed paths                        ~200
│  ├─ drag.cpp              draggable points                                                 ~170
│  ├─ special.cpp           erf, digamma, Beta, Bessel, polylog, Lambert W, elliptic     ~260
│  ├─ exact.cpp             number formats: fraction, scientific, 32 digits                  ~330
│  ├─ trace.cpp             mouse trace of parametric, polar and implicit curves             ~100
│  ├─ seriestools.cpp       partial sums, ratio and root tests, radius                       ~170
│  ├─ fit.cpp               regression and value tables                                      ~130
│  ├─ cases.hpp             rewrites \begin{cases} for the parser and the editor                ~55
│  ├─ analyze.cpp           line types, constants, sliders, values                           ~340
│  ├─ codegen.cpp           AST to GLSL, shader libraries (3 precision levels)               ~830
│  ├─ mathedit.hpp/.cpp     editor data: tree, cursor, type rules, LaTeX input and output    ~80 / ~780
│  ├─ mathview.hpp/.cpp     editor view: layout, drawing, selection, mouse position          ~15 / ~420
│  ├─ typeset.hpp/.cpp      font variables only                                              ~15 / ~10
│  ├─ widgets.hpp/.cpp      theme colors, switch, slider                                       ~15 / ~160
│  ├─ settings.hpp/.cpp     settings file: JSON text, load, save, user folder                ~35 / ~200
│  ├─ graphfile.hpp/.cpp    graph files: all graph data as JSON, old form, folder             ~70 / ~330
│  ├─ filedialog.hpp/.cpp   file window for Save, Export and Import                          ~40 / ~140
│  ├─ json.hpp              JSON reader and string writer                                    ~120
│  ├─ complexanalysis.cpp   zeros, poles, residues, winding numbers                          ~180
│  ├─ uilogic.hpp           search and size limits (no ImGui)                                    ~30
│  ├─ snippets.hpp          data for the Insert menu                                             ~45
│  ├─ examples.hpp          data for the Examples menu                                       ~75
│  └─ main.cpp              application: Vulkan, user interface, camera, overlays            ~1460
└─ tests/
   ├─ calc_tests.cpp        parser, calculation and line-type tests (no GPU)
   ├─ mathedit_tests.cpp    editor tests: LaTeX conversion and typing
   └─ gpu_probe_tests.cpp   compares GPU results with CPU results
```
CMake libraries:
- `calc` = latex, anim, calculus, contour, eval, lists, fit, systems, drag, series, flow, integrals, special, exact, trace, seriestools, analyze, codegen, mathedit, settings (no user interface, no Vulkan).
- `graphcalc` = main, typeset, mathview, widgets, with imgui, glfw, Vulkan and shaderc.

## 4. File details

### src/calc.hpp — public interface (namespace `calc`)
- AST: `enum class K` (Num, Var, Neg, Add, Sub, Mul, Div, Pow, Func, Call, Sum, Prod, Iter, Esc, Abs, Fact, Rel,
  Tuple, Deriv, Int, Limit, And, Piece, Or, Not, List, Range, Reduce, Index, For, Solve, Goal, Series, Plot, RegionInt, PathInt), `struct Node{k,num,id,name,a}`, `mk()`, `intern()`.
- `Deriv`, `Int`, `Limit`: `name` is the bound variable. `num` is the derivative order or the limit side.
- `Call` with `num>0` is `f'(x)`.
- Built-in functions: `enum F`, `funcId()`, `funcName()`.
- Parser: `ParseError`, `Context`, `Parsed`, `parseLine()`, `definedFunc()`.
- Calculus: `differentiate`, `expandCalculus`, `hasCalculus`, `substituteVars`.
- Contours: `Polyline`, `contourLines`, `dashPolyline`.
- Helpers: `freeVars`, `dependsOn`, `realValued`, `intLiteral`, `isInfinity`.
- Calculation: `UserFunc`, `Env`, `eval()`, `evalCondition()`, `gammaC`, `zetaC`, `zetaCoeffs`, `fmtValue`, `fmtExact`.
- Document: `ParamState`, `ParamMap`, `enum LT` (Empty, Error, Value, Const, FuncDef, Curve, Implicit, Field,
  Parametric, Point, Polar, List, Family, System, Flow, Gradient, Levels), `Edge`, `LineInfo`, `Analysis`, `analyze()`.
- Lists: `ListMap`, `ListValue`, `usesLists`, `isListValued`, `evalList`, `fmtList`, `fmtBool`, `isBoolean`.
- `solveSystem` searches a fixed area and the view. Its tolerances are relative to the point, not to the view.
- Solvers: `exactForm`, `solveLinear`, `solveLinearProgram`, `polynomialRoots`, `solveOne`, `solveComplex`,
  `equilibriumKind`, `SystemInfo`.
- Integrals and key points: `evalRegionIntegral`, `evalPathIntegral`, `keyPoints`.
- Search: `K::Search` (`root`, `argmin`, `argmax`). Graph tools: `asymptotes`, `curvature`.
- Special functions: `erfC`, `digammaC`, `betaC`, `besselJ`, `polylogC`, `lambertW`, `ellipticK`, `cpuOnlyFunc`.
- Analysis tools: `formatValue`, `traceParametric`, `traceImplicit`, `findSeries`, `analyzeSeries`.
- Series and flows: `expandSeries`, `replaceSeries`, `traceFlow`, `levelValues`.
- Regions: `intersectRegions`, `solveSystem`, `cornerPoints`, `polarPeriod`. Tables: `fitCurve`, `tableLatex`, `literalTable`.
- GLSL: `enum Tier{F32,F64,DD}`, `GenRequest`, `GenResult`, `generate()`, `vertexShaderSource()`.
- Open this file to add a public type or function, or to change a shared structure.

### src/latex.cpp — parser
- `lex()` makes tokens: numbers, one-letter names, commands. It ignores `\left` and `\right`.
- Parser order: `system → relation → additive → term → unary → power → postfix → primary`.
- `term()` and `startsFactor()` do implicit multiplication. `monomialArg()` reads arguments without parentheses.
- `funcApp()` reads functions (`\sin^2`, `\log_b`). `bigOp()` reads `\sum`, `\prod`, `iter`, `esc`.
- `identName()` makes names such as `a_12`. It does not keep the braces of `a_{12}`.
- Calculus: `tryDerivative`, `integral()`, `limitOp()`, primes in `primary()`.
  `integral()` finds its `d<variable>` first. Nested integrals get the differentials from the inside out.
- Piecewise: `primary()` reads `\{c:v, default\}`. `restrict()` reads `expr\{conditions\}`.
- Systems: `system()` joins relations with `,`, `\land`, `\lor`. Chains become `And`.
- Open this file for new syntax, a precedence problem or a parse error.

### src/anim.cpp — animation and trace
- `animStart`, `animStep` (loop, ping-pong, once). `curveFrame` gives the point and the unit tangent. A corner has no tangent.
- `main.cpp`: `stepAnimations`, `animControls`, `traceRange`, `traceable`. The point is part of `computeOverlays`.

### src/calculus.cpp — derivatives
- `diffN` contains the rules. It puts user functions inline. It uses the Leibniz rule for integrals.
- `expandN` replaces each derivative node. `subst` replaces variables and obeys bound variables.
- `analyze.cpp` calls it after the parser. Thus `eval.cpp` and `codegen.cpp` never get a derivative.
- Not supported: Γ, ζ, arg, `iter`, `esc`, limits, factorial. The program shows an error message.

### src/contour.cpp — contours and dashes
- `contourLines` finds the zero line of a function with marching squares. It skips cells without a value.
- `dashPolyline` cuts a line into dashes by its true length.

### src/eval.cpp — CPU calculation
- `eval()`, `evalFunc()`, `evalLoop()` (sum, product, `iter`, `esc`), `powC()` (powers and exact roots), `Bind`.
- `evalCond`: `And`, `Or`, `Not` and relations. It compares real parts.
- `K::Piece`: the first true condition wins. Without a default, the result is NaN.
- `evalIntegral`: adaptive Gauss–Kronrod. It sets `Env::truncated` if the result does not converge.
- `evalSearch`: `root`, `argmin`, `argmax` with samples, bisection and golden-section search.
- `evalLimit`: one or two sides, ±∞, Richardson extrapolation. It can report "does not exist".
- `gammaC`, `zetaC`, `zetaCoeffs`, `fmtValue`.
- The GPU equivalents are in `codegen.cpp`.

### src/lists.cpp — lists
- `evalList` replaces each list part with a placeholder variable. Then `eval` runs once for each index.
- A list function (`Reduce`) gives one number. The shortest list sets the length.
- `Index` starts at 1. `For` runs its body once for each item. All `for` loops share a limit of 200000 steps.
- `approx` and `round(x,n)` are not new node types. `latex.cpp` builds them from older nodes, so the GPU supports them.
- `eval.cpp` and `codegen.cpp` do not know lists. `listMember` makes each curve of a family.

### src/analyze.cpp — line analysis
- `analyze()` reads each line and gives it an `LT` type. It makes sliders for unknown letters.
  It calculates constants and value lines on the CPU. It removes parameters that are no longer in use.
- Families: the source line becomes `LT::Family`. The members are after the source lines in `Analysis::lines`.
  `LineInfo::owner` gives the source line. Use it for color, width and visibility.
- `LT::System`: a system line with two or more equations. Each equation is a member with `owner`.
- Lists: a definition with a list result is `LT::List`. A point line with lists sets `listPoints` and `points`.
- Polar: a line with `theta` is `LT::Polar` if it is `r=f(theta)`. In other relations, it replaces
  `r` with `sqrt(x^2+y^2)` and `theta` with `atan2(y,x)`. `definedNames` stops this for user constants.
- Systems: `collectEdges` makes one boundary for each relation, with the condition where it applies.
  `LineInfo::region` is the logic tree of the colored region. Two equations in a comma line give an error.
- Open this file to change how a line is interpreted.

### src/codegen.cpp — GLSL generator
- Shader libraries: `kHeader` (UBO layout), `kComplexLib`, `kRealLib`, `kDoubleLib`, `kDDLib`, `kShadeLib`.
- `class Gen`: `run()`, `ex()`, `func()`, `call()`, `loop()`, `cond()`, `piece()`, `var()`, `need()`,
  `realMain()` (implicit shader), `complexMain()` (field shader).
- Integrals use 24 panels with 5 points each. They work only with finite limits and float32. Limits are CPU only.
- Strict relations have no GPU boundary line. `distanceFunction` makes the line width for implicit curves.
  It draws a pixel only if it finds a zero near it, by a sign change or a touching root. Fast growth needs this.
- Open this file for new GPU functions, colors, precision levels or UBO fields.

### src/mathedit.hpp / mathedit.cpp — editor data
- Tree: `enum T` (Char, Name, Frac, Sup, Sub, Sqrt, BigOp, Paren, Abs, Floor, Ceil, Over, Brace, Bracket, Raw),
  `Elem`, `Seq`, `Caret`. `BigOp` is sum, prod, int, lim, esc or iter.
  `Bracket` is a list.
  `System` has one slot for each row. `newRow` adds a row.
- `class Doc`: `setLatex`, `latex`, `typeText`, `backspace`, `del`, cursor movement, selection, `insertLatex`.
- `expandWord` changes typed words into structures and symbols. A typed space ends a word (`brk`).
- `makeFraction`, `insertScript`, `exitParen`, `exitDelim`, `toggleAbs`, `enterSlot`, `delSel`.
- LaTeX: `toLatex`, `fromLatex`, `readSeq`.
- Open this file for type rules, cursor movement or LaTeX input and output.

### src/mathview.hpp / mathview.cpp — editor view
- `layoutSeq` and `layoutElem` calculate boxes. `Painter` draws them. `measure()`, `draw()`, `hit()`.
- `opGlyph` selects large symbols (Σ, Π, ∫). `charFace` selects the font of small symbols.
- The integral has its limits at the side. `lim` has one field below.
- Visual check: `tools/render_editor.cpp`. Font rules: `CLAUDE.md`.

### src/typeset.hpp / typeset.cpp
- Only the font variables `fontUp`, `fontIt`, `fontSym`, `fontOp`, `fontOpSym`, `fontMath`, `fontOpMath`, `greekFont`.

### src/examples.hpp
- `struct Example{group,name,complexMode,lines,cx,cy,span}` and `examples()`. The lines are LaTeX.

### src/main.cpp — application (`class App`)

| Section | Contents |
|---|---|
| top | `exeDir`, `findMathFont`, double-double for the camera, `UBO`, `Item`, `Options`, `App` data |
| window | `initWindow`, `onKey` |
| camera | zoom, pan, `update` |
| document | `addItem`, `setMode`, animation functions, `loadExample`, `reanalyze` |
| compile | `compileGlsl`, `buildVariant`, `maybeBuild`, `pickTier` |
| imgui | `setTheme`, `changeScale`, `applyScale`, `loadFonts`, `initImGui`, `insertSnippet`, `mathEditor` |
| toolbar | `picker`, `shortcuts`, `graphMenu`, `appMenu`, `buildToolbar`, `panelGrip`, `buildSidebar`, `buildBottomBar` |
| overlays | `computeOverlays` (curves, points, dashes, traced point), `drawOverlays` |
| vulkan | device, swapchain, pipelines, commands |
| drawing | `fillUBO`, `drawFrame`, `loop`, `cleanup`, `main()` (command line) |

### tests/
- `calc_tests.cpp`: `check(latex, complexMode, re, im, tol, terms, vars)` and more test blocks. Links `calc` only.
- `mathedit_tests.cpp`: `roundTrip()` (LaTeX to tree to LaTeX) and `expect()` (typing). `\t` is Tab,
  `\b` is Backspace, `\x01` to `\x04` are arrows. Links `calc` only.
- `gpu_probe_tests.cpp`: needs a Vulkan driver. The software driver lavapipe is sufficient
  (`VK_ICD_FILENAMES=.../lvp_icd.json`). It compares GPU and CPU results with `GenRequest::probe`.
  It also examines pixels of inequality systems.

### New analysis files
- `special.cpp`: CPU only. `analyze.cpp` rejects these functions in lines that the GPU draws.
- `exact.cpp`: calculates the tree again with rationals or double-doubles. A decimal `Num` node keeps its text in `name`.
- `trace.cpp`: finds the nearest curve point. `main.cpp` `traceOther` calls it.
- `seriestools.cpp`: uses logarithms of the terms, so factorials do not overflow.

## 5. Task → where to look

| Task | Open |
|---|---|
| Inequality systems | latex.cpp `system()`, analyze.cpp `collectEdges`, codegen.cpp `realMain`, main.cpp `computeOverlays` |
| Dashed boundaries | contour.cpp, main.cpp `computeOverlays`, codegen.cpp `realMain` |
| Polar coordinates | analyze.cpp, main.cpp `computeOverlays` |
| Piecewise functions, restrictions | latex.cpp `restrict`, eval.cpp `evalCond`, codegen.cpp `Gen::piece`, mathedit.cpp, mathview.cpp |
| Derivatives, integrals, limits | calculus.cpp, eval.cpp, latex.cpp, codegen.cpp `Gen::loop` |
| Lists, ranges, point lists | lists.cpp, latex.cpp `list()`, analyze.cpp |
| Regression, value tables | fit.cpp, main.cpp `pointTools`, `showFunctionTable` |
| Common region, corners, polar grid | analyze.cpp, contour.cpp, main.cpp `mergeRegions`, `drawOverlays` |
| Systems of equations, solve, complex roots | systems.cpp, cases.hpp, analyze.cpp, contour.cpp `solveSystem`, main.cpp `systemOverlay`, mathedit.cpp `System` |
| Draggable points | drag.cpp `dragPoint`, main.cpp `movePoints` |
| Taylor, Fourier | latex.cpp `tool`, series.cpp, analyze.cpp |
| Slope fields, gradient, level curves, area | flow.cpp, main.cpp `flowOverlay`, `gradientOverlay`, `levelOverlay`, `areaOverlay` |
| `iint`, `iiint`, `oint`, `nabla` | latex.cpp, integrals.cpp, mathedit.cpp, mathview.cpp |
| Key points, asymptotes | flow.cpp `keyPoints`, `asymptotes`, main.cpp `keyOverlay` |
| Mouse trace | main.cpp `drawMouseTrace`, `traceOther`, trace.cpp |
| Special functions | special.cpp, eval.cpp `evalFunc` |
| Number formats | exact.cpp, main.cpp `valueRow` |
| Series tools | seriestools.cpp, main.cpp `seriesPanel`, `partialOverlay` |
| `root`, `argmin`, `argmax` | latex.cpp `tool`, eval.cpp `evalSearch` |
| Add a math function | latex.cpp, calc.hpp `enum F`, eval.cpp `evalFunc`, codegen.cpp `Gen::func`, mathedit.cpp |
| New syntax or parse error | latex.cpp `Parser` |
| Large operator or fractal loop | latex.cpp `bigOp`, eval.cpp `evalLoop`, codegen.cpp `Gen::loop`, mathedit.cpp `expandWord` |
| Incorrect number | eval.cpp (CPU) or codegen.cpp libraries (GPU) |
| Editor type rule or navigation | mathedit.cpp |
| Editor appearance or mouse position | mathview.cpp |
| Editor keys, mouse, clipboard, focus | main.cpp `mathEditor`, `buildSidebar` |
| Animation, moving point, tangent | anim.cpp, main.cpp `stepAnimations`, `buildSidebar`, `computeOverlays` |
| Sliders and parameters | analyze.cpp, main.cpp `buildSidebar`, `fillUBO` |
| Colors, palettes, grid | codegen.cpp `kShadeLib`, main.cpp `fillUBO` |
| Precision and deep zoom | codegen.cpp `need`, `kDoubleLib`, `kDDLib`; main.cpp `desiredTier`, `pickTier`, `minSpan` |
| Camera, zoom, pan | main.cpp camera section |
| Curves, points, axis labels | main.cpp overlays section |
| Examples menu | examples.hpp |
| Insert menu | snippets.hpp, main.cpp `picker` |
| Toolbar, settings, key bindings | main.cpp `buildToolbar`, `shortcuts` |
| Graph files, Save, Export, Import | graphfile.cpp, filedialog.cpp, main.cpp `saveGraph`, `readGraph`, `askFile` |
| Zeros, poles, residues, contours | complexanalysis.cpp, integrals.cpp `pathPoint`, main.cpp `singularOverlay`, `contourOverlay` |
| Settings file | settings.cpp `fields`, main.cpp `applySettings`, `currentSettings`, `saveSettings` |
| Dark mode | widgets.cpp `palette`, `applyStyle`; codegen.cpp `realMain` (`gv.w`) |
| Interface size, panel width | main.cpp `applyScale`, `loadFonts`, `panelGrip`, uilogic.hpp |
| Vulkan, swapchain, pipelines | main.cpp vulkan and drawing sections |
| Fonts | main.cpp `loadFonts`, typeset.cpp, `fonts/` |
| Command-line options | main.cpp `main()` |
| Build and targets | CMakeLists.txt |
| Plans and ideas | TODO.md |

## 6. Rules that must stay true
- A new property of a line goes in `graphfile::Line`, `readLine`, `toJson`, `currentGraph` and `itemFrom`.
- A new setting goes in `Settings`, `all()`, `fields()`, `applySettings` and `currentSettings`.
- The **UBO layout** must be the same in three places: `kHeader` (codegen.cpp), `struct UBO` (main.cpp) and test code.
- Parameters are complex pairs, two in each `vec4`, with a maximum of 128. Colors are `C[16]`. Styles are `S[16]`.
  `S[0]` is the field style.
- `Item.text` (LaTeX) is the primary data. The editor reads it again when `text != docLatex`.
  Code that changes `text` must write LaTeX that `mathedit` can read.
- In Real mode, the CPU draws explicit, polar and parametric curves, points and dashed boundaries.
  The GPU draws implicit curves and inequality regions.
- Complex mode shows only the first visible field.
- The program draws only when necessary. Input sets `wake`. `loop()` waits in `glfwWaitEvents`.
- `Gen::need()` controls precision support. float64 and double-double permit only `+ − × ÷`, integer powers,
  Re, Im, conjugate, real `|·|` and loops.
- The build needs CMake 3.24 or later, the Vulkan SDK (shaderc_combined) and git.
  FetchContent gets GLFW 3.4 and Dear ImGui v1.91.9.
- Do not use `near` or `far` as names. `windows.h` defines them as empty macros.

## 7. Known problems
The last Linux checks were successful: `calc_tests`, `mathedit_tests` and 977 GPU comparisons (lavapipe).
The user interface ran on Linux (Xvfb). The Windows build was not examined.

1. Variable exponents (`z^n` with a loop variable) do not work at float64 or double-double. They work at float32.
2. The editor shows `\sqrt[n]{x}` as raw text. Selection works only in one sequence.
3. Calculus:
   - Limits work only in value lines.
   - Derivatives of Γ, ζ, arg, `iter`, `esc` and limits do not work.
   - Indefinite integrals do not work. Write `\int_0^x`.
   - GPU integrals need finite limits and smooth functions.
   - Special functions do not run on the GPU.
   - Some difficult integrals show "not converged".
   - `root`, `argmin` and `argmax` use 1000 samples. They can miss narrow details. The GPU uses 128 samples.
   - The asymptote search can miss a very weak growth. Series tools can give "no limit found" for irregular terms.
4. Lists do not work in functions, sums or integrals.
   The GPU draws a maximum of 16 relations.
   **Corners** does not find a corner inside one boundary.
5. Region integrals run on each analysis. A triple integral can make typing slow.
