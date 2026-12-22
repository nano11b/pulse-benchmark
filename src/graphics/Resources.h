#pragma once
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

namespace orbit {
template <class T> struct Com {
  T *p = nullptr;
  Com() = default;
  Com(const Com &) = delete;
  Com &operator=(const Com &) = delete;
  T *operator->() { return p; }
  ~Com() {
    if (p)
      p->Release();
  }
};
inline HRESULT makeResource(ID3D12Device *device, D3D12_HEAP_TYPE type, UINT64 size,
                            ID3D12Resource **out) {
  D3D12_HEAP_PROPERTIES props{};
  props.Type = type;
  props.CreationNodeMask = props.VisibleNodeMask = 1;
  D3D12_RESOURCE_DESC desc{};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  desc.Width = size;
  desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
  desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  auto initial = D3D12_RESOURCE_STATE_COPY_DEST;
  if (type == D3D12_HEAP_TYPE_DEFAULT) {
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = desc.Height = 128;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
  } else if (type == D3D12_HEAP_TYPE_UPLOAD)
    initial = D3D12_RESOURCE_STATE_GENERIC_READ;
  return device->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc, initial, nullptr,
                                         IID_PPV_ARGS(out));
}

// A fixed seeded noise table used for spatially coherent terrain and atmosphere.
// Uploaded during the first warm-up command list, never in measured frames.
struct Grain {
  Com<ID3D12Resource> texture, upload;
  Com<ID3D12DescriptorHeap> srv;
  HRESULT setup(ID3D12Device *dev) {
    D3D12_DESCRIPTOR_HEAP_DESC d{};
    d.NumDescriptors = 1;
    d.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    d.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    HRESULT hr = dev->CreateDescriptorHeap(&d, IID_PPV_ARGS(&srv.p));
    if (FAILED(hr))
      return hr;
    hr = makeResource(dev, D3D12_HEAP_TYPE_DEFAULT, 0, &texture.p);
    if (FAILED(hr))
      return hr;
    hr = makeResource(dev, D3D12_HEAP_TYPE_UPLOAD, 128 * 128 * 4, &upload.p);
    if (FAILED(hr))
      return hr;
    D3D12_RANGE none{};
    void *mapped = nullptr;
    hr = upload->Map(0, &none, &mapped);
    if (FAILED(hr))
      return hr;
    UINT seed = 0x473236u;
    for (UINT i = 0; i < 128 * 128; i++) {
      seed ^= seed << 13;
      seed ^= seed >> 17;
      seed ^= seed << 5;
      static_cast<UINT *>(mapped)[i] = seed;
    }
    upload->Unmap(0, nullptr);
    dev->CreateShaderResourceView(texture.p, nullptr, srv->GetCPUDescriptorHandleForHeapStart());
    return S_OK;
  }
  void bind(ID3D12GraphicsCommandList *list, bool init) {
    if (init) {
      D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
      src.pResource = upload.p;
      src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
      src.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, 128, 128, 1, 512};
      dst.pResource = texture.p;
      dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
      D3D12_RESOURCE_BARRIER barrier{};
      barrier.Transition = {texture.p, 0, D3D12_RESOURCE_STATE_COPY_DEST,
                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
      list->ResourceBarrier(1, &barrier);
    }
    list->SetDescriptorHeaps(1, &srv.p);
    list->SetGraphicsRootDescriptorTable(1, srv->GetGPUDescriptorHandleForHeapStart());
  }
};

// One in-flight frame. Query slots can be reused after its fence completes.
// Resolve into separate offsets so only one CPU readback is needed, after capture.
struct Timer {
  Com<ID3D12QueryHeap> queries;
  Com<ID3D12Resource> readback;
  UINT64 hz = 0;
  void setup(ID3D12Device *dev, ID3D12CommandQueue *queue, UINT64 capacity) {
    D3D12_QUERY_HEAP_DESC q{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2, 0};
    if (FAILED(queue->GetTimestampFrequency(&hz)) || !hz ||
        FAILED(dev->CreateQueryHeap(&q, IID_PPV_ARGS(&queries.p))) ||
        FAILED(makeResource(dev, D3D12_HEAP_TYPE_READBACK, capacity * 16, &readback.p)))
      hz = 0;
  }
  void begin(ID3D12GraphicsCommandList *list) {
    if (hz)
      list->EndQuery(queries.p, D3D12_QUERY_TYPE_TIMESTAMP, 0);
  }
  void end(ID3D12GraphicsCommandList *list, UINT index) {
    if (!hz)
      return;
    list->EndQuery(queries.p, D3D12_QUERY_TYPE_TIMESTAMP, 1);
    list->ResolveQueryData(queries.p, D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, readback.p, 16ull * index);
  }
  double average(int frames) {
    if (!hz || frames < 1)
      return 0;
    D3D12_RANGE range{0, 16ull * frames}, none{};
    void *mapped = nullptr;
    if (FAILED(readback->Map(0, &range, &mapped)))
      return 0;
    auto p = static_cast<const UINT64 *>(mapped);
    double sum = 0;
    for (int i = 0; i < frames; ++i, p += 2) {
      if (p[1] <= p[0]) {
        sum = 0;
        break;
      }
      sum += double(p[1] - p[0]);
    }
    readback->Unmap(0, &none);
    return sum * 1000. / hz / frames;
  }
};
} // namespace orbit
