// What this PC must have for the game to run at all.
#pragma once

namespace launcher {

enum class Pc { Fine, OldWindows, OldProcessor, NoGraphics };

// What RPCS3 needs in Windows itself; it refuses copies next to the program.
enum class Parts { Fine, NoRuntime, NoVulkan };
Parts checkRpcs3Parts();

// Asks the graphics driver: takes a moment, call it from a worker thread.
Pc checkPc();

} // namespace launcher
