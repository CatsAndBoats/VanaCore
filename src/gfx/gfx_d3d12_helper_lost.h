/* gfx_d3d12_helper_lost.h: an include unit of gfx_d3d12.c (in its scope, after helpers_let_through: g_dlss, g_fg, dlss_say, fg_fail,
 * g_helper_lost). It is no file of its own. The upscaler's helper program gone: how it ended put in words, DLSS (or FSR) and frame
 * generation given up for it, and the look for it while the game waits on a frame it was handed. */
#pragma once

/* how the helper ended, by its exit code: a crash's exception named, or the code */
static const char* helper_exit_text(char* out, size_t size)
{
    DWORD code = 0;
    if (!g_dlss.proc || !GetExitCodeProcess(g_dlss.proc, &code) || code == STILL_ACTIVE)
    {
        snprintf(out, size, "the helper ended");
        return out;
    }
    const char* what = code == 0xC0000005u ? "an access violation"
                       : code == 0xC0000409u ? "a fail-fast or stack buffer overrun"
                       : code == 0xC0000374u ? "heap corruption"
                       : code == 0xC00000FDu ? "a stack overflow"
                       : code == 0xC000001Du ? "an illegal instruction"
                       : code == 0xC0000135u ? "a DLL it needs is missing"
                       : code == 0xC0000142u ? "a DLL failed to start"
                       : code == 0xE06D7363u ? "an unhandled C++ exception"
                                             : NULL;
    if (what)
        snprintf(out, size, "the helper crashed (0x%08lX, %s)", (unsigned long)code, what);
    else if (code >= 0xC0000000u)
        snprintf(out, size, "the helper crashed (0x%08lX)", (unsigned long)code);
    else
        snprintf(out, size, "the helper ended (exit code %lu%s)", (unsigned long)code,
            gfx_dlss_custom() ? ", the custom .exe: is it built for this VanaCore version?" : code == 2 ? ", it couldn't use what the game shares with it: usually a dlss\\VanaCore.Dlss.exe from another update than VanaCore.Core.dll, see logs\\dlss.log" : "");
    return out;
}

/* The helper crashed, ended unasked or stopped answering (why; NULL: how it ended, from what it said or its exit code):
 * the queue let through, DLSS (or FSR) and frame generation off till they're turned on again (dlss_retry starts another
 * helper then), and the player told once */
static void helper_lost(const char* why)
{
    if (g_dlss.lost)
    {
        helpers_let_through(1);
        return;
    }
    char ended[256];
    const VanaDlssShared* sh = g_dlss.sh;
    if (!why)
    {
        if (sh && (sh->state == VANA_DLSS_FAILED || sh->state == VANA_DLSS_UNAVAILABLE) && sh->message[0])
        {
            snprintf(ended, sizeof ended, "%s", sh->message);
            why = ended;
        }
        else
            why = helper_exit_text(ended, sizeof ended);
    }
    /* ... and what it was doing then, from the shared memory (the helper's doing: there whether or not it lived to write its
     * crash report into vanacore.log, which comes just before this) */
    char full[400];
    if (sh && sh->doing[0])
    {
        char was[sizeof sh->doing + 1];
        memcpy(was, sh->doing, sizeof sh->doing), was[sizeof sh->doing] = 0;
        fprintf(stderr, "[recomp] gfx: %s: the helper was %s (the game's frame %llu) when it was lost; its crash report, if it "
            "wrote one, is just before this (and logs\\dlss-crash-*.dmp)\n", upscaler_name(), was,
            (unsigned long long)sh->doing_frame);
        snprintf(full, sizeof full, "%s while %s", why, was);
        why = full;
    }
    helpers_let_through(1);
    const int fg_was = g_fg.count > 0 && !g_fg.failed;
    char off[300];
    snprintf(off, sizeof off, "%s; off", why);
    dlss_say(4, off);
    g_dlss.failed = 1, g_dlss.lost = 1;
    if (fg_was)
        fg_fail(0, why);
    snprintf(g_helper_lost_why, sizeof g_helper_lost_why, "%s%s stopped: %s%s", upscaler_name(),
        fg_was ? " and frame generation" : "", why, fsr1_wanted() ? "; FSR 1 runs in its place" : "");
    g_helper_lost++;
}

/* wait_fence's, between its steps: a frame handed to a helper that's ended, or that it hasn't taken in HELPER_STUCK_MS
 * (it's stuck, and the game with it), let through and the helper given up */
static void helpers_check(void)
{
    const VanaDlssShared* sh = g_dlss.sh;
    if (!sh || (!g_dlss.last && !g_fg.last))
        return;
    const ULONGLONG now = GetTickCount64();
    if (g_dlss.proc && WaitForSingleObject(g_dlss.proc, 0) == WAIT_OBJECT_0)
        helper_lost(NULL);
    else if (sh->state == VANA_DLSS_FAILED) /* it said so, a frame unanswered: why is read at the next (dlss_helper_ready) */
        helpers_let_through(1);
    else if ((g_dlss.last && sh->done < g_dlss.last && now - g_dlss.last_at >= HELPER_STUCK_MS) ||
             (g_fg.last && sh->fg_done < g_fg.last && now - g_fg.last_at >= HELPER_STUCK_MS))
        helper_lost("the helper stopped answering");
}
