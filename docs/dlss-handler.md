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

## CustomNR

[CustomNR](../tools/custom-nr) is a standalone x64 handler for trying a shader on the 3D scene before the interface is drawn.
It uses Direct3D 12 and the Windows SDK. It runs your own code in the upscaler slot: the sample does bilinear scaling,
sharpening and colour grading. It replaces the usual DLSS or FSR processing, including temporal anti-aliasing. There's no
frame generation. Its DLL interface is specific to this tool; NVIDIA NGX DLLs and ReShade effects aren't compatible.

From a Visual Studio Developer Command Prompt with Desktop development with C++ and v143, in the repository root:

```bat
msbuild tools\custom-nr\CustomNR.vcxproj /p:Configuration=Release /p:Platform=x64
build\custom-nr\CustomNR.exe --check
```

The project builds `CustomNR.exe` and `SampleNR.dll` and puts `Example.hlsl` beside them. Keep all three together.
`--check` opens shared textures and a fence, runs two small frames and reads back the output. With the original example it
checks every pixel; with a custom look or DLL it prints a pixel for each frame instead. It doesn't start the game.

1. Under **/vana > Client > VanaCore > Shaders**, enable advanced graphics settings. Select the full path to
   `build\custom-nr\CustomNR.exe` under **Graphics > DLSS > Advanced Settings > Custom DLSS / FSR .exe** and restart.
2. Enable the DLSS slot on Direct3D 12. Start at **100%** (native size) for colour work. The shader runs without enabling
   DLSS 5. Turning that option on requests floating-point scene colour and lets the sample use **Intensity** times **Mix**
   for its strength. The FSR slot also works for the sample, except FSR 1, which runs in the game.
3. Copy `Example.hlsl` to `Look.hlsl` beside the EXE. Set `Split` to `0.5` and `Saturation` to `0.0` there and save.
   The left half should stay in colour and the right half turn grey. Set `Split` back to `0.0` to apply the look everywhere.
   `Strength = 0.0` shows the ungraded image. The shader can also sample `Depth` and `Motion`.
4. The sample checks for edits about every 400 ms and compiles on a worker thread. A failed edit keeps the previous shader;
   compiler messages go to `logs\dlss.log` when logging is enabled. At startup a broken shader has no previous version:
   run `--check` to see the error. Rename `Look.hlsl` to return to the example. Rebuilding replaces only `Example.hlsl`.

Clear the custom EXE setting and restart to use VanaCore's own helper again.

### Writing a DLL

Start with [sample.cpp](../tools/custom-nr/sample.cpp) and [plugin.h](../tools/custom-nr/plugin.h). Build your implementation
as an x64 `CustomNR.dll` beside the EXE. The host chooses it at startup and loads `SampleNR.dll` only if `CustomNR.dll` is
absent. Restart after replacing a DLL. Only use DLLs you trust; they run as native code.

- Export `extern "C" __declspec(dllexport) HRESULT NrCreateV1(ID3D12Device*, const wchar_t*, NrLog, NrPlugin*)`.
  Return a context, `record` and `destroy`. Copy the directory string if needed after creation. Keep exceptions inside the DLL.
- In `record`, use the borrowed open command list. Read the top-left `renderWidth` by `renderHeight` of the inputs and write
  every output pixel (`R8G8B8A8_UNORM`). The host handles transitions, submission and fences. Leave the resources in the states
  specified in the header. Don't close the list. The previous frame's GPU work is complete before the next callback.
- Rebuild size-dependent resources when `generation` changes. Discard temporal history on `reset`. Keep your own GPU resources
  alive until the next callback or shutdown. Stop workers and release owned objects in `destroy`.
- The EXE includes the checkout's `dlss_ipc.h` directly. Rebuild it when VanaCore's IPC version changes.
