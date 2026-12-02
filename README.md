# timberman-vs-trainer

Small trainer for Timberman VS. Run the exe, press Enter, done.

It sets:

- level 68
- max total score and max best score
- max per-character records
- unlocks every skin

## Build

Needs Visual Studio with the C++ workload and Windows SDK 10. If VS is in a
different folder, edit the paths at the top of `build.bat`.

```
build.bat
```

Gives you `out\injector.exe` and `out\unlock.dll`.

## Use

```
out\injector.exe
```

It starts the game through Steam (or uses the one already running), waits for
the main menu, then asks for Enter. Press it and the stats are set.

`injector.exe --now` skips the Enter.

## Notes

- Works while that game process is alive. Start the game again and run the exe
  again.
- Scores are 32-bit ints, so 2147483647 is the ceiling, not 9999b.
- Antivirus likes to flag injectors. Exclude the folder or build it yourself.

## Version

Made for the current Steam build (Unity 2017.4.23f1). If the game updates and
something stops working, the keys and level cap are all in the `off::` block at
the top of `src/unlock.cpp`.
