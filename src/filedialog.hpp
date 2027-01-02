// A small file window inside the program, for graph files. It uses no system library, so it is the same on all systems.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace ui {
class FileDialog {
public:
    enum class Mode { Save, Export, Import };
    // `name` is the proposed file name. The window opens at the next call of draw().
    void open(Mode mode, const std::filesystem::path& folder, const std::string& name);
    // true once, when the person chose a file: `file` is its path. `unsaved` asks for a second click before an import.
    bool draw(float scale, float top, bool unsaved, std::filesystem::path& file);
    Mode mode() const { return mode_; }
    bool isOpen() const { return open_; }
    bool append() const { return append_; }  // import: keep the current lines
    void fail(const std::string& message);   // the file did not work: show why and stay open

private:
    struct Entry { std::string name; bool folder; };
    void readFolder(const std::filesystem::path& folder);
    Mode mode_ = Mode::Save;
    std::filesystem::path folder_;
    std::vector<Entry> entries_;
    char path_[1024] = "", name_[256] = "";
    std::string message_;
    bool wanted_ = false, open_ = false, focusName_ = false, confirm_ = false, append_ = false, reopen_ = false;
};
}  // namespace ui
