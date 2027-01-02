# Vulkan Graphing Calculator

This is a graphing calculator, similar to Desmos. It has a **Real** mode and a **Complex** mode.
You write math in a math editor. The program compiles each plot into a GPU shader at run time (shaderc).
Thus it can show complex functions, fractals and infinite series in real time.

## Build (Windows)
You must have:
- Visual Studio
- CMake 3.24 or later
- git
- LunarG Vulkan SDK (it includes shaderc)

Run these commands in the project folder:

    cmake -B build
    cmake --build build --config Release
    build\Release\graphcalc.exe

## Operation
The toolbar is at the top. The side panel has one card for each expression. The bottom bar has the zoom controls.

| Toolbar item | Function |
|---|---|
| **Real**, **Complex** | select the mode |
| **Graph settings** | grid, axes, polar grid, analysis switches, *Max terms*, reset view |
| **App settings** | dark mode, side panel, LaTeX source, interface size, panel width, zoom smoothing |
| **Keys** | list of key bindings |
| **+ Line**, **+ Table** | add a line or a table of points |
| **Insert**, **Examples** | open a menu with columns and a search box |

- A switch turns a function on or off. A button does one action. A slider has a track and a round handle.
- In a menu, type to search. Press Enter to take the first match. Press Esc to close the menu.
- Each unknown letter (`a`, `b`, `r`) gets a slider. `a=2` defines a constant with a slider.
- The box before a slider shows the value. Type an exact number and press Enter. The slider range grows if necessary.
- Mouse: drag to move the view. Turn the wheel to zoom at the pointer.

### Interface size
- Hold Ctrl and turn the wheel. You can also hold Ctrl and drag up or down with the middle button.
- The size is from 70% to 200%.
- Drag the right edge of the side panel to change its width.
- The program keeps these settings in the settings file.

### Keys
| Key | Function |
|---|---|
| Ctrl+I | **Insert** menu, while you type in a math box or a LaTeX box |
| Ctrl+E | **Examples** menu |
| Ctrl+D | dark mode |
| Ctrl+B | show or hide the side panel. Tab also does this outside a text box. |
| Ctrl+`=`, Ctrl+`-`, Ctrl+0 | larger, smaller, normal interface |
| WASD or arrows, Q and E, R | move the view, zoom, reset |

## Settings file
The program saves your settings in a JSON file. It loads them at the next start.

| System | File |
|---|---|
| Windows | `%APPDATA%\graphcalc\settings.json` |
| Linux | `~/.config/graphcalc/settings.json` |

- The file holds the theme, sizes, mode, window size, graph switches and *Max terms*.
- It does not hold your expressions or the view.
- The program saves a change when it next waits for input, and when you close it.
- A command line option also changes the saved value. For example, `--dark` stays after the next start.
- **App settings** shows the file path. **Default settings** sets all values again, but keeps the mode.
- If a value is incorrect, the program uses the default for that value.
- If the file is not correct JSON, the program uses all defaults and replaces the file.

## Graph files
A graph file is a JSON array with one object:

    [
    {
      "mode": "real",
      "graph_settings": {"grid": true, "max_terms": 2000, "view": {"x": 0, "y": 0, "span": 10}},
      "parameters": {
        "a": {"value": 1, "range": {"min": -10, "max": 10}, "mode": "loop", "time": 4}
      },
      "1": {"latex": "y=a\\sin x", "color": [0.18, 0.44, 0.72], "width": 2.5}
    }
    ]

| Key | Contents |
|---|---|
| `mode` | `real` or `complex` |
| `graph_settings` | grid, axes, polar grid, mouse trace, common region, corners, intersections, *Max terms*, view |
| `parameters` | each slider: value, range, animation mode (`loop`, `pingpong`, `once`) and time |
| `"1"`, `"2"`, ... | each line: LaTeX, color, width, visibility, styles, ranges, moving point and all switches |

- The program writes all keys. The example shows only some of them.
- In a file that you write by hand, you can omit all keys of a line except `latex`.
- The program ignores unknown keys. An incorrect value gets the default.
- An old file with only an array of LaTeX strings also loads.
- The numbers of the lines set their order.

