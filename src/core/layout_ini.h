// Part of layout.cpp (included there, in its unnamed namespace): config\imgui.ini, where ImGui keeps its windows' places.

// An own addon's window ImGui is about to make: where config\imgui.ini has it, which is in the game's pixels (save_ini), in
// the interface's
void settings_to_own(const char* name)
{
    ImGuiWindowSettings* settings = ImGui::FindWindowSettingsByID(ImHashStr(name));
    if (settings == nullptr)
        return;
    settings->Pos = ImVec2ih(whole(from_file(ImVec2(settings->Pos.x, settings->Pos.y))));
}

// config\imgui.ini's windows as ImGui writes them, the own addons' in the game's pixels like the others: the same place
// whatever size the game's window is when it's read again
void (*g_write_windows)(ImGuiContext*, ImGuiSettingsHandler*, ImGuiTextBuffer*) = nullptr;
void save_ini(ImGuiContext* context, ImGuiSettingsHandler* handler, ImGuiTextBuffer* out)
{
    std::vector<std::pair<ImGuiWindow*, ImVec2>> was;
    for (const auto& [name, s] : g_seen) {
        const bool own = ownspace::on() && own_owner(s.owner);
        if (s.window == nullptr || !(own || s.brought))
            continue;
        was.emplace_back(s.window, s.window->Pos);
        const ImVec2 at = s.brought ? s.kept_at : s.window->Pos;
        s.window->Pos = own ? whole(to_file(at)) : at;
    }
    ImGuiTextBuffer mine;
    const bool to_disk = !context->WithinFrameScope; // ImGui's own save, in NewFrame; not the text an addon asked for
    g_write_windows(context, handler, to_disk ? &mine : out);
    for (const auto& [window, pos] : was)
        window->Pos = pos;
    if (!to_disk)
        return;
    const SharedLock lock;
    std::string file;
    read_shared(g_ini, file);
    out->append(merge_blocks(file, mine.c_str(), g_ini_base).c_str());
}
