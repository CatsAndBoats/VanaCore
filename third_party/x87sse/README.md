# x87sse

x87sse turns the x87 floating-point code of a loaded 32-bit Windows module into SSE2 code while the program runs. It is for programs compiled before SSE2 was usual, on systems where x87 code is slow: Apple's Rosetta emulates the x87 in software, at tens of nanoseconds an instruction, and runs SSE2 code at nearly full speed.

It reads the module's own code in memory, writes a converted copy of each function beside it, and puts a jump to the copy at the start of the original. Nothing on disk changes, and nothing of the module is shipped.

It is one C file, `x87sse.c`, and a header, with no dependency but kernel32. It builds as C or C++ with Visual C++ and with MinGW-w64, for 32-bit x86 only. It is under the MIT licence.

## Use

Add `x87sse.c` and `x87sse.h` to the host DLL. Once the module is loaded and its code is unpacked:

```c
#include "x87sse.h"

static x87sse* conv;

static void start(void) {
    x87sse_options o = { 0 };
    o.pc24 = 1; /* the FPU is in single precision: what Direct3D 8 and 9 set unless asked not to */
    o.thread_check = 1; /* see Threads */
    conv = x87sse_open((uint8_t*)GetModuleHandleA("module.dll"), &o);
    if (!conv) return;
    x87sse_convert_all(conv, 1);             /* every function with at least one x87 instruction */
    x87sse_enable_list(conv, NULL, 0, 1);    /* all of them on */
}

static void every_second(void) { /* on the module's own floating-point thread */
    x87sse_check(conv);
    if (!x87sse_state_ok(conv)) x87sse_enable_list(conv, NULL, 0, 0); /* something set the FPU otherwise */
}

static void stop(void) { x87sse_close(conv); }
```

`x87sse_open` finds and analyses the functions and changes nothing. Call it on the thread that runs the module's floating-point code, with the FPU as that code has it; it refuses an FPU in 64-bit precision. `x87sse_convert` and `x87sse_convert_all` write the copies, which aren't used yet. `x87sse_enable_list` turns them on or off, for a list of addresses or for all, with the process's other threads suspended while the jumps are written, for about a tenth of a millisecond for 1,300 functions. `x87sse_enable` does the same for one function. If a thread can't be suspended and looked at, nothing is switched: call again.

`x87sse_check` turns off every function whose original code was changed by something else since `x87sse_open`, so that the other patch works. Code that patches the module is best started first: what it changed by then is converted with the rest.

`x87sse_close` takes the jumps back. The copies stay in memory, because a thread may still be in one. They don't need the host DLL any more. If a thread can't be suspended at that moment the jumps stay, and the copies go on working; to be sure, turn everything off with `x87sse_enable_list` first and look at each function's `on`.

`x87sse_state_ok` tells whether the calling thread's FPU and SSE are set as the converted code needs, with every SSE exception masked. Call it now and then on the module's floating-point thread.

`x87sse_get` and `x87sse_find` tell what became of a function: its copy, the reason if it has none (`why`), and how many x87 instructions are left in the copy and what for (`left`).

The API isn't thread-safe: call it from one thread at a time. Only `x87sse_original_address`, `x87sse_original_bytes` and `x87sse_state_ok` may run at any time but during a conversion.

### Hooks and pattern searches in the same process

A function called from a copy sees a return address in the copy. Code that compares return addresses with places in the module has to ask `x87sse_original_address(conv, _ReturnAddress())` first, which gives the matching address in the module, or the address itself when it isn't in a copy.

A host that writes to the module calls `x87sse_release` with the place first. The functions with any of those bytes in their code go back to the original for good. So the host's bytes don't land in a jump, and take effect at once. It is also the call for code the host has found and may hook, with `starts` at 1: it then concerns only functions whose first five bytes, where the jump is, are in the range.

A converted function starts with a jump, so a search for its first bytes fails. `x87sse_original_bytes` copies a part of the module as it would be without these jumps, with everyone else's patches. Search in that, or before the conversion.

A DLL that patches the module takes its patches out when it unloads, and what they led to goes with it. A copy made with a patch in would still use it. So a function that holds an address outside the module isn't converted, unless it is in the DLL given as `own`. Other patches are noticed by `x87sse_check`. A host that shares its process with plugins should also turn everything off while a DLL loads or unloads (Windows' `LdrRegisterDllNotification` tells of both in time), and on again a while after.

### Options

- `pc24`: 1 when the FPU runs in single precision, 0 for double precision. It has to match, because the results depend on it.
- `float_range`: faster and a little less exact, see below.
- `thread_check` and `exclude`: see Threads.
- `own`: an address in the host's own DLL. A function the host patched to call that DLL through a pointer is converted; with another DLL's address in it, it isn't. The DLL has to stay loaded.
- `plain_calls`: converted functions call each other only the way the original does. For finding faults.
- `keep_x87`: the copies are written with their x87 code as it was. A fault that stays then comes from running a copy, not from the conversion.
- `count_strays`: each function counts the times it is entered with a value already on the x87 stack, and keeps the last caller. For finding faults.

To find a function that misbehaves once converted, turn half of them off, and half of the rest, until one is left.

## Threads

The FPU's precision belongs to a thread. Direct3D sets it on the thread that creates the device; other threads keep what Windows gave them, 53 bits, and the original code rounds to that there. Converted code always rounds as `pc24` says.

So functions that the module's own thread routines reach are treated apart. The routines are found where the module gives a constant address to `CreateThread`, `timeSetEvent`, `QueueUserWorkItem` and the like, directly or through functions of its own that pass it on, such as `_beginthreadex`; from there direct calls are followed. A call through a pointer isn't.

