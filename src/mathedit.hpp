// Structured math editor model (no GUI): what MathQuill does for Desmos.
// The expression is a tree of sequences and elements (fractions, exponents, big operators, ...).
// The caret lives inside this tree; typing, deleting and arrow keys edit it structurally.
// The tree converts to/from LaTeX, which is what the calculator engine consumes.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace mathedit {
enum class T { Char, Name, Frac, Sup, Sub, Sqrt, BigOp, Paren, Abs, Floor, Ceil, Over, Brace, Bracket, System, Raw };  // System = equations on rows, one slot for each row  // Bracket = list; Brace = \left\{ ... \right\} (piecewise, domain restriction)
struct Seq;
struct Elem {
    T t = T::Char;
    std::string disp;    // what is shown (UTF-8)
    std::string latex;   // Char/Name/BigOp/Raw: its LaTeX
    bool italic = false; // Greek letters etc. drawn like variables
    bool func = false;   // plain function name such as sin (can grow into sinh)
    std::vector<Seq> kids;  // slots: Frac{num,den}, Sup{e}, Sub{e}, Sqrt{x}, BigOp{lower,upper}, Paren/Abs/Floor/Ceil/Over{x}
};
struct Seq { std::vector<Elem> el; };

struct Caret {
    std::vector<std::pair<int, int>> path;  // (element index, slot index) from the root downwards
    int idx = 0;                            // insertion index inside the sequence the path leads to
    int sel = -1;                           // selection anchor in the same sequence (-1: none)
};

class Doc {
public:
    Seq root;
    Caret c;
    int brk = -1;  // a typed space ends a word: letters before this index are not joined with what follows
    std::vector<std::pair<int, int>> brkPath;

    void setLatex(const std::string& latex);  // caret goes to the end
    std::string latex() const;
    bool empty() const { return root.el.empty(); }

    void typeText(const std::string& utf8);  // typing (UTF-8)
    void backspace();
    void del();
    void left(bool shift = false);
    void right(bool shift = false);
    void up();
    void down();
    void tab();
    void home();
    void end();
    void selectAll();
    void insertLatex(const std::string& latex);
    bool newRow();  // Enter inside a system adds a row; false outside a system
    std::string selectedLatex() const;

    Seq& seq(const std::vector<std::pair<int, int>>& path);
    const Seq& seq(const std::vector<std::pair<int, int>>& path) const;
    Seq& cur() { return seq(c.path); }
    const Seq& cur() const { return seq(c.path); }

private:
    void typeChar(char ch);
    void typeCodepoint(const std::string& u8);
    bool delSel();
    void insertElem(Elem e);
    void insertScript(T t);
    void insertWrapper(T t);
    void makeFraction();
    bool exitParen();
    bool exitDelim(T t);  // leave the nearest enclosing Paren / Brace
    void toggleAbs();
    bool expandWord();
    void convertIn();
    void enterSlot(int elemIdx, int slot, bool atEnd, bool selectContent);
};

std::string toLatex(const Seq& s);
Seq fromLatex(const std::string& latex);
}  // namespace mathedit
