#define UNICODE
#define _UNICODE
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <math.h>
#include "Scene.h"

#include "src/graphics/Eclipse.h"
#include "src/graphics/FrameStats.h"
#include "src/graphics/Resources.h"

namespace {
using orbit::Com;
struct Module {
  HMODULE h;
  ~Module() {
    if (h)
      FreeLibrary(h);
  }
};
static LRESULT CALLBACK viewProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_CREATE)
    SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
  if (m == WM_CLOSE || (m == WM_KEYDOWN && w == VK_ESCAPE)) {
    auto stop = (LONG *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (stop)
      InterlockedExchange(stop, 1);
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
struct Preview {
  HWND window = nullptr;
  HANDLE event = nullptr;
  ~Preview() {
    if (window)
      DestroyWindow(window);
    if (event)
      CloseHandle(event);
  }
};
static void pump() {
  MSG msg;
  while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
}
} // namespace
#define CHECK(expr)                                                                                \
  do {                                                                                             \
    HRESULT hr = (expr);                                                                           \
    if (FAILED(hr)) {                                                                              \
      swprintf(r.status, 180, L"%ls failed (0x%08lX). Check DirectX 12 and your driver.", stage,   \
               (unsigned long)hr);                                                                 \
      return false;                                                                                \
    }                                                                                              \
  } while (0)
bool renderScene(void *adapter, volatile LONG *stop, SceneReport &r) {
  // Keep inputs, clear all outputs including a previous successful run. Avoid
  // placing a second 512 KiB report on a worker thread's limited stack.
  r.frames = r.stutters = 0;
  r.fps = r.mean = r.low = r.low01 = r.p50 = r.p95 = r.slow = r.p999 = r.gpuMs = r.cpuMs =
      r.vramMiB = r.peak = r.elapsed = 0;
  r.adapter[0] = 0;
  memset(r.ms, 0, sizeof(r.ms));
  if (!stop || !orbit::validTarget(r.width, r.height, r.quality)) {
    wcscpy(r.status, L"Invalid Orbit render settings.");
    return false;
  }
  auto stopped = [&]() {
    if (!InterlockedCompareExchange(stop, 0, 0))
      return false;
    wcscpy(r.status, L"Stopped. Run again for a full result.");
    return true;
  };
  if (stopped())
    return false;
  Module lib{LoadLibraryExW(L"d3d12.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32)},
      compiler{LoadLibraryExW(L"d3dcompiler_47.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32)};
  wcscpy(r.status, L"DirectX 12, the shader compiler or a compatible GPU is unavailable.");
  if (!lib.h || !compiler.h || !adapter)
    return false;
  auto create = (decltype(&D3D12CreateDevice))GetProcAddress(lib.h, "D3D12CreateDevice");
  auto serialize =
      (decltype(&D3D12SerializeRootSignature))GetProcAddress(lib.h, "D3D12SerializeRootSignature");
  auto compile = (pD3DCompile)GetProcAddress(compiler.h, "D3DCompile");
  if (!create || !serialize || !compile)
    return false;
  const wchar_t *stage = L"Shader compilation";
  Com<ID3DBlob> vs, ps, glintVS, glintPS, blob;
  auto shader = [&](const char *entry, const char *target, ID3DBlob **out) {
    return compile(orbit::eclipse, sizeof(orbit::eclipse) - 1, NULL, NULL, NULL, entry, target,
                   D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, NULL);
  };
  CHECK(shader("vs", "vs_5_0", &vs.p));
  CHECK(shader("ps", "ps_5_0", &ps.p));
  if (stopped())
    return false;
  CHECK(shader("particleVS", "vs_5_0", &glintVS.p));
  CHECK(shader("particlePS", "ps_5_0", &glintPS.p));
  auto gpu = static_cast<IDXGIAdapter1 *>(adapter);
  DXGI_ADAPTER_DESC1 info{};
  if (SUCCEEDED(gpu->GetDesc1(&info)))
    lstrcpynW(r.adapter, info.Description, 160);
  stage = L"Device creation";
  Preview preview;
  Com<ID3D12Device> dev;
  CHECK(create((IDXGIAdapter1 *)adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev.p)));
  Com<ID3D12CommandQueue> queue;
  D3D12_COMMAND_QUEUE_DESC q = {};
  CHECK(dev->CreateCommandQueue(&q, IID_PPV_ARGS(&queue.p)));
  stage = L"Pipeline creation";
  D3D12_ROOT_PARAMETER params[2]{};
  params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[0].Constants.Num32BitValues = 4;
  params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
  params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[1].DescriptorTable = {1, &range};
  params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_STATIC_SAMPLER_DESC sampler{};
  sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
  sampler.MaxAnisotropy = 1;
  sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC root = {};
  root.NumParameters = 2;
  root.pParameters = params;
  root.NumStaticSamplers = 1;
  root.pStaticSamplers = &sampler;
  CHECK(serialize(&root, D3D_ROOT_SIGNATURE_VERSION_1, &blob.p, NULL));
  Com<ID3D12RootSignature> sig;
  CHECK(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                 IID_PPV_ARGS(&sig.p)));
  Com<ID3D12PipelineState> state;
  D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {};
  pd.pRootSignature = sig.p;
  pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
  pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
  pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
  pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  pd.RasterizerState.DepthClipEnable = TRUE;
  auto &blend = pd.BlendState.RenderTarget[0];
  blend.SrcBlend = blend.SrcBlendAlpha = D3D12_BLEND_ONE;
  blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_ZERO;
  blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
  blend.LogicOp = D3D12_LOGIC_OP_NOOP;
  blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
  pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  pd.SampleMask = UINT_MAX;
  pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  pd.NumRenderTargets = 1;
  pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
  pd.SampleDesc.Count = 1;
  CHECK(dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&state.p)));
  Com<ID3D12PipelineState> glints;
  pd.VS = {glintVS->GetBufferPointer(), glintVS->GetBufferSize()};
  pd.PS = {glintPS->GetBufferPointer(), glintPS->GetBufferSize()};
  blend.BlendEnable = TRUE;
  blend.DestBlend = D3D12_BLEND_ONE;
  CHECK(dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&glints.p)));
  stage = L"Texture allocation";
  orbit::Grain grain;
  CHECK(grain.setup(dev.p));
  constexpr size_t capacity = sizeof(r.ms) / sizeof(r.ms[0]);
  orbit::Timer timer;
  timer.setup(dev.p, queue.p, capacity);
  if (stopped())
    return false;
  stage = L"Render window";
  WNDCLASSW wc = {};
  wc.lpfnWndProc = viewProc;
  wc.lpszClassName = L"PulseOrbit";
  wc.hInstance = GetModuleHandle(NULL);
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  RegisterClassW(&wc);
  MONITORINFO monitor{sizeof(MONITORINFO)};
  if (!GetMonitorInfoW(MonitorFromWindow(r.owner, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
    wcscpy(r.status, L"Cannot locate the selected display.");
    return false;
  }
  RECT area = r.fullscreen ? monitor.rcMonitor : monitor.rcWork;
  int w = area.right - area.left, h = area.bottom - area.top;
  DWORD style = WS_POPUP;
  RECT rect = {0, 0, w, h};
  if (!r.fullscreen) {
    double scale = fmin(1., fmin(.88 * w / r.width, .84 * h / r.height));
    rect.right = (LONG)(r.width * scale);
    rect.bottom = (LONG)(r.height * scale);
    style = WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&rect, style, FALSE);
  }
  int ww = rect.right - rect.left, wh = rect.bottom - rect.top;
  preview.window = CreateWindowW(wc.lpszClassName, L"Orbit  /  Eclipse     •     Esc to stop",
                                 style, area.left + (w - ww) / 2, area.top + (h - wh) / 2, ww, wh,
                                 NULL, NULL, wc.hInstance, (void *)stop);
  if (!preview.window) {
    wcscpy(r.status, L"Cannot create the render window.");
    return false;
  }
  stage = L"Swap chain allocation";
  Com<IDXGIFactory2> factory;
  CHECK(((IDXGIAdapter1 *)adapter)->GetParent(IID_PPV_ARGS(&factory.p)));
  DXGI_SWAP_CHAIN_DESC1 desc = {};
  desc.Width = r.width;
  desc.Height = r.height;
  desc.Format = pd.RTVFormats[0];
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  desc.Scaling = DXGI_SCALING_STRETCH;
  Com<IDXGISwapChain1> chain;
  Com<IDXGISwapChain3> swap;
  CHECK(factory->CreateSwapChainForHwnd(queue.p, preview.window, &desc, NULL, NULL, &chain.p));
  CHECK(chain->QueryInterface(IID_PPV_ARGS(&swap.p)));
  factory->MakeWindowAssociation(preview.window, DXGI_MWA_NO_ALT_ENTER);
  Com<ID3D12DescriptorHeap> heap;
  D3D12_DESCRIPTOR_HEAP_DESC hd = {};
  hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
  hd.NumDescriptors = 2;
  CHECK(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap.p)));
  Com<ID3D12Resource> buffers[2];
  D3D12_CPU_DESCRIPTOR_HANDLE targets[2];
  for (UINT i = 0; i < 2; i++) {
    CHECK(swap->GetBuffer(i, IID_PPV_ARGS(&buffers[i].p)));
    targets[i] = heap->GetCPUDescriptorHandleForHeapStart();
    targets[i].ptr += i * dev->GetDescriptorHandleIncrementSize(hd.Type);
    dev->CreateRenderTargetView(buffers[i].p, NULL, targets[i]);
  }
  Com<ID3D12CommandAllocator> alloc;
  Com<ID3D12GraphicsCommandList> list;
  Com<ID3D12Fence> fence;
  CHECK(dev->CreateCommandAllocator(q.Type, IID_PPV_ARGS(&alloc.p)));
  CHECK(dev->CreateCommandList(0, q.Type, alloc.p, state.p, IID_PPV_ARGS(&list.p)));
  CHECK(list->Close());
  CHECK(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence.p)));
  preview.event = CreateEvent(NULL, FALSE, FALSE, NULL);
  if (!preview.event) {
    wcscpy(r.status, L"Unable to create a GPU completion event.");
    return false;
  }
  stage = L"Rendering";
  ShowWindow(preview.window, SW_SHOWNORMAL);
  D3D12_VIEWPORT vp = {0, 0, (float)r.width, (float)r.height, 0, 1};
  D3D12_RECT scissor = {0, 0, r.width, r.height};
  LARGE_INTEGER hz;
  QueryPerformanceFrequency(&hz);
  auto sec = [&]() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart / (double)hz.QuadPart;
  };
  double start = sec(), prev = start, cpuTotal = 0;
  bool warm = true;
  UINT64 frame = 0;
  for (;;) {
    pump();
    if (stopped())
      return false;
    if (IsIconic(preview.window)) {
      wcscpy(r.status, L"Orbit was minimized. Run again with the scene visible.");
      return false;
    }
    if ((size_t)r.frames >= capacity) {
      wcscpy(r.status, L"Frame buffer full before 15 seconds. Increase quality or resolution.");
      return false;
    }
    double cpuStart = sec();
    UINT i = swap->GetCurrentBackBufferIndex();
    CHECK(alloc->Reset());
    CHECK(list->Reset(alloc.p, state.p));
    list->SetGraphicsRootSignature(sig.p);
    grain.bind(list.p, frame == 0);
    timer.begin(list.p);
    list->RSSetViewports(1, &vp);
    list->RSSetScissorRects(1, &scissor);
    float constants[4] = {(float)(prev - start), (float)r.width, (float)r.height, (float)r.quality};
    list->SetGraphicsRoot32BitConstants(0, 4, constants, 0);
    D3D12_RESOURCE_BARRIER bar = {};
    bar.Transition.pResource = buffers[i].p;
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    list->ResourceBarrier(1, &bar);
    list->OMSetRenderTargets(1, targets + i, FALSE, NULL);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    list->SetPipelineState(glints.p);
    list->DrawInstanced(6, r.quality == 1 ? 256 : r.quality == 2 ? 4096 : 1024, 0, 0);
    timer.end(list.p, r.frames);
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    list->ResourceBarrier(1, &bar);
    CHECK(list->Close());
    ID3D12CommandList *lists[] = {list.p};
    queue->ExecuteCommandLists(1, lists);
    double submitted = sec();
    HRESULT presented = swap->Present(0, 0);
    CHECK(queue->Signal(fence.p, ++frame));
    CHECK(fence->SetEventOnCompletion(frame, preview.event));
    // Drain in-flight writes before destroying resources. Dispatch Escape and
    // close messages while waiting, even on very slow renderers.
    for (;;) {
      DWORD wait =
          MsgWaitForMultipleObjectsEx(1, &preview.event, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
      if (wait == WAIT_OBJECT_0)
        break;
      CHECK(dev->GetDeviceRemovedReason());
      if (wait == WAIT_OBJECT_0 + 1)
        pump();
      if (wait == WAIT_FAILED || sec() - submitted > 10.) {
        wcscpy(r.status, L"GPU timeout. Check the driver or reduce scene settings.");
        return false;
      }
    }
    CHECK(presented);
    CHECK(dev->GetDeviceRemovedReason());
    if (stopped())
      return false;
    if (presented != S_OK) {
      wcscpy(r.status, L"Presentation interrupted. Keep Orbit visible for the entire capture.");
      return false;
    }
    double end = sec();
    if (warm) {
      if (end - start >= 1.) {
        warm = false;
        start = end;
      }
    } else {
      cpuTotal += submitted - cpuStart;
      r.ms[r.frames++] = (end - prev) * 1000.;
      if (end - start >= 15.)
        break;
    }
    prev = end;
  }
  if (!orbit::summarize(r)) {
    wcscpy(r.status, L"Could not summarize the frame-time samples.");
    return false;
  }
  r.cpuMs = 1000. * cpuTotal / r.frames;
  r.gpuMs = timer.average(r.frames);
  Com<IDXGIAdapter3> memory;
  DXGI_QUERY_VIDEO_MEMORY_INFO usage{};
  if (SUCCEEDED(gpu->QueryInterface(IID_PPV_ARGS(&memory.p))) &&
      SUCCEEDED(memory->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &usage)))
    r.vramMiB = double(usage.CurrentUsage) / 1048576.;
  wcscpy(r.status, L"Capture complete. Frame times include presentation and synchronization.");
  return true;
}
