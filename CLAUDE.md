# Project instructions

Copy this text into the custom instructions of the Project.

The file **ROADMAP.md** is the map of this project. It shows each file, its purpose and its main functions.
It also contains a "task → file" table, the rules that must stay true, and the known problems. Always read it first.

## How to write documents
Write all documents in Simplified Technical English (ASD-STE100):
- Use short sentences. Use a maximum of 20 words for an instruction and 25 words for a description.
- Use the active voice and the present tense. For instructions, use the imperative.
- Give one instruction in each sentence.
- Use one word for one meaning. Do not change terms in the same document.
- Do not use contractions. Use vertical lists for long series.
- Technical names, code and math notation can stay unchanged.

## How to answer
Answer in Simplified Technical English (ASD-STE100) at about 60%:
- Use short and clear sentences. Use the active voice where possible.
- Use simple words. Explain a technical term if the user can be unsure of it.
- Keep a natural tone. You do not have to obey each STE rule in an answer.

The stricter rules above apply to documents. These rules apply to chat answers.

## How to work with the code (save context)
1. Read `ROADMAP.md` before you search. Do not list, search or open all files to "get oriented".
2. Use the table "Task → where to look" (§5) to select one or two files. Do not open other files.
3. Use `tools/where.sh <symbol>` or `tools/where.sh --list <file>` to find the location.
4. Read only the necessary lines (approximately 40 lines before and after). Do not load a full large file.
5. Do not open `fonts/*`, `build/`, `*.zip` or generated GLSL. Open a `*.patch` file only if the task is about it.
6. Open `tests/` only if the task is about tests.
7. Do not read again a file that `ROADMAP.md` describes, unless you will change it.
8. Trust the roadmap for the structure. Trust the code for the details.
9. To examine a change, run the smallest applicable test (`calc_tests`, `mathedit_tests`, `gpu_probe_tests`).
10. If the user reports a defect, first read ROADMAP §7 "Known problems".

## How to keep the map correct
- Update `ROADMAP.md` in the same change if you do one of these:
  - add, remove or rename a file
  - add or change a public function or a structure that more than one file uses
  - move a section of `main.cpp`
- Write one short line for each item. Give line numbers only for the sections of `main.cpp`.
- Remove corrected problems from §7. Add new problems to §7.

## Important facts
- The language is C++17. The target is Windows. The libraries are Vulkan, GLFW and Dear ImGui.
- The program compiles expressions to GLSL at run time (shaderc).
- `Item.text` (LaTeX) is the primary data. The editor (`mathedit` + `mathview`) changes a tree and converts it to and from LaTeX.
- The UBO layout is in two places: `kHeader` in `codegen.cpp` and `struct UBO` in `main.cpp`. Change them together.
- Build: `cmake -B build && cmake --build build --config Release`.
- Test targets: `calc_tests`, `mathedit_tests`, `gpu_probe_tests`.

## Math symbols: use the project fonts
- Draw each math symbol (Σ, Π, ∫, ∮, ∂, ∇, ∞, →, √, ≤) as a **glyph from a font** in `fonts/`.
- Do not draw a symbol with lines or curves. Do this only if no font face has the glyph at run time.
- Before you use a code point, make sure that the font contains it. Use fontTools: `TTFont(path).getBestCmap()`.

The three fonts have this priority:

| Priority | Font and variables | Contents |
|---|---|---|
| 1 | **STIX Two Text** (`typeset::fontUp`, `fontIt`, large face `fontOp`) | Latin and Greek (Σ U+03A3, Π U+03A0, Δ). No ∫ ∂ ∞ → √ ≤ ≥ ∮ ∇. |
| 2 | **Latin Modern Math** (`typeset::fontMath`, large face `fontOpMath`) | ∫ ∬ ∭ ∮ ∂ ∇ ∑ ∏ ∞ → √ ≤ ≥ ≠ ⟨ ⟩ ∈ ∀ ∃. Used for the integrals, ∞, →, ∂, ≤ ≥ ≠. |
| 3 | **Lato** (`typeset::fontSym`, large face `fontOpSym`) | Font of the user interface. Replacement for ∫ ∂ ∞ → √ ≤ ≥ ≠. No ∮ ∬ ∭ ∇. |

- Latin Modern Math is optional. The program finds a `.otf` or `.ttf` file in `fonts/` with "latin" and "math" in its name.
- The application must work without this file. Its license is `fonts/GUST-FONT-LICENSE.txt`.
- `opGlyph()` in `src/mathview.cpp` selects the glyph for each large operator. The first face that has the glyph wins.
- `main.cpp initImGui` loads the large faces at approximately the size on the screen. Do not enlarge glyphs much.
- Small symbols use `Face::Math` through `charFace()`.

To add a symbol:
1. Add its code point to the glyph range in `initImGui` and in `tools/render_editor.cpp`.
2. Change `opGlyph` or `charFace`.
3. Examine the result with your eyes. A successful compilation is not sufficient.
   Use `tools/render_editor.cpp` with and without the optional math font. The file header gives the build line.

Exception: some delimiters must become larger with their content. These are parentheses, braces, bars, roots and fraction bars.
The fonts have only fixed sizes. Thus `mathview.cpp` draws these as shapes.

Update this section when the fonts change. Each new font must have its license text in `fonts/`.
