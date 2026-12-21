#define UNICODE
#define _UNICODE
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <math.h>
#include "Scene.h"

// A signed-distance scene in world space. The camera orbits the kinetic
// sculpture. A second ray traces the reflection on the tiled obsidian floor.
static const char *hlsl = R"HLSL(
cbuffer View:register(b0){float clockTime;float width;float height;float unused;};
float4 vs(uint v:SV_VertexID):SV_Position{
 return float4(v==1?3:-1,v==2?3:-1,0,1);
}
float2 twist(float2 p,float a){float c=cos(a),s=sin(a);return float2(p.x*c-p.y*s,p.x*s+p.y*c);}
float2 objectAt(float3 p){
 p.y-=1.88;
 float2 best=float2(length(p)-.52,1.);
 float3 q=p;
 q.xz=twist(q.xz,clockTime*.54);q.yz=twist(q.yz,.45);
 float d=length(float2(length(q.xy)-.98,q.z))-.073;
 if(d<best.x)best=float2(d,2.);
 q=p;q.xy=twist(q.xy,-clockTime*.39);q.yz=twist(q.yz,1.06);
 d=length(float2(length(q.xy)-1.31,q.z))-.052;
 if(d<best.x)best=float2(d,3.);
 q=p;q.xz=twist(q.xz,-clockTime*.32);q.yz=twist(q.yz,-.32);
 d=length(float2(length(q.xy)-1.66,q.z))-.038;
 if(d<best.x)best=float2(d,4.);
 return best;
}
float3 normalAt(float3 p){
 float2 h=float2(.001,0);
 return normalize(float3(objectAt(p+h.xyy).x-objectAt(p-h.xyy).x,
 objectAt(p+h.yxy).x-objectAt(p-h.yxy).x,objectAt(p+h.yyx).x-objectAt(p-h.yyx).x));
}
float3 sky(float3 d){
 float3 sun=normalize(float3(-.6,.19,1));
 float glow=saturate(dot(d,sun));
 float3 c=lerp(float3(.68,.23,.24),float3(.014,.019,.065),saturate(d.y*3+.08));
 c+=float3(1,.56,.21)*(pow(glow,25)*.65+smoothstep(.992,.993,glow)*2.8);
 float2 p=floor(d.xy*530);
 c+=step(.9983,frac(sin(dot(p,float2(127.1,311.7)))*43758.54))*saturate(d.y*3);
 return c;
}
float3 trace(float3 origin,float3 ray,float limit,out bool hit){
 hit=false;
 float t=max(0.,length(origin-float3(0,1.88,0))-1.78);
 float lightSum=0;
 [loop]for(int i=0;i<78;i++){
 if(t>limit||t>20)break;
 float3 p=origin+t*ray;
 float2 m=objectAt(p);
 lightSum+=.00016/(.004+m.x*m.x);
 if(m.x<.001){hit=true;
 float3 n=normalAt(p);
 float3 l=normalize(float3(-.6,.8,-.4));
 float3 base=m.y<1.5?float3(1,.21,.034):m.y<2.5?float3(.18,.95,.79):m.y<3.5?float3(.99,.48,.14):float3(.45,.42,1.);
 float rim=pow(1.-saturate(dot(-ray,n)),2.8);
 float3 r=reflect(ray,n);
 float3 c=base*(.13+.82*saturate(dot(n,l))+rim*1.45)+.47*sky(r)+pow(saturate(dot(r,l)),46)*1.8;
 if(m.y<1.5)c+=float3(1.6,.55,.07)*(.8+.25*sin(41.*p.y+clockTime*4.));
 return c+lightSum*base*.52;
 }
 t+=m.x;
 }
 return sky(ray)+float3(.29,.67,.95)*lightSum*.36;
}
float4 ps(float4 pixel:SV_Position):SV_Target{
 float2 uv=(2*pixel.xy-float2(width,height))/height;uv.y=-uv.y;
 float a=.66*sin(clockTime*.43);
 float3 eye=float3(5.3*sin(a),1.65+.6*cos(clockTime*.7),-5.3*cos(a));
 float3 f=normalize(float3(0,1.67,0)-eye),r=normalize(cross(float3(0,1,0),f)),up=cross(f,r);
 float3 d=normalize(f*1.62+uv.x*r+uv.y*up);
 float t=d.y<-.001?-eye.y/d.y:1000;
 bool hit,mirror;float3 c=trace(eye,d,t,hit);
 if(!hit&&t<46.){
 float3 p=eye+t*d;
 float2 g=abs(frac(p.xz*.64+.5)-.5);
 float grid=1.-smoothstep(.001,.006+t*.0004,min(g.x,g.y));
 float3 surface=trace(p,reflect(d,float3(0,1,0)),20,mirror)*float3(.3,.39,.58);
 surface+=float3(.09,.62,.57)*grid*exp(-t*.12)+float3(.17,.042,.02)*exp(-length(p.xz));
 c=lerp(surface,c,smoothstep(14.,46.,t));
 }
 c*=1.-.12*dot(uv,uv);
 return float4(pow(saturate(c/(1.+c)),1./2.2),1);
}
)HLSL";
template <class T> struct Com {
  T *p = nullptr;
  T *operator->() { return p; }
  ~Com() {
    if (p)
      p->Release();
  }
};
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
static int compareMs(const void *a, const void *b) {
  double x = *(double *)a, y = *(double *)b;
  return (x > y) - (x < y);
}
static void stats(SceneReport &r) {
  auto copy = (double *)malloc(sizeof(double) * r.frames);
  if (!copy)
    return;
  double total = 0;
  for (int i = 0; i < r.frames; i++) {
    copy[i] = r.ms[i];
    total += copy[i];
  }
  qsort(copy, r.frames, sizeof(double), compareMs);
  r.mean = total / r.frames;
  r.fps = 1000 / r.mean;
  int n = (r.frames + 99) / 100;
  double worst = 0;
  for (int i = 0; i < n; i++)
    worst += copy[r.frames - 1 - i];
  r.low = 1000 * n / worst;
  r.slow = copy[(r.frames * 99 - 1) / 100];
  free(copy);
}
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
  Com<ID3DBlob> vs, ps, blob;
  CHECK(compile(hlsl, strlen(hlsl), NULL, NULL, NULL, "vs", "vs_5_0",
                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs.p, NULL));
  CHECK(compile(hlsl, strlen(hlsl), NULL, NULL, NULL, "ps", "ps_5_0",
                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps.p, NULL));
  stage = L"Device creation";
  Preview preview;
  Com<ID3D12Device> dev;
  CHECK(create((IDXGIAdapter1 *)adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev.p)));
  Com<ID3D12CommandQueue> queue;
  D3D12_COMMAND_QUEUE_DESC q = {};
  CHECK(dev->CreateCommandQueue(&q, IID_PPV_ARGS(&queue.p)));
  stage = L"Pipeline creation";
  D3D12_ROOT_PARAMETER param = {};
  param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  param.Constants.Num32BitValues = 4;
  param.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC root = {};
  root.NumParameters = 1;
  root.pParameters = &param;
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
  stage = L"Render window";
  WNDCLASSW wc = {};
  wc.lpfnWndProc = viewProc;
  wc.lpszClassName = L"PulseOrbit";
  wc.hInstance = GetModuleHandle(NULL);
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  RegisterClassW(&wc);
  int ww = (int)fmin(
      1280., fmin(GetSystemMetrics(SM_CXSCREEN) * .86, GetSystemMetrics(SM_CYSCREEN) * 1.42));
  RECT rect = {0, 0, ww, ww * 9 / 16};
  DWORD style = WS_CAPTION | WS_SYSMENU;
  AdjustWindowRect(&rect, style, FALSE);
  preview.window = CreateWindowW(wc.lpszClassName, L"Orbit   /   Warming up    •    Esc to stop",
                                 style, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
                                 rect.bottom - rect.top, NULL, NULL, wc.hInstance, (void *)stop);
  if (!preview.window) {
    wcscpy(r.status, L"Cannot create the render window.");
    return false;
  }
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
  if (!preview.event)
    return false;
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
  double start = sec(), prev = start, caption = start;
  bool warm = true;
  UINT64 frame = 0;
  while (r.frames < 65536) {
    MSG msg;
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
    if (InterlockedCompareExchange(stop, 0, 0)) {
      wcscpy(r.status, L"Stopped. Run again for a full result.");
      return false;
    }
    UINT i = swap->GetCurrentBackBufferIndex();
    CHECK(alloc->Reset());
    CHECK(list->Reset(alloc.p, state.p));
    list->SetGraphicsRootSignature(sig.p);
    list->RSSetViewports(1, &vp);
    list->RSSetScissorRects(1, &scissor);
    float params[4] = {(float)(prev - start), (float)r.width, (float)r.height, 0};
    list->SetGraphicsRoot32BitConstants(0, 4, params, 0);
    D3D12_RESOURCE_BARRIER bar = {};
    bar.Transition.pResource = buffers[i].p;
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    list->ResourceBarrier(1, &bar);
    list->OMSetRenderTargets(1, targets + i, FALSE, NULL);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    list->ResourceBarrier(1, &bar);
    CHECK(list->Close());
    ID3D12CommandList *lists[] = {list.p};
    queue->ExecuteCommandLists(1, lists);
    HRESULT presented = swap->Present(0, 0);
    CHECK(queue->Signal(fence.p, ++frame));
    CHECK(fence->SetEventOnCompletion(frame, preview.event));
    if (WaitForSingleObject(preview.event, 10000) != WAIT_OBJECT_0) {
      wcscpy(r.status, L"The GPU did not complete a frame in time.");
      return false;
    }
    CHECK(presented);
    CHECK(dev->GetDeviceRemovedReason());
    double end = sec();
    if (!warm)
      r.ms[r.frames++] = (end - prev) * 1000.;
    if (warm && end - start >= 1) {
      warm = false;
      start = end;
    }
    prev = end;
    if (!warm && end - start >= 15)
      break;
    if (end - caption > .5 && !warm) {
      wchar_t title[160];
      swprintf(title, 160, L"Orbit   /   %d × %d    •    %.1f s of 15    •    Esc to stop", r.width,
               r.height, end - start);
      SetWindowTextW(preview.window, title);
      caption = end;
    }
  }
  stats(r);
  wcscpy(r.status, L"Run complete. Frame times include presentation and synchronization.");
  return r.fps > 0;
}
