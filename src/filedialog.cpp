#include "filedialog.hpp"

#include <algorithm>
#include <cstdio>

#include "graphfile.hpp"
#include "imgui.h"
#include "widgets.hpp"

namespace ui {
namespace fs = std::filesystem;

void FileDialog::open(Mode mode, const fs::path& folder, const std::string& name) {
    mode_ = mode;
    wanted_ = true;
    focusName_ = true;
    confirm_ = append_ = false;
    std::snprintf(name_, sizeof name_, "%s", name.c_str());
    readFolder(folder);
}

void FileDialog::fail(const std::string& message) {
    message_ = message;
    confirm_ = false;
    reopen_ = true;
}

void FileDialog::readFolder(const fs::path& folder) {
    std::error_code ec;
    folder_ = folder.empty() ? fs::current_path(ec) : fs::absolute(folder, ec);
    std::snprintf(path_, sizeof path_, "%s", folder_.u8string().c_str());
    entries_.clear();
    message_.clear();
    confirm_ = false;
    fs::directory_iterator it(folder_, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        message_ = fs::exists(folder_) ? "cannot open this folder" : "this folder does not exist yet; Save makes it";
        return;
    }
    for (const fs::directory_iterator end; it != end && entries_.size() < 2000; it.increment(ec)) {
        if (ec) break;
        std::error_code other;
        const bool dir = it->is_directory(other);
        const std::string n = it->path().filename().u8string();
        if (n.empty() || n[0] == '.') continue;
        if (dir || it->path().extension() == ".json") entries_.push_back({n, dir});
    }
    std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) { return a.folder != b.folder ? a.folder : a.name < b.name; });
}

bool FileDialog::draw(float scale, float top, bool unsaved, fs::path& file) {
    if (wanted_ || reopen_) ImGui::OpenPopup("##file");
    wanted_ = reopen_ = false;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float width = std::min(screen.x - 20.0f, 560.0f * scale), height = std::min(screen.y - top - 20.0f, 520.0f * scale);
    ImGui::SetNextWindowPos(ImVec2((screen.x - width) / 2, top + 6 * scale));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    open_ = ImGui::BeginPopupModal("##file", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    if (!open_) return false;
    const bool import = mode_ == Mode::Import;
    ImGui::TextUnformatted(mode_ == Mode::Save ? "Save graph" : mode_ == Mode::Export ? "Export a copy of the graph" : "Import graph");
    ImGui::Separator();

    if (ImGui::Button("Up")) readFolder(folder_.parent_path());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##folder", "folder", path_, sizeof path_, ImGuiInputTextFlags_EnterReturnsTrue)) readFolder(fs::u8path(path_));

    bool accept = false;
    const float footer = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetTextLineHeightWithSpacing() * 2 + 12 * scale;
    ImGui::BeginChild("##entries", ImVec2(0, -footer), ImGuiChildFlags_Borders);
    fs::path next;
    for (const Entry& e : entries_) {
        const std::string label = e.folder ? e.name + "/" : e.name;
        if (ImGui::Selectable(label.c_str(), !e.folder && e.name == name_, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_NoAutoClosePopups)) {
            if (e.folder) next = folder_ / fs::u8path(e.name);
            else {
                std::snprintf(name_, sizeof name_, "%s", e.name.c_str());
                confirm_ = false;
                accept = ImGui::IsMouseDoubleClicked(0);
            }
        }
    }
    if (entries_.empty()) ImGui::TextDisabled("no folders or .json files here");
    ImGui::EndChild();
    if (!next.empty()) readFolder(next);

    if (focusName_) { ImGui::SetKeyboardFocusHere(); focusName_ = false; }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##name", "file name", name_, sizeof name_, ImGuiInputTextFlags_EnterReturnsTrue)) accept = true;
    if (ImGui::IsItemEdited()) { confirm_ = false; message_.clear(); }

    if (import) ui::toggle("Add to the current lines", &append_);
    if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
    else ImGui::NewLine();

    const char* verb = import ? "Import" : mode_ == Mode::Save ? "Save" : "Export";
    const std::string button = (confirm_ ? std::string(import ? "Replace unsaved lines" : "Replace the file") : std::string(verb)) + "##ok";
    if (ImGui::Button(button.c_str())) accept = true;
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);

    bool chosen = false;
    if (accept && name_[0]) {
        file = graphfile::withExtension(folder_ / fs::u8path(name_));
        std::error_code ec;
        const bool exists = fs::exists(file, ec);
        if (import && !exists) message_ = "this file does not exist";
        else if (!confirm_ && ((!import && exists) || (import && unsaved && !append_))) {  // something would be lost
            confirm_ = true;
            message_ = import ? "The current lines are not saved. Click again to replace them." : "This file exists. Click again to replace it.";
            focusName_ = true;  // Enter again also confirms
        } else {
            chosen = true;
            ImGui::CloseCurrentPopup();
        }
    }
    if (cancel) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return chosen;
}
}  // namespace ui
