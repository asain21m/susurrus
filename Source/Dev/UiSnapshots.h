#pragma once

class VibeFXEditor;

// Developer aid: if the environment variable VIBEFX_UI_SNAPSHOTS points to a folder, the editor
// selects every block of the chain in turn (and tries a few built-in models), saving a PNG of
// the whole window for each step. Does nothing otherwise.
void runUiSnapshotsIfRequested (VibeFXEditor& editor);