| Action | Key | Result |
|---|---|---|
| **File > Save** | Ctrl+S | writes the current file. The first time, it asks for a name. |
| **File > Save as...** | Ctrl+Shift+S | asks for a name. This file becomes the current file. |
| **File > Export...** | | writes a copy. The current file does not change. |
| **File > Import...** | Ctrl+O | replaces the lines with the lines of a file |

- The first folder is `Documents/graphcalc`.
- You can drop a file on the window. The **Import** window opens for it.
- Select **Add to the current lines** to keep your lines.
- The program asks before it replaces a file or unsaved lines.
- The window title shows the current file. A `*` shows unsaved changes.
- The file does not hold app settings such as the theme. It does not hold a running animation.
- A view in the file replaces your view. A file changes the graph switches of your settings.
- **Add to the current lines** keeps your mode, view and graph switches. Your sliders keep their values.
- In a file that you write by hand, write each backslash twice.
- A file can have a maximum of 500 lines.
- The program does not ask when you close it or load an example. Save your work first.

## Movable points
A point with a ring can move. Drag it with the mouse. The line, or the slider, changes.

| Line | What changes |
|---|---|
| `(1,2)` | the two numbers |
| `(a,b)` with `a=1` | the constants or sliders |
| `(a,f(a))` | `a`. The point stays on the graph. |
| `([1,2],[3,4])`, `(L,M)` with number lists | the item of the list |

A computed coordinate without a slider does not change. Intersection marks and solutions cannot move.

## Moving point and animation
- Select **Point** below a graph, a parametric curve or a polar curve. A point shows on the curve.
- The slider moves the point along `x`, `t` or `theta`. A label shows the coordinates and the slope.
- Select **Tangent** or **Normal** to show these lines.
- Each slider has a **Play** button. Select *Loop*, *Ping-pong* or *Once*.
- The time value sets the duration of one pass.
- An animation of `a=2` changes the number in the line. It stops while you edit that line.

## Math editor
You do not need LaTeX. The editor draws the math while you type.
Click a box to edit it. Click in a fraction, exponent or limit to put the cursor there. Drag to select.

The editor makes structures automatically:

| You type | You get | The cursor goes to |
|---|---|---|
| `sum`, `prod` | Σ or Π with limits (`n=1` is selected) | the lower limit |
| `int` | ∫ with limits 0 and 1 | the lower limit |
| `lim` | lim with x→0 | the limit condition |
| `ddx`, `pdx` | d/dx, ∂/∂x | after the operator |
| `esc`, `iter` | loop operator with start value, count and `( )` | the start value |
| `sqrt`, `frac`, `abs`, `floor`, `ceil`, `conj` | root, fraction, bars, brackets, overline | the inside |
| `^`, `_` | exponent, subscript | the inside |
| `/` | a fraction. The item before it becomes the numerator. | the denominator |
| `(` and `)` | a pair of parentheses | `)` goes out of the pair |
| `[` and `]` | a list | `]` goes out of the list |
| `{` and `}` | a pair of braces | `}` goes out of the pair |
| `\|` | absolute value bars. Type `\|` again to go out. | |
| `sin`, `cos`, `ln`, `exp`, `asin`, `mod`, `Re`, `Im` | a function name | after the name |
| `pi`, `tau`, `theta`, `alpha`, `Gamma`, `zeta`, `infinity` | the symbol | after the symbol |
| `and`, `or` | a logic word | after the word |
| `<=`, `>=`, `*`, `->` | ≤, ≥, multiplication dot, arrow | |

A space ends a word. Thus `a theta` gives aθ.

Keys:
- **Tab** goes to the next field (for example, from the lower limit to the upper limit).
- The arrow keys move through the structure. Up and Down go between numerator and denominator, or between limits.
- **Right** at the end of an exponent goes out of it. Until then, the cursor stays in the exponent.
- **Backspace** first goes into a structure, then deletes its content. It removes an empty structure.
- Shift with arrows selects. Ctrl+A, C, X, V select all, copy, cut and paste.
- Enter adds a new line. Esc goes out of the box.

