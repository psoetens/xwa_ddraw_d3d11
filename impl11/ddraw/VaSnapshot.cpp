// Snapshots of the 32-bit address space from inside the process, via VirtualQuery.
//
// /proc/<pid>/maps (the kernel's view) cannot tell wine's PROT_NONE placeholders -- which are FREE
// to the application -- from application MEM_RESERVE regions, which are not. The allocator that
// fails on a fragmented 32-bit space is NtAllocateVirtualMemory, and VirtualQuery reports exactly
// its view: MEM_FREE / MEM_RESERVE / MEM_COMMIT per region. One line per region, plus a summary.
//
// Off by default: enabled only when "va_snapshots\enable" exists in the game directory. Snapshots are
// written to "va_snapshots\va_<seq>_<tag>.txt". A background thread adds one every 10 s so that a
// crash is never more than 10 s away from a snapshot.
#include "common.h"
#include "VaSnapshot.h"
#include <stdio.h>
#include <stdint.h>

static volatile long g_vaSeq = 0;
static bool g_vaChecked = false, g_vaEnabled = false;

bool VaSnapshotEnabled()
{
	if (!g_vaChecked)
	{
		g_vaEnabled = (GetFileAttributesA("va_snapshots\\enable") != INVALID_FILE_ATTRIBUTES);
		g_vaChecked = true;
	}
	return g_vaEnabled;
}

void WriteVaSnapshot(const char* tag)
{
	if (!VaSnapshotEnabled())
		return;

	long seq = InterlockedIncrement(&g_vaSeq);
	char path[MAX_PATH];
	sprintf_s(path, "va_snapshots\\va_%04ld_%s.txt", seq, tag ? tag : "tick");

	FILE* f = nullptr;
	if (fopen_s(&f, path, "wt") != 0 || f == nullptr)
		return;

	// Walk the whole 32-bit range.
	unsigned long long freeTotal = 0, commitTotal = 0, reserveTotal = 0, largestFree = 0;
	int regions = 0, freeRuns = 0;
	unsigned long long addr = 0;
	fprintf(f, "# tick_ms=%lu tag=%s\n# base size state protect type\n", GetTickCount(), tag ? tag : "tick");
	while (addr < 0x100000000ULL)
	{
		MEMORY_BASIC_INFORMATION mbi;
		if (VirtualQuery((LPCVOID)(uintptr_t)addr, &mbi, sizeof(mbi)) == 0)
			break;
		unsigned long long size = mbi.RegionSize;
		if ((unsigned long long)(uintptr_t)mbi.BaseAddress + size > 0x100000000ULL)
			size = 0x100000000ULL - (unsigned long long)(uintptr_t)mbi.BaseAddress;
		const char* state = mbi.State == MEM_FREE ? "FREE" : mbi.State == MEM_RESERVE ? "RESERVE" : "COMMIT";
		const char* type = mbi.State == MEM_FREE ? "-" : mbi.Type == MEM_IMAGE ? "image" : mbi.Type == MEM_MAPPED ? "mapped" : "private";
		fprintf(f, "%08llx %08llx %s %08x %s\n", (unsigned long long)(uintptr_t)mbi.BaseAddress, size, state, mbi.State == MEM_FREE ? 0 : mbi.Protect, type);
		regions++;
		if (mbi.State == MEM_FREE) { freeTotal += size; freeRuns++; if (size > largestFree) largestFree = size; }
		else if (mbi.State == MEM_COMMIT) commitTotal += size;
		else reserveTotal += size;
		addr = (unsigned long long)(uintptr_t)mbi.BaseAddress + mbi.RegionSize;
		if (addr <= (unsigned long long)(uintptr_t)mbi.BaseAddress) break;
	}
	fprintf(f, "# summary regions=%d free_MB=%llu free_runs=%d largest_free_MB=%llu commit_MB=%llu reserve_MB=%llu\n",
		regions, freeTotal >> 20, freeRuns, largestFree >> 20, commitTotal >> 20, reserveTotal >> 20);
	fclose(f);
}

static DWORD WINAPI VaSnapshotThread(LPVOID)
{
	for (;;)
	{
		Sleep(10000);
		WriteVaSnapshot("tick");
	}
	return 0;
}

void StartVaSnapshotThread()
{
	if (!VaSnapshotEnabled())
		return;
	WriteVaSnapshot("start");
	HANDLE h = CreateThread(NULL, 0, VaSnapshotThread, NULL, 0, NULL);
	if (h) CloseHandle(h);
}
