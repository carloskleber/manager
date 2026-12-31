#include "win/sampler.hpp"
#include "win/d3dkmt.hpp"
#include <winternl.h>
#include <pdhmsg.h>
#include <algorithm>
#include <cstdio>
#include <cwchar>

namespace {

// Layout completo de SYSTEM_PROCESS_INFORMATION (o de winternl.h omite campos).
// https://ntdoc.m417z.com/system_process_information
struct ProcInfo {
    ULONG NextEntryOffset, NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount, NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime, UserTime, KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId, InheritedFromUniqueProcessId;
    ULONG HandleCount, SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize, VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage,
           QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage,
           PrivatePageCount;
    LARGE_INTEGER ReadOperationCount, WriteOperationCount, OtherOperationCount,
                  ReadTransferCount, WriteTransferCount, OtherTransferCount;
};
static_assert(sizeof(ProcInfo) == 256);  // x64

template <class F>
F proc(const wchar_t* dll, const char* name) {
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(dll), name)));
}

int64_t qpc() { LARGE_INTEGER v; QueryPerformanceCounter(&v); return v.QuadPart; }
double qpcSeconds(int64_t d) {
    static const int64_t f = [] { LARGE_INTEGER v; QueryPerformanceFrequency(&v); return v.QuadPart; }();
    return double(d) / double(f);
}
uint64_t u64(const FILETIME& t) { return uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime; }

NTSTATUS queryAdapter(UINT h, int type, void* data, UINT size) {
    static const auto fn = proc<NTSTATUS(APIENTRY*)(kmt::QueryAdapterInfo*)>(L"gdi32.dll", "D3DKMTQueryAdapterInfo");
    if (!fn) return NTSTATUS(0xC0000002);
    kmt::QueryAdapterInfo q{h, type, data, size};
    return fn(&q);
}

// Todas as instâncias de um contador com curinga. O buffer guarda itens e nomes.
std::vector<std::pair<std::wstring, double>> counterArray(PDH_HCOUNTER c, std::vector<uint64_t>& buf,
                                                          PDH_STATUS* status = nullptr, DWORD* count = nullptr) {
    std::vector<std::pair<std::wstring, double>> out;
    if (!c) return out;
    DWORD bytes = 0, n = 0;
    const DWORD fmt = PDH_FMT_DOUBLE | PDH_FMT_NOCAP100;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(c, fmt, &bytes, &n, nullptr);
    if (status) *status = st;
    if (st != PDH_STATUS(PDH_MORE_DATA)) return out;
    if (buf.size() * 8 < bytes) buf.resize(bytes / 8 + 1);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
    st = PdhGetFormattedCounterArrayW(c, fmt, &bytes, &n, items);
    if (status) *status = st;
    if (st != ERROR_SUCCESS) return out;
    if (count) *count = n;
    for (DWORD i = 0; i < n; ++i)
        if (items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)
            out.emplace_back(items[i].szName, items[i].FmtValue.doubleValue);
    return out;
}

}  // namespace

Sampler::Sampler() {
    LoadLibraryW(L"gdi32.dll");
    findGpus();
    if (PdhOpenQueryW(nullptr, 0, &query_) != ERROR_SUCCESS) { query_ = nullptr; return; }
    // Nomes em inglês valem em qualquer idioma do Windows com PdhAddEnglishCounter.
    stGpu_ = PdhAddEnglishCounterW(query_, L"\\GPU Engine(*)\\Utilization Percentage", 0, &cGpu_);
    if (stGpu_ != ERROR_SUCCESS) cGpu_ = nullptr;
    stZone_ = PdhAddEnglishCounterW(query_, L"\\Thermal Zone Information(*)\\High Precision Temperature", 0, &cZone_);
    if (stZone_ != ERROR_SUCCESS) cZone_ = nullptr;
}

Sampler::~Sampler() {
    if (query_) PdhCloseQuery(query_);
    if (const auto close = proc<NTSTATUS(APIENTRY*)(kmt::CloseAdapter*)>(L"gdi32.dll", "D3DKMTCloseAdapter"))
        for (const Gpu& g : gpus_) { kmt::CloseAdapter c{g.handle}; close(&c); }
}

void Sampler::findGpus() {
    const auto enumerate = proc<NTSTATUS(APIENTRY*)(kmt::EnumAdapters2*)>(L"gdi32.dll", "D3DKMTEnumAdapters2");
    if (!enumerate) return;
    kmt::EnumAdapters2 e{};
    if (enumerate(&e) < 0 || !e.NumAdapters) return;
    std::vector<kmt::AdapterInfo> info(e.NumAdapters);
    e.pAdapters = info.data();
    if (enumerate(&e) < 0) return;
    for (UINT i = 0; i < e.NumAdapters; ++i) {
        Gpu g;
        g.handle = info[i].hAdapter;
        g.luid = info[i].AdapterLuid;
        kmt::RegistryInfo reg{};
        if (queryAdapter(g.handle, kmt::AdapterRegistryInfo, &reg, sizeof reg) >= 0) g.name = reg.AdapterString;
        kmt::SegmentSizeInfo seg{};
        if (queryAdapter(g.handle, kmt::SegmentSize, &seg, sizeof seg) >= 0) g.dedicatedBytes = seg.DedicatedVideoMemorySize;
        UINT type = 0;
        if (queryAdapter(g.handle, kmt::AdapterType, &type, sizeof type) >= 0)
            g.software = (type & kmt::kSoftwareDevice) || !(type & kmt::kRenderSupported);
        gpus_.push_back(std::move(g));
        // Dedicada = a GPU real com mais memória de vídeo própria.
        const Gpu& a = gpus_.back();
        if (!a.software && (gpu_ < 0 || a.dedicatedBytes > gpus_[gpu_].dedicatedBytes)) gpu_ = int(gpus_.size()) - 1;
    }
}