Select the *LaTeX* check box to see and edit the LaTeX source of each line.

## Real mode

| Input | Result |
|---|---|
| `y=\sin(ax)`, `\sin x`, `f(x)=x^2` | graph of a function |
| `x^2+y^2=r^2`, `y\le x-1`, `y>\sin x` | implicit curves and inequalities (GPU) |
| `(\cos t, \sin(2t))` | parametric curve. You can change the range. |
| `(1,2)` | point |
| `\sum_{n=1}^{\infty}\frac1{n^2}` | a line without x shows its value |

## Complex mode
The variable `z` is a point of the plane. A line that contains `z` is a field:
- A complex result gives domain coloring. Other styles are phase, modulus, Re, Im and conformal grid.
- A real result (for example, an escape count) gives a color palette.

A line that uses only `t` is a curve, for example `e^{it}+\frac12e^{6it}`.
You can use `i`, `\overline{z}`, `\operatorname{Re}`, `\operatorname{Im}`, `|z|` and `\operatorname{arg}`.

## Calculus

| Input | Result |
|---|---|
| `\frac{d}{dx}f(x)`, `\frac{d^2}{dx^2}x^3`, `\frac{\partial}{\partial y}(x^2y)` | exact derivative (plots, values and GPU) |
| `f'(x)`, `f''(a)` | derivative of your function `f(x)=...` |
| `\int_{0}^{1}x^2\,dx`, `\int_{-\infty}^{\infty}e^{-x^2}dx` | definite integral. Infinite limits and `\int\int` are permitted. |
| `y=\int_{0}^{x}\sin t\,dt` | area function, shown as a curve |
| `\lim_{x\to 0}\frac{\sin x}{x}`, `\lim_{x\to\infty}`, `\lim_{x\to 0^{+}}` | limit. It can show infinity or "does not exist". |

The `'` character after a function name is the prime.
The CPU calculates limits, only in value lines. Integrals with finite limits also run on the GPU.

## Lists and points

| Input | Result |
|---|---|
| `[1,2,3]`, `L=[4,1,9]` | list, or list definition. The line shows the items. |
| `[1...10]`, `[1,3...9]` | range. The second form sets the step. |
| `2L+1`, `L^2`, `\sqrt{L}`, `f(L)` | the operation applies to each item |
| `\operatorname{total}(L)`, `\operatorname{mean}(L)`, `\operatorname{length}(L)`, `\min(L)`, `\max(L)` | one number |
| `(L,L^2)`, `([1,2,3],[4,5,6])` | points |
| `L[2]`, `L[[1,3]]`, `L[2...4]` | items of a list. The first item has the index 1. |
| `[i^2 for i \\in [1...5]]` | the program calculates the left part for each `i` |
| `\\operatorname{median}(L)`, `\\operatorname{range}(L)` | median, and maximum minus minimum |
| `\\operatorname{dispersion}(L)`, `\\operatorname{stdev}(L)` | population variance, and its square root |

- If two lists have different lengths, the shortest list sets the length.
- `\min` and `\max` with two arguments apply to each item.
- A list can have a maximum of 10000 items.
- An index that is not in the list gives "undefined".
- Define an item with a new name, for example `i_{tem}=L[k]`. An unknown `k` gets a slider.
- A `for` expression must be inside `[ ]`. It can have two variables: `[i+j \for i\in A, j\in B]`.
- Lists do not work in functions, or in plots in Complex mode.
- In the editor, type `[` and `]`. Type the function name.
- In the editor, type `for i in `. Put a space after each word. After an exponent, press Right first.

### Filter, sort and curve families

| Input | Result |
|---|---|
| `L[L>2]`, `L[1<L<5]` | the items where the condition is true |
| `\operatorname{sort}(L)` | the items from small to large |
| `y=[1,2,3]x`, `x^2+y^2=[1,4]` | one curve for each item |

A family has a maximum of 50 curves. A family of implicit curves has a maximum of 16.