With `thread_check` at 0 those functions are left out. With 1 they are converted, and look at the thread when they are entered: only the thread that called `x87sse_open` runs the conversion, any other runs a copy with the x87 code as it was. With 2 every function does that, which also covers what is reached through pointers. The check is one compare and one jump.

`exclude` is a list of functions to leave alone, for what the host knows better.

## Speed

On a PC, where the x87 is fast, exact conversion makes code slower: two to three and a half times the x87's time for matrix, quaternion and vector code on the processor it was measured on, and seven times for one function that takes a point through a matrix. With `float_range` it is about as fast as the x87 or faster. It pays where x87 instructions are emulated.

## How it works

Integer instructions, the stack frame and every register but the FPU's stay as they are. The depth of the x87 stack is worked out for every instruction, through all the functions a function calls, and each value on it gets an SSE register, where it is held as a double.

In single precision every result is rounded to 24 bits with integer instructions, which leave the exponent alone. So an intermediate result may be far above a float's range or below it, as on the x87.

Rounding first to 53 and then to 24 bits gives a wrong last bit now and then when an operand has more than 24 bits (a double, or a 32-bit integer). Where that is possible the code checks for the one case that can go wrong, about one operation in 2^29, and lets the x87 do it.

What needs more than a double stays on the x87: 64-bit integers, pi and the like, and what `fsin`, `fcos`, `fpatan` and so on give, until it has been rounded.

Functions called by address, and functions that aren't converted, are called with the x87 stack exactly as the original would have it. Converted functions that call each other directly pass results in an SSE register and keep values in registers the other one doesn't use; each such call goes back to the plain way when the function it calls is turned off.

A function isn't converted unless the analysis is certain. The usual reasons against are that it changes the FPU's precision or rounding or runs while they are changed, has MMX, 3DNow! or SSE code of its own, works on its caller's x87 values, keeps values on the x87 stack across a call to something unknown, reaches memory below esp, calls or jumps out of the code section, holds the address of something outside the module (a patch's, which can be taken out and freed at any time), or is shorter than 5 bytes.

## What is the same and what isn't

With `float_range` off, results are the same bit for bit as the x87's, with these exceptions:

- A result outside a double's range (above 1.8e308 or below 2.2e-308) becomes infinite, zero or less exact. On the x87 it survives until it is stored.
- When two NaNs meet, the result may be the other one of the two.
- What `fnstsw ax` leaves in AX besides the result of the compare isn't kept. A function that could use it isn't converted that way.
- The FPU's status flags (inexact, overflow and so on) aren't set, and unmasked FPU exceptions aren't raised.
- Rounding has to be to nearest in both the FPU's control word and MXCSR, without flush-to-zero or denormals-are-zero, the usual state of both. `x87sse_state_ok` checks it.

With `float_range` on, values are held as floats instead. Results are the same as long as every intermediate result lies in a float's normal range (1.2e-38 to 3.4e38). Outside it they are infinite, or lose bits, where the x87 would have kept them: the length of a vector shorter than about 1e-19, for one, comes out as zero or inexact.

Exceptions that the code itself raises or catches work as before: the stack frames are the original's. A return address seen on the stack lies in the copy, not in the module; `x87sse_original_address` translates it.

## Stray values on the x87 stack

A converted function never has more values on the real x87 stack than the original has at the same place, usually none. So if something leaves values on the stack, a converted function can overflow it only where the original would too, and gives the right result in many cases where the original gives NaN. Where both overflow they may do so at different places, and then a compare with a NaN can send them different ways. Values that were already on the stack stay under its own, as in the original. `count_strays` helps to find where they come from; it also counts callers that rightly keep a value on the stack across the call.

## Tests

Only the converter is here, not its tests, which need Visual Studio 2022 and Python with the capstone package. They do four things:

1. Functions written for the purpose (matrices, vectors, quaternions, every kind of compare, conversions, deep expressions, calls that keep values on the stack, recursion, calls through pointers, switches, loops), compiled for the x87 at three levels of optimisation, run unconverted and converted on the same random inputs, zeros, denormals, infinities, NaNs and cases made to go wrong in rounding among them, with the FPU in single and in double precision. The same again with 1 to 8 stray values on the stack, and with random programs of every x87 instruction form the converter knows. Then the edges: return addresses, the module's bytes as they were, other threads, a changed control word, addresses a patch put in, switching under load.
2. Given an unpacked image of a real module, everything that converts is converted, and the result is checked with another disassembler: it decodes cleanly, every branch lands on an instruction, and the x87 instructions left are the ones that were reported.
3. Every converted function of that module runs against its original on the same made-up memory and registers. All memory, the results and the x87 stack are compared. Made-up memory doesn't lead everywhere: in the module this was made for, about two thirds of the converted x87 instructions ran in a compared run.
4. Some functions are timed.

## Limits

- Code that searches the module's memory for patterns, or compares return addresses, needs the two functions above, or the conversion off, or to run before it.
- Thread routines are found only as described under Threads, and the control word is followed through direct calls only. A call through a pointer that changes the precision or the rounding isn't seen; `x87sse_state_ok` shows it when it lasts.
- The C runtime's routines that set the control word are known by the code Visual C++ 6 has for them.
- 32-bit x86 code with a section named `.text`.
- The patterns it knows for compares, jump tables and the C runtime's float-to-integer helper are those of Visual C++ 6 and later.
- Functions without a reference anywhere in the module are left alone.
- If something patches a converted function that others call directly at the very moment they are in it, one value of the caller may be lost.
- A debugger or profiler shows the copies as code without a module.
