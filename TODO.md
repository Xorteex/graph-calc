# TODO — ideas and planned features

This is the main list of the project. `[ ]` shows an open item. `[x]` shows a completed item.
`ROADMAP.md` §5 shows which files each task changes.
Keep this file correct. Mark completed work. Add one line for each new idea.

Priorities:
1. Complete real analysis.
2. Complete complex analysis.
3. Add geometry.
4. Add 3D real and complex graphics.
5. Correct defects and increase speed.
6. Improve the quality of life (do small items between the large items).

---

## 1. Real analysis
Goal: include all tools of a calculus or real-analysis course. The user types math and sees the plot immediately.

Next items: complex analysis (§2). The 3D item needs §4 first.

**Curves and relations**
- [x] Piecewise functions, restrictions and `\begin{cases}`. Open: a multi-row editor element.
- [x] Polar curves, inequalities with negative r, polar grid, automatic θ range.
- [x] Inequality systems, common region of all lines, corner points. Open: corners inside one `cases` boundary.
- [x] Moving point on graphs, parametric and polar curves, with coordinates, slope, tangent and normal.
- [x] Better implicit lines: repeated factors and thin details. Surfaces are in §4.
- [x] Lists: index, filters, sort, `for`, statistics, points, lines between points, curve families.
- [x] Value tables with plots. Regression (linear, quadratic, cubic, exponential) and R².

**Systems of equations**
- [x] Syntax: `system` in the editor, `\begin{system}` or `cases` without `&`. Rows with a left brace.
  Numerical solutions in the view. Open: matrix elements (they use the same row model).
- [x] Linear systems: one, many or no solution. Gauss steps. Lines in 2D.
- [ ] Planes and the solution in 3D. This needs the 3D graphics of §4.
- [x] Nonlinear systems: intersections in the view. Recognized fractions and square roots.
  Open: exact solutions by algebra (resultants or Gröbner bases).
- [x] Intersection marks with click to copy. `solve` makes points available as lists.
  Open: polar and parametric curves.
- [x] Inequality systems: region, corner points, linear programming in x and y.
- [x] `\operatorname{solve}` for one and two unknowns.
- [x] Sliders: solutions move. A plot shows the number of solutions.
- [x] Complex mode: polynomial roots (Aberth), systems in z and w, root locus.
- [x] Differential systems: nullclines and equilibrium types. Open: slope field and solution curves.

**Calculus**
- [x] Derivatives `\frac{d}{dx}`, `f'(x)`, higher order and partial. Open: Γ, ζ, arg, loops, limits.
- [x] Definite and improper integrals. Area below the curve works. Open: indefinite integrals in closed form.
- [x] Plot of the integral function `F(x)=\int_0^x f(t)\,dt`.
- [x] Limits `\lim_{x\to a}`. Open: limits in plots, faster sequence limits `n\to\infty`.
- [x] Taylor and Maclaurin operator with an order slider. Fourier series operator.
- [x] Differential equations: slope field, solution curve of `y'=f(x,y)` (RK4), phase portraits.
  Open: second order equations, three unknowns.
- [x] Several variables: gradient, level curves, directional derivative.

**Symbols that the fonts already contain**
- [x] Use `\oint`, `\iint`, `\iiint` and `\nabla` (contour and multiple integrals, gradient, divergence, curl).
  Open: surface integrals, integrals over regions in plots.

**Analysis tools on a graph**
- [x] Automatic marks: zeros, extrema, inflection points, intersections. Click to copy coordinates.
- [x] Automatic marks for asymptotes (vertical, horizontal, slant) with **Key points**.
- [x] Trace a graph with the mouse. Show `(x, f(x))`, slope and curvature.
  Parametric, polar and implicit curves work also.
- [x] Functions `\operatorname{root}`, `\operatorname{argmin}` and `\operatorname{argmax}` on an interval.
  They run in GPU plots at float32. Open: more samples for narrow details.
- [x] Series tools: partial sums, ratio and root tests, radius of convergence.
- [x] Special functions on the CPU: erf, Bessel, Beta, digamma, polylog, Lambert W, elliptic integrals.
  Open: GPU code, derivatives of digamma, Beta and elliptic integrals.