## Tables and regression
- Select **+ Table** to add a table of points. The plot changes while you type in a cell.
- For points from lists, select **Connect** to draw lines between them.
- Select **Table** to see the values. You can change the cells if both lists contain only numbers.
- Select a fit: linear, quadratic, cubic or exponential. The program shows the equation and R².
- **Add as line** adds the fit as a new line. An exponential fit needs `y > 0`. Its R² uses the original `y` values.
- For a function, select **Table**. Set the start value and the step. The table has 11 rows.

## Cases
Write `\begin{cases} -x & x<0 \\ x & \text{otherwise} \end{cases}`. Without `&`, the rows are a system.
The editor shows the `&` form with `{ }`.

## Common region and corner points
- **Common region** shows one region where all visible inequality lines are true. Lines with equations stay as they are.
- **Corners** shows the points where two boundaries of a system meet. It does not show a corner inside one `cases` function.

## Rounding and comparison

| Input | Result |
|---|---|
| `\lfloor x\rfloor`, `\lceil x\rceil` | floor and ceiling. You can also type `floor` and `ceil`. |
| `\operatorname{round}(x)`, `\operatorname{round}(x,n)` | nearest integer, or `n` decimal places |
| `\operatorname{approx}(x,y,n)` | true if `|x-y|` is not more than `0.5*10^(-n)` |

- All these functions work on lists.
- A value line shows `true` or `false`. In calculations, true is 1 and false is 0.

## Inequalities
- `<` and `>` show a **dashed** boundary.
- `\le`, `\ge` and `=` show a solid boundary.

The program colors the region in both cases. The CPU calculates the dashed boundary.
For very small details, the dashed boundary can differ from the colored edge by one pixel.

## Systems of inequalities

| Input | Result |
|---|---|
| `x^2+y^2<4, y\ge 0` | all conditions are true (comma or `and`) |
| `x<-1 or x>1` | one or more conditions are true. `and` has priority over `or`. |
| `1<x^2+y^2\le 4` | a chain |

The program colors the combined region. It draws each boundary only where it limits the region.
You can use one equation with inequalities: `x^2+y^2=4, y>0` shows the upper arc.
Equations in one line with commas are not solved. Use a system of equations.

## Systems of equations

Type `system` in the editor. You get a left brace with two rows.

- Press **Down** or **Tab** to go to the next row.
- Press **Enter** to add a row.
- Press **Backspace** in an empty row to remove it.

The program draws each equation and marks the common points. The line shows their coordinates.

- The unknowns are `x` and `y`. A linear system can also have `z`. Other letters get sliders.
- A system can have a maximum of 8 equations.
- An inequality row, for example `x>0`, removes the solutions where it is false.
- The program finds numerical solutions from -20 to 20, and in the current view. So a zoom does not change them.
  Far from the origin, zoom to the area to find more solutions. The list shows the first 30.
- In LaTeX, write `\begin{system} x+y=3 \\ x-y=1 \end{system}`. `cases` without `&` does the same.

### Answers
- A linear system shows one solution, "no solution" or a formula for infinitely many solutions.
  Open **Gauss steps** to see the elimination. A system with three unknowns has no picture.
- The program shows a fraction or a square root when a number matches one, for example `(1+√5)/2`.
  It recognizes the form from the digits. It is not a proof.
- Click a mark to copy it. **Copy** copies the full answer.
- With a slider, select **Count solutions**. A plot shows the number of solutions in the view for 41 slider values.
- **Intersections** marks where the graphs of different lines meet. It works for functions and equations.

### Linear programming
Add a row `maximize(...)` or `minimize(...)` to a system of linear inequalities.
The program shows the region, the corner points and the optimum.

### Differential systems
Write two rows, `x' = f(x,y)` and `y' = g(x,y)`. The program draws the nullclines.
It marks the equilibrium points and gives their type, for example saddle or stable spiral.
The type comes from the linear part of the system.

## Series
| Input | Result |
|---|---|
| `\\operatorname{taylor}(f,a,n)` | Taylor polynomial of `f` in `x`, at `a`, of order `n` |
| `\\operatorname{maclaurin}(f,n)` | the same at 0 |
| `\\operatorname{fourier}(f,L,n)` | Fourier series on `[-L, L]` with `n` harmonics |

