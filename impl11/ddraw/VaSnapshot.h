#pragma once
// Debug facility: snapshots of the 32-bit address space as the allocator sees it (VirtualQuery).
// Enabled only when the file "va_snapshots\enable" exists in the game directory.
bool VaSnapshotEnabled();
void WriteVaSnapshot(const char* tag);
void StartVaSnapshotThread();