- [x] Number formats: exact fractions, scientific notation, 32 digits (double-double).
  Open: 32 digits for functions such as `sin`.

---

## 2. Complex analysis
Goal: make Complex mode a tool for study, not only for colors.

- [x] Contour integrals `\oint_\gamma f(z)\,dz` on a closed curve, with the curve in the plot. Residues.
  Open: open curves, and a curve that you draw or drag.
- [x] Find zeros and poles. Show multiplicity and winding numbers.
- [ ] Riemann sphere view and stereographic projection.
- [ ] Conformal mapping view: show the image of a grid, curve or region (two planes side by side).
- [ ] Branch cuts of `\log`, `z^{a}`, `\sqrt[n]{z}`. Analytic continuation along a path.
- [ ] More GPU functions: elliptic, theta, Lambert W, polygamma, Bessel, hypergeometric `_2F_1`, Airy.
- [ ] Power series: convergence disk, Laurent series, partial sums with a slider.
- [ ] Fractals: Julia sets with a point for `c` that you can drag, Newton fractals, Nova, Phoenix, Lyapunov,
  orbit traps.
- [ ] Deep zoom: perturbation theory, series approximation, automatic iteration count.
- [ ] Smooth or histogram coloring. Palettes that the user can change.
- [ ] Plots of `|f|` and `\arg f` along a path. Level curves of Re, Im and modulus.
- [ ] Complex sequences and orbits as points and lines.
- [ ] Variable exponents `z^n` at float64 and double-double (see §5).

---

## 3. Geometry
Goal: constructions such as in Desmos Geometry or GeoGebra, on the same canvas.

- [ ] Basic objects: point, segment, ray, line, circle, arc, polygon, regular polygon, angle.
- [ ] Definitions that depend on each other: `A=(1,2)`, `\operatorname{line}(A,B)`, `\operatorname{circle}(A,B)`,
  `\operatorname{midpoint}(A,B)`.
- [ ] Keep `line`, `ray` and `segment` as objects. Vectors do not replace them.
  A vector is a displacement. A line is a set of points. Constructions need a line object.
  Accept `\operatorname{line}(A,B)` and `\operatorname{line}(A,\vec{v})`.
- [x] Points that you can drag. The program changes their text (as for sliders).
- [ ] Constructions: perpendicular, parallel, angle bisector, tangents, intersections, loci.
- [ ] Labels with measurements: length, distance, angle, area, perimeter, slope.
- [ ] Transformations: translate, rotate, reflect, dilate and their composition.
- [ ] Conic sections from foci, directrix or equation. Show centre, axes and eccentricity.
- [ ] Hyperbolic geometry (Poincaré disk and half-plane) and tilings with Möbius maps.
- [ ] Complex mode: points as complex numbers, Möbius transformations of circles and lines.
- [ ] Text labels, point names, snap to grid or objects, undo and redo for drag operations.

**Vectors and vector math**
- [ ] Vectors `\vec{v}=\langle 3,2\rangle` and `\vec{AB}`. Show them as arrows with labels. Drag the tip.
- [ ] Sum (with construction), difference, scalar multiple, linear combinations with sliders.
- [ ] Magnitude, unit vector, direction angle, polar components.
- [ ] Dot product, angle between vectors, projection and rejection, orthogonality and parallel checks.
- [ ] Cross product (area in 2D, vector in 3D), scalar triple product, volume.
- [ ] Vector equations of lines and planes, distances and intersections.
- [ ] Matrices that act on vectors and shapes `A\vec{v}` (see the matrix block).
- [ ] Vector fields as arrows and streamlines. Divergence and curl.
- [ ] Parser: add `\vec`, `\hat`, `\langle \rangle`. `\cdot` and `\times` must depend on the operand type.
  Today `\times` is a usual multiplication. Add `K::Vec` and `LT::Vector`, and editor accents.

**Matrices and linear algebra**
- [ ] Matrix input as a grid (`pmatrix`, `bmatrix`). Editor element `T::Matrix` with rows, columns and navigation.
- [ ] Parser: the lexer does not accept `&` and `\\` today. Add tokens, `K::Matrix` and matrix values in the calculation.
- [ ] Operations: sum, difference, products, power, transpose, conjugate transpose, inverse, trace, determinant,
  rank, norms, identity and zero matrices.