- Use a letter for `n` to get an order slider. The program rounds it.
- The maximum order is 30 for Taylor and 60 for Fourier.
- Taylor needs a function that is smooth at `a`. `Γ`, `ζ`, `floor` and integrals have no series here.

## Differential equations
| Input | Result |
|---|---|
| `y'=x-y` | slope field |
| `system` with rows `y'=x-y`, `y(0)=1` | the field and the solution curve through the point |
| `system` with rows `x'=…`, `y'=…`, `x(0)=1`, `y(0)=0` | direction field and one trajectory |

- To move a solution, write `y(0)=a` and add the point `(0,a)`. Drag the point.
- **Phase portrait** draws many trajectories of a system.
- The method is Runge-Kutta of order 4. A curve stops at an equilibrium or far outside the view.

## Several variables and areas
| Input | Result |
|---|---|
| `\\operatorname{levels}(x^2-y^2)` | level curves with their values |
| `\\operatorname{gradient}(f)` | gradient arrows. A longer arrow is a larger gradient. |
| `\\operatorname{gradient}(f,a,b)` | one vector at the point `(a,b)` |
| `g(x,y)=\\operatorname{dirderiv}(f,u,v)` | derivative along the direction `(u,v)` |

A definite integral in its own line shades the area. Clear **Shade area** to hide it.

## Integrals over regions and paths
| Input | Result |
|---|---|
| `\\iint_{x^2+y^2<1} f \\,dA` | integral over a region. `dx\\,dy` also works. |
| `\\iiint_{x^2+y^2+z^2<1} f \\,dV` | integral over a solid |
| `\\oint_{\\|z-a\\|=r} f \\,dz` | around a circle, counterclockwise. Complex mode. |
| `\\oint_{(\\cos t,\\sin t)} f \\,ds` | along a closed path, `t` from 0 to 2π |
| `\\oint_{(x(t),y(t))} (P,Q) \\,dr` | circulation of a field |

- In the editor, type `iint`, `iiint` or `oint`. The cursor goes to the region or the path.
- A region must be bounded and inside -50 to 50.
- A double integral has about 6 correct digits. A triple integral has about 3 and takes about 0.5 s.
- These integrals work in value lines, not in plots.

## Nabla
Type `nabla`.

| Input | Result |
|---|---|
| `\\nabla f` | gradient arrows |
| `\\nabla\\cdot(P,Q)` | divergence |
| `\\nabla\\times(P,Q)` | curl (the z component) |
| `\\nabla^2 f` | Laplacian |

## Key points
Select **Key points** below a function. It marks zeros, maxima, minima and inflection points in the view.
Click a mark to copy it.

**Key points** also shows asymptotes as dashed lines with their equations.

## Mouse trace
Move the pointer near a curve. A label shows the point, the slope and the curvature.

- The trace works on `y=f(x)` graphs and on parametric, polar and implicit curves.
- For parametric and polar curves, the label also shows `t` or `theta`.
- For implicit curves, the curvature has no sign.
- Clear **Mouse trace** to hide the label.

## Roots and extrema in an interval
| Input | Result |
|---|---|
| `\operatorname{root}(f,a,b)` | the smallest root of `f` on `[a, b]` |
| `\operatorname{argmin}(f,a,b)` | the `x` where `f` is smallest on `[a, b]` |
| `\operatorname{argmax}(f,a,b)` | the `x` where `f` is largest on `[a, b]` |

- The variable is `x`. The limits must be finite.
- Without a result, the value is "undefined".
- These functions work in value lines, graphs, implicit curves and complex pictures.
- The GPU uses float32 and 128 samples. It can miss details that the CPU finds with 1000 samples.
- These functions do not work at float64 or double-double zoom.

## Number formats
A value line has a list of formats. The list shows only the formats that work for that line.

| Format | Result |
|---|---|
| Decimal | 12 digits |
| Fraction | an exact fraction. The sign `≈` shows a fraction or root that only matches the digits. |
| Scientific | for example `1.23456 × 10^5` |
| 32 digits | double-double calculation |

