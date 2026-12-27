/* The interface's shape in a window of another shape ([ui] aspect). graphics.cpp includes this inside its namespace, after
 * its helpers (read, parse_shape), whose names it uses, with g_ui_game. It is no file of its own. */
#pragma once

// [ui] aspect=game|window|off|<w:h>: -1 for game (the default), 0 for window (`window` true: nothing squeezed, the menus'
// size given the window's shape by uiscale.cpp) and off, else the shape
float read_ui_aspect(bool& window)
{
    const std::wstring text = read(L"ui", L"aspect", L"game");
    window = _wcsicmp(text.c_str(), L"window") == 0;
    if (window || _wcsicmp(text.c_str(), L"off") == 0)
        return 0.0f;
    if (_wcsicmp(text.c_str(), L"game") == 0 || _wcsicmp(text.c_str(), L"auto") == 0 || text.empty())
        return -1.0f;
    const float shape = parse_shape(text);
    if (shape == 0.0f)
        log::write(L"Graphics: [ui] aspect=%ls isn't game, window, off or a shape (16:9); game", text.c_str());
    return shape > 0.0f ? shape : -1.0f;
}

void log_ui_shape(float aspect, bool window)
{
    log::write(g_ui_game ? L"Graphics: the interface keeps the game's shape, centered in a window of another shape "
                           L"([ui] aspect=game)"
               : window     ? L"Graphics: the interface is laid out at the window's shape ([ui] aspect=window)"
               : aspect > 0 ? L"Graphics: the interface keeps the shape %.3f:1, centered ([ui] aspect)"
                            : L"Graphics: the interface fills the window ([ui] aspect=off)",
               aspect);
}
