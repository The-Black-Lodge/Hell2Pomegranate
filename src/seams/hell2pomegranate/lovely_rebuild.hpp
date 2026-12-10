// Hell2Pomegranate: the lovely patch table rebuild flag (#108 "Hot reload"). PATCH_TABLE is static mut inside
// lovely-lib, so the watcher thread must never touch the table. The watcher thread sets the flag here and the game
// thread takes it and runs the rebuild (h2_rebuild_lovely in src/borrowed/h2m/hades2/lovely.cpp).
#pragma once

namespace h2_lovely_rebuild
{
	// The watcher thread: asks for a patch table rebuild. Safe to call any time, from any thread.
	void request();

	// The game thread: true once per request and clears the flag. The other calls return false until the next
	// request.
	bool take();

	// The game thread's rebuild step (src/borrowed/h2m/hades2/lovely.cpp rebuild_if_requested). It calls take()
	// and rebuilds the patch table only when a request is pending. Called from process_file_watcher_queue.
	void rebuild_if_requested();
} // namespace h2_lovely_rebuild