- The last format and exact fractions support `+ - * /`, integer powers, `n!`, finite sums and products, `\sqrt` and your functions.
- A fraction must fit in 64-bit integers. A fraction supports `\sqrt` only for exact squares.

## Series tools
Select **Series tools** below a line with a sum to infinity.

- The panel shows the partial sum, a plot of the partial sums, and the ratio and root tests.
- For a power series in `x`, it also shows the center and the radius of convergence.
- On a graph, a dashed curve shows the partial sum with the selected number of terms.
- The results are numerical estimates. They are not a proof.

## Special functions

| Input | Function |
|---|---|
| `\operatorname{erf}(x)`, `\operatorname{erfc}(x)` | error functions |
| `\operatorname{digamma}(x)`, `\operatorname{Beta}(a,b)` | digamma and Beta |
| `\operatorname{besselj}(n,x)`, `\operatorname{bessely}(n,x)`, `\operatorname{besseli}(n,x)` | Bessel functions |
| `\operatorname{polylog}(s,z)` | polylogarithm |
| `\operatorname{lambertw}(x)`, `\operatorname{lambertwm}(x)` | Lambert W, branches 0 and -1 |
| `\operatorname{elliptick}(m)`, `\operatorname{elliptice}(m)` | complete elliptic integrals |
| `\operatorname{ellipticf}(\phi,m)`, `\operatorname{ellipticeinc}(\phi,m)` | incomplete elliptic integrals |

- The parameter is `m = k^2`.
- These functions run on the CPU. They work in value lines and `y=f(x)` graphs, not in implicit curves or complex pictures.
- Bessel functions of a complex argument need `|z| ≤ 30`. `bessely` needs a positive real argument.
- `polylog` is undefined for very large `|z|`. The limit is approximately 90 to 240.

## Solve

| Input | Result |
|---|---|
| `\\operatorname{solve}(x^2=2,x)` | list of real solutions. Use it in other lines. |
| `S=\\operatorname{solve}(\\{x^2+y^2=9, y=1\\},\\{x,y\\})` | points, and the lists `S_x` and `S_y` |

- One unknown: a polynomial gives all roots. Other functions are searched from -10000 to 10000.
- Two unknowns: the program searches from -50 to 50.

## Complex equations
In Complex mode, `z^5+az-1=0` marks the roots. A system can use `z` and `w`.
With a slider, the small dots show the path of the roots (root locus). The path needs one unknown.
For functions that are not polynomials, the program can miss solutions.

## Zeros, poles and contours

| Input or control | Result |
|---|---|
| **Zeros and poles** below the field line | a ring marks each zero, a cross marks each pole |
| `\oint_{|z-a|=r} f \,dz` | the value, and the circle with arrows in the plot |
| **Show contour** below the integral | shows or hides the curve |
| `\operatorname{residue}(f,a)` | the residue of `f` at `a` |

- A number at a mark shows the order. Point at a mark to see its position.
- The card of a `dz` integral lists the poles inside, their residues and `2πi` times the sum.
- It also shows the winding number of `f`. This is the number of zeros minus the number of poles inside.
- The program searches the visible area. It searches again when the view stops.
- The results are numerical. Very close points, or points near a branch cut, can be missing.
- The search stops at 100 points or after a short time. Zoom in to find more.

## Polar coordinates

| Input | Result |
|---|---|
| `r=1+\cos\theta`, `r=2\sin(a\theta)` | polar curve. You can change the range of θ (automatic by default). |
| `r<1+\cos\theta`, `r^2=\cos(2\theta)`, `r\sin\theta=1` | the program replaces r and θ with x and y, then draws on the GPU |

- A line is polar if it contains `\theta`.
- Without `\theta`, `r` is a usual parameter. For example, `r=2` is a constant.
- `r=f(\theta)` is polar also if another line defines `r`.
- If you define `\theta=...`, θ is a constant and polar coordinates are off.
- `r=f(\theta)` also works in Complex mode. Polar inequalities work only in Real mode.
- For `r<f(\theta)` and `r\le f(\theta)`, the region includes the loops with negative r.
- Other polar inequalities include only r ≥ 0.
- **Auto** sets the range of θ to the period of the curve. Without a period, the range is 0 to 12π.
- **Polar grid** shows circles and rays.

