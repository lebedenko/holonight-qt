# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

set pagination off
set breakpoint pending on
set disable-randomization off
set print thread-events off
python
import time

class Call(gdb.Breakpoint):
    def stop(self):
        print("IDLE_CALL", time.time_ns(), self.location, flush=True)
        return False

for name in ("IconThemeContext::current", "artworkRevision", "HnIconImageProvider::requestImage",
             "DocumentWatcher::scheduleReload", "DocumentWatcher::documentChanged", "AppearanceReader::reload"):
    Call("Holonight::" + name)
end
run
