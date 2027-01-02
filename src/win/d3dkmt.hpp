// Subconjunto de d3dkmthk.h (Windows SDK) usado aqui; o MinGW não traz esse cabeçalho.
// https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/
#pragma once
#include <windows.h>

namespace kmt {

enum : int { SegmentSize = 3, AdapterRegistryInfo = 8, AdapterType = 15, AdapterPerfData = 62 };

struct AdapterInfo { UINT hAdapter; LUID AdapterLuid; ULONG NumOfSources; BOOL bPrecisePresentRegionsPreferred; };
struct EnumAdapters2 { ULONG NumAdapters; AdapterInfo* pAdapters; };
struct RegistryInfo { WCHAR AdapterString[MAX_PATH], BiosString[MAX_PATH], DacType[MAX_PATH], ChipType[MAX_PATH]; };
struct SegmentSizeInfo { ULONGLONG DedicatedVideoMemorySize, DedicatedSystemMemorySize, SharedSystemMemorySize; };
struct PerfData {
    UINT PhysicalAdapterIndex;
    ULONGLONG MemoryFrequency, MaxMemoryFrequency, MaxMemoryFrequencyOC, MemoryBandwidth, PCIEBandwidth;
    ULONG FanRPM, Power, Temperature;  // Temperature em décimos de °C
    UCHAR PowerStateOverride;
};
struct QueryAdapterInfo { UINT hAdapter; int Type; void* pPrivateDriverData; UINT PrivateDriverDataSize; };
struct CloseAdapter { UINT hAdapter; };

inline constexpr UINT kRenderSupported = 1u << 0, kSoftwareDevice = 1u << 2;  // bits de AdapterType

static_assert(sizeof(AdapterInfo) == 20 && sizeof(EnumAdapters2) == 16 && sizeof(PerfData) == 64 &&
              sizeof(QueryAdapterInfo) == 24);

}  // namespace kmt
