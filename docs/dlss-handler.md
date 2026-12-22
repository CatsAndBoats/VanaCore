# Your own DLSS / FSR program

VanaCore runs DLSS, DLSS 5, FSR and frame generation in a separate 64-bit program, `dlss\VanaCore.Dlss.exe`, because the game is
32-bit. You can have it run a program of your own there instead: **Graphics > DLSS** or **FSR > Advanced Settings > Custom DLSS /
FSR .exe** in /vana, or `[graphics] dlss.exe` in the settings file. Restart the game after changing it.

**Do not run DLSS .exe files that you do not trust!** It runs on your PC as any other program you start.

## What to know first

- It takes the place of VanaCore's for everything: DLSS, DLSS 5, FSR and frame generation. It can do only some of them, and say it
  doesn't do the rest (below).
- What the two programs share is VanaCore's own and changes when VanaCore needs it to. `VANA_DLSS_VERSION` goes up when it does, and
  a program built for another version won't work until it's built again. Keeping yours up to date is up to you.
- VanaCore doesn't check the graphics card or the DLLs beside a custom program: it says itself what it can run.
- `fsr.version=1` (FSR 1) runs in the game, not in this program.
- The graphics card readings in /vana still come from `dlss\VanaCore.Dlss.exe`.

## Building one

The shared memory, with a comment on every field, is [`src/dlss/dlss_ipc.h`](../src/dlss/dlss_ipc.h): include it as it is. VanaCore's
own program, [`src/dlss/dlss_helper.cpp`](../src/dlss/dlss_helper.cpp), is a working example. See [`LICENSING.md`](../LICENSING.md)
if you start from its source.

VanaCore starts it, when DLSS or FSR is first needed, as

```
"<your program>" <the game's process id> "<log file>"
```

with no window. The log file is empty (`""`) when logging is off.

1. Open the shared memory, `VANA_DLSS_MAP` followed by the process id (`Local\VanaCoreDlss.1234`), and the events of the same name plus
   `.go`, `.ready` and `.fg`. With `cpu_sync` set (Wine and Proton), `.done` and `.fgdone` too.
2. Check `version` against your `VANA_DLSS_VERSION`. If it's another, end with a nonzero exit code.
3. Make a Direct3D 12 device on the adapter `luid_low` and `luid_high` name. `upscaler` says whether you were started for DLSS or for FSR:
   the game ends you and starts you again when the player changes to the other.
4. Say what you can do, then set `.ready`:
   - `state`: `VANA_DLSS_READY`; or `VANA_DLSS_UNAVAILABLE` or `VANA_DLSS_FAILED` with the reason in `message`, which the player sees.
     When FSR isn't available, the game's own FSR 1 stands in.
   - `nr_available` for DLSS 5, `fg_available` and `fg_count_max` for NVIDIA's frame generation, `fg_fsr_available` for AMD's. Leave
     the ones you don't do at 0, with the reason in `nr_message`, `fg_message` or `fg_fsr_message`.
5. When `generation` changes, open the textures and the fence again (the handles are already in your process), make your upscaler for
   them, then set `made` to that `generation`. The game hands you no frames until you do.
6. For each frame `.go` is set for: wait on the fence for `frame`, write the picture to `output`, leave every texture in the COMMON
   state, signal `frame + 1`, and set `done` to `frame`. The game's frame waits for this, so be quick.
7. Frame generation is the same with `.fg`, `fg_generation`, `fg_made`, `fg_frame`, `fg_fence`, `fg_done` and `fg_output`.
8. End when `quit` is set or when the game's process ends.

If it crashes, ends by itself or stops answering, VanaCore turns DLSS or FSR off, says why in chat, and the game goes on. `doing` and
`doing_frame` are for you to say what you were doing: they go in that message.

If the file isn't there, VanaCore's own runs instead and `logs\vanacore.log` says so.