## Piecewise functions and domain restrictions

| Input | Result |
|---|---|
| `y={x<0: -x, 0<=x<2: x^2/2, 2}` | piecewise function |
| `y=\sin x{0<x<6}` | the graph shows only where the conditions are true |

- The first true condition wins.
- The last item without a condition is the default. Without a default, the function has no value elsewhere.
- Write two or more conditions in one pair of braces: `{x>0, y>0}`.
- Restrictions work for curves, inequalities, parametric curves and function definitions.
- Put the restriction after the full relation: `sin(x)=0{0<x<3}`.
- In the editor, `:` and `,` separate the items. Conditions compare the real parts.

## Large operators

    \sum_{n=1}^{\infty} ...     \prod_{n=1}^{\infty} ...     \sum_{n=-\infty}^{\infty} ...
    \operatorname{iter}_{w=w_0}^{N}( f(w) )      apply f N times
    \operatorname{esc}_{w=w_0}^{N}( f(w) )       smooth escape count

An infinite sum or product stops when the terms do not change the result.
It also stops at *Max terms*. A value then shows "not converged".
Limits can be expressions, finite or infinite, in each direction.

- Mandelbrot set: `\operatorname{esc}_{w=0}^{200}\left(w^2+z\right)`
- Julia set: `c=-0.8+0.156i` and `\operatorname{esc}_{w=z}^{200}\left(w^2+c\right)`

## Supported syntax
- Operations: `+ - \cdot \times / \frac{}{} ^ ! |x| \sqrt{} \sqrt[n]{}`
- Implicit multiplication: `2x`, `ab`, `a(b+c)`
- Functions: `\sin \cos \tan \sec \csc \cot \arcsin \arccos \arctan \sinh \cosh \tanh \operatorname{asinh}`
- More functions: `\ln \log \log_{b} \exp \lfloor\rfloor \lceil\rceil \operatorname{round} \operatorname{sign}`
- Also: `\operatorname{mod} \min \max \operatorname{atan2} \Gamma(z) n! \zeta(z)`
- Constants: `e \pi \tau`
- User functions `f(x,y)=...`, Greek letters and subscripts (`a_1`, `\theta`)

## Deep zoom (Complex mode)
The precision changes automatically: float32, then float64 (approximately 1e14x), then double-double (approximately 1e27x).

The two higher levels support only:
- `+ - * /`
- integer powers
- `Re`, `Im`, conjugate, real `|.|`
- all large operators

Thus Mandelbrot, Julia, Burning Ship and Newton work. `sin`, `exp` and `\Gamma` stay at float32.

## Command line
    graphcalc --example Mandelbrot
    graphcalc --open graph.json
    graphcalc --mode real|complex
    graphcalc --expr "<latex>"          (you can use it more than once)
    graphcalc --re <x> --im <y> --span <height>
    graphcalc --tier f32|f64|dd
    graphcalc --polar-grid --common-region --corners
    graphcalc --dark --ui-scale 1.5 --panel-width 520

## Source files
| File | Contents |
|---|---|
| `src/latex.cpp` | parser |
| `src/eval.cpp` | CPU calculation |
| `src/lists.cpp` | lists and ranges |
| `src/fit.cpp`, `src/cases.hpp` | regression and tables; `cases` syntax |
| `src/calculus.cpp` | derivatives |
| `src/contour.cpp` | dashed boundaries |
| `src/analyze.cpp` | type of each line, sliders |
| `src/codegen.cpp` | GLSL generator |
| `src/mathedit.cpp`, `src/mathview.cpp` | math editor: data and view |
| `src/main.cpp` | Vulkan and ImGui application |
| `src/widgets.cpp`, `src/uilogic.hpp`, `src/snippets.hpp` | theme and controls; search and size rules; Insert menu data |
| `src/examples.hpp` | examples |
| `tests/` | parser, editor and GPU tests |