- [ ] Row reduction (REF and RREF) with steps. Solve `A\vec{x}=\vec{b}`. Null space and column space.
- [ ] Factorizations: LU, QR, Cholesky, eigenvalues, diagonalization, SVD. Characteristic polynomial.
- [ ] Matrix functions: `e^{A}`, `\sin A`, `\sqrt{A}`, large powers.
- [ ] 2D view: a matrix changes a square, grid or shape. Show determinant, eigenvectors and singular vectors.
- [ ] Show linear systems as lines or planes, also systems without a solution.
- [ ] Quadratic forms: conic type, principal axes, definiteness.
- [ ] Transformation matrices: rotation, reflection, shear, scale, projection, composition, homogeneous forms.
- [ ] Applications: Markov chains, least squares, Gram–Schmidt, PCA.
- [ ] GPU: small matrices (`mat2`, `mat3`, `mat4`) in shaders. Large matrices stay on the CPU.
- [ ] Complex matrices (Hermitian, unitary). Möbius maps on the Riemann sphere.

**Trigonometry (complete)**
- [ ] Angle modes: radians, degrees, gradians. `30^\circ` and conversions. The same on CPU and GPU.
- [ ] Unit circle with a point that you can drag. Show all six functions, the reference angle and exact values.
- [ ] All six functions and their inverses, with principal values. Also hyperbolic functions.
- [ ] Graphs with amplitude, period, phase and shift. Sums of sinusoids. Lissajous curves.
- [ ] Triangle solver (SSS, SAS, ASA, AAS, SSA with both solutions), sine and cosine laws, areas, radii.
- [ ] Triangle centres and lines: centroid, orthocentre, circumcentre, incentre, Euler line, medians.
- [ ] Identities: compare `lhs` and `rhs` numerically. Show simplification steps.
- [ ] Equations: all solutions of `\sin x=a` and general solutions. Shade trigonometric inequalities.
- [ ] Polar form, de Moivre and roots of unity on the unit circle.
- [ ] Applications: bearings, elevation angles, projectiles, harmonic motion with a moving point.
- [ ] Spherical trigonometry on the Riemann sphere view.
- [ ] Data model: new types Shape and Label in `calc.hpp` and a small geometry module (CPU only).

---

## 4. 3D real and complex graphics
Goal: surfaces and volumes with an orbit camera, exact and fast.

**Camera and drawing**
- [ ] Orbit, pan and zoom camera, axes widget, perspective and orthographic views, reset.
- [ ] Switch between 2D and 3D. 3D axes with marks and labels.
- [ ] Light (Lambert and specular), optional shadows, transparent surfaces, wireframe.
- [ ] Anti-aliasing and a resolution slider for slow shaders.

**Real 3D**
- [ ] Surfaces `z=f(x,y)` (mesh or ray march).
- [ ] Parametric surfaces and space curves.
- [ ] Implicit surfaces `F(x,y,z)=0` and volumes, with ray marching (`Gen::realMain3D`).
- [ ] Vector fields, level surfaces, slices, surfaces of revolution.
- [ ] Show multiple integrals as volumes and Riemann boxes.

**Complex 3D**
- [ ] Height field of `|f(z)|`, Re or Im with domain coloring.
- [ ] Riemann surfaces of `\sqrt z`, `\log z`, `z^{1/3}` with branch points.
- [ ] Draw `f` on the Riemann sphere.
- [ ] 3D fractals: Mandelbulb, Mandelbox, quaternion Julia slices.
- [ ] Use the precision levels where possible. Start with float32.

**Support work**
- [ ] Add camera and light data to the UBO. Change `kHeader` and `struct UBO` together.
- [ ] Add 3D probes to `gpu_probe_tests.cpp` and compare some images.

---

## 5. Defects and speed

**Known problems (also in ROADMAP §7)**
- [ ] Variable exponents (`z^n`) at float64 and double-double.
- [x] Γ and factorial are undefined at their poles and accurate near them (CPU and GPU).
- [ ] The editor shows `\sqrt[n]{x}` as raw text. Add an `NthRoot` element.
- [ ] Selection works only in one sequence. Add selection across structures.