Sample Sampler::sample() {
    Sample s;
    s.gpus.resize(gpus_.size());
    int64_t t = qpc();
    const auto lap = [&t] { const int64_t n = qpc(); const double ms = qpcSeconds(n - t) * 1000; t = n; return ms; };
    readSystem(s);    s.msSystem = lap();
    readPdh(s);       s.msPdh = lap();
    readGpuTemp(s);   s.msGpuTemp = lap();
    readProcesses(s); s.msProcesses = lap();
    return s;
}

void Sampler::readSystem(Sample& s) {
    MEMORYSTATUSEX m{sizeof m};
    if (GlobalMemoryStatusEx(&m)) { s.memTotal = m.ullTotalPhys; s.memUsed = m.ullTotalPhys - m.ullAvailPhys; }
    FILETIME fi, fk, fu;
    if (!GetSystemTimes(&fi, &fk, &fu)) return;
    const uint64_t idle = u64(fi), total = u64(fk) + u64(fu);  // o tempo de kernel já inclui o ocioso
    if (haveTimes_ && total > total_)
        s.cpu = std::clamp(100.0 * (1.0 - double(idle - idle_) / double(total - total_)), 0.0, 100.0);
    idle_ = idle; total_ = total; haveTimes_ = true;
}

void Sampler::readPdh(Sample& s) {
    if (!query_ || PdhCollectQueryData(query_) != ERROR_SUCCESS) return;
    // Instância: pid_N_luid_0xALTO_0xBAIXO_phys_N_eng_N_engtype_X. Soma os processos de
    // cada motor e fica com o motor mais ocupado, como o Gerenciador de Tarefas.
    std::map<std::wstring, double> engines;
    for (const auto& [name, v] : counterArray(cGpu_, buf_))
        if (const size_t p = name.find(L"luid_"); p != std::wstring::npos) engines[name.substr(p)] += v;
    for (size_t i = 0; i < gpus_.size(); ++i) {
        wchar_t tag[48];
        swprintf_s(tag, L"luid_0x%08X_0x%08X_", unsigned(gpus_[i].luid.HighPart), unsigned(gpus_[i].luid.LowPart));
        double& u = s.gpus[i].usage;
        for (const auto& [name, v] : engines)
            if (name.starts_with(tag)) u = std::min(u >= v ? u : v, 100.0);  // NaN perde a comparação
    }
    for (const auto& [name, v] : counterArray(cZone_, buf_, &s.zoneStatus, &s.zoneInstances))
        s.zones.push_back({name, v > 0 ? v / 10.0 - 273.15 : kNone});  // décimos de kelvin
}

void Sampler::readGpuTemp(Sample& s) {
    for (size_t i = 0; i < gpus_.size(); ++i) {
        if (gpus_[i].software) continue;
        kmt::PerfData d{};
        GpuReading& r = s.gpus[i];
        r.status = queryAdapter(gpus_[i].handle, kmt::AdapterPerfData, &d, sizeof d);
        if (r.status >= 0 && d.Temperature > 0) r.celsius = d.Temperature / 10.0;
    }
}

void Sampler::readProcesses(Sample& s) {
    using Fn = NTSTATUS(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
    static const auto fn = proc<Fn>(L"ntdll.dll", "NtQuerySystemInformation");
    if (!fn) return;
    if (buf_.size() < 65536) buf_.resize(65536);
    NTSTATUS st;
    ULONG need = 0;
    while ((st = fn(5 /*SystemProcessInformation*/, buf_.data(), ULONG(buf_.size() * 8), &need)) == NTSTATUS(0xC0000004))
        buf_.resize(std::max<size_t>(buf_.size() * 2, need / 8 + 8192));
    const int64_t now = qpc();
    if (st < 0) return;

    static const double cores = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    const double dt = prevQpc_ ? qpcSeconds(now - prevQpc_) : 0;
    std::map<Key, Prev> cur;
    for (auto* p = reinterpret_cast<const uint8_t*>(buf_.data());;) {
        const auto& i = *reinterpret_cast<const ProcInfo*>(p);
        const uint32_t pid = uint32_t(reinterpret_cast<uintptr_t>(i.UniqueProcessId));
        if (pid) {  // PID 0 = processo ocioso
            const Prev v{uint64_t(i.UserTime.QuadPart + i.KernelTime.QuadPart),
                         uint64_t(i.ReadTransferCount.QuadPart + i.WriteTransferCount.QuadPart)};
            const Key key{pid, i.CreateTime.QuadPart};
            Process r;
            r.pid = pid;
            r.privateBytes = uint64_t(i.WorkingSetPrivateSize.QuadPart);
            if (i.ImageName.Buffer) r.name.assign(i.ImageName.Buffer, i.ImageName.Length / sizeof(wchar_t));
            if (const auto it = prev_.find(key); it != prev_.end() && dt > 0) {
                r.cpu = double(v.cpu - it->second.cpu) / 1e7 / dt / cores * 100;  // unidades de 100 ns
                r.io = double(v.io - it->second.io) / dt;
            }
            cur.emplace(key, v);
            s.processes.push_back(std::move(r));
        }
        if (!i.NextEntryOffset) break;
        p += i.NextEntryOffset;
    }
    prev_ = std::move(cur);
    prevQpc_ = now;
}
