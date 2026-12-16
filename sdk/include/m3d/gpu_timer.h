#pragma once
#include "d3d11.h"

namespace m3d::d3d11 {
// Never stall the frame for a profiler result. Synchronous staging readback
// normally makes all three queries available. Disjoint samples are excluded.
class GpuTimer {
    ComPtr<ID3D11Query> frequency, start, stop;
    bool valid = false;

  public:
    explicit GpuTimer(ID3D11Device* device) {
        D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        if (FAILED(device->CreateQuery(&query, &frequency)))
            return;
        query.Query = D3D11_QUERY_TIMESTAMP;
        valid =
            SUCCEEDED(device->CreateQuery(&query, &start)) && SUCCEEDED(device->CreateQuery(&query, &stop));
        if (!valid)
            diagnostic("GPU sem timestamps de desempenho.");
    }
    void begin(ID3D11DeviceContext* context) {
        if (!valid)
            return;
        context->Begin(frequency.Get());
        context->End(start.Get());
    }
    void end(ID3D11DeviceContext* context) {
        if (!valid)
            return;
        context->End(stop.Get());
        context->End(frequency.Get());
    }
    double milliseconds(ID3D11DeviceContext* context) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info{};
        UINT64 first = 0, last = 0;
        auto read = [&](const auto& query, auto& data) {
            return context->GetData(query.Get(), &data, sizeof(data), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
        };
        if (!valid || !read(frequency, info) || info.Disjoint || !info.Frequency || !read(start, first) ||
            !read(stop, last) || last < first)
            return -1;
        return (last - first) * 1000. / info.Frequency;
    }
};
} // namespace m3d::d3d11