**Editor**
- [ ] Undo and redo for each line and for the document.
- [x] Save, export and import graphs as JSON files.
- [ ] Recent files. Export PNG and SVG. Ask before close.
- [ ] Automatic completion, bracket highlight, better error positions.
- [ ] Mouse selection across elements. Double click to select a word or structure.
- [x] List of keyboard shortcuts, dark theme, interface size control.

**Speed**
- [ ] Explicit curves use the CPU for each pixel column. Use the GPU or adaptive sampling.
- [ ] Compile shaders in the background. Keep a pipeline cache on disk.
- [ ] If only slider values change, do not analyze again. Update only the UBO.
- [ ] Make shaders smaller: common subexpressions, constant folding, removal of unused functions.
- [ ] Use acceleration for infinite sums and products.
- [ ] Measure frame time at high resolution. Show GPU time also.

**Quality and infrastructure**
- [ ] Automatic build and tests on Windows. Run GPU tests with lavapipe.
- [ ] Add a repository test that compiles every example at every precision level.
- [ ] Remove MSVC warnings. Keep `-Wall -Wextra` clean on Linux and macOS.
- [ ] Keep one definition of the UBO layout. Generate the other one from it.

---

## 6. Quality of life

**Parameters and animation**
- [x] Animate a parameter: play and pause, loop modes (once, loop, ping-pong) and duration.
- [ ] Animation: separate speed range, save the animation settings, animate many points together.
- [ ] A global time variable `\operatorname{time}` with play, pause and reset.
- [ ] Slider options: step, integers only, typed value, lock, reset, arrow keys.
- [ ] Parameter panel: groups, rename in all places, reset to default.

**Lines and layout**
- [ ] Drag lines to change their order. Copy lines. Close groups. Add text notes.
- [ ] Hide or show all lines, show one line only, graph labels, line and point styles.
- [ ] Undo and redo for the document. Prevent an accidental delete.
- [ ] Save automatically and restore the last session. List recent documents.

**Navigation and view**
- [ ] Zoom to fit, zoom to a box, double click to reset, separate x and y scales.
- [ ] Show coordinates at the pointer and copy them. Optional pan inertia.
- [ ] Axis labels in multiples of pi, log axes, grid colors.
- [x] Keep window size, panel width, theme, interface size, mode and options between sessions.

**Input and errors**
- [ ] Completion list for functions and parameters. Bracket highlight.
- [ ] Show errors at the cursor. Suggest a correct name for an unknown one.
- [x] Search and columns in the Examples and Insert menus. Open: recent examples.
- [ ] Keyboard help (F1) and a tip on each control. The **Keys** menu is complete.
- [ ] Interface language option (for example, Russian) with Cyrillic glyphs. Accept non-Latin keyboard layouts safely.

**Output**
- [ ] Export the view as PNG or SVG. Copy the view as an image.
- [ ] Copy a line or the document. Import lines from the clipboard.
- [ ] Share the full state as one command line.

---

## Done
- [x] Lists, ranges and point lists. Statistics `total`, `mean`, `length`, `min`, `max`,
  `median`, `dispersion`, `stdev`, `range`. Index, `for ... \in`, `round(x,n)`, `approx(x,y,n)`.
- [x] Parameter animation and moving point with tangent and normal.
- [x] Inequality systems, polar curves and polar inequalities.
- [x] Piecewise functions and restrictions, with braces in the editor.
- [x] Calculus: derivatives, integrals, limits, editor words `int`, `lim`, `ddx`, `pdx`, `->`.
- [x] Symbols come from the project fonts (see CLAUDE.md). `tools/render_editor.cpp` shows the result.
- [x] Exact fractional powers on CPU and GPU. Algebraic complex `\sqrt{z}`.
- [x] The slider does not damage the definition text (`a_{abc}`, `\theta`, small values).
- [x] GPU comparison test. Accurate `asin` and `acos` on the GPU.
- [x] Removed the unused typesetter from `typeset.cpp`.
- [x] Σ and Π come from the STIX Two Text font.
