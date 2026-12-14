// SyncRenderer contributors modified this file on 2026-12-14. Licensed under GNU GPL v3 or later.
// Stage 7B experimental native input. Included by SyncRenderer.cpp only.
// The original presenter and its RenderThread/Genlock remain in use.
#include "../../../thirdparty/LAVFilters/src/include/IMediaSideData.h"
#include <cmath>
namespace {
using Microsoft::WRL::ComPtr;
static bool Native7BEnabled() {
    wchar_t f[2]{};
    return GetEnvironmentVariableW(L"SYNC_HDR7B_NATIVE",f,_countof(f))==1 && f[0]==L'1';
}
static bool Native7BResult(const char* name,HRESULT hr) {
    char line[256]{};StringCchPrintfA(line,_countof(line),"Stage 7B %s: 0x%08lX\r\n",name,(unsigned long)hr);
    SyncHdr5ALog(line);return SUCCEEDED(hr);
}
static bool Native7BSame(LUID a,LUID b){return a.LowPart==b.LowPart && a.HighPart==b.HighPart;}
static double Native7BNow(){LARGE_INTEGER a{},b{};QueryPerformanceCounter(&a);QueryPerformanceFrequency(&b);return 1000.0*double(a.QuadPart)/double(b.QuadPart);}
struct Native7BMutex { HANDLE h;bool held=false;explicit Native7BMutex(HANDLE v):h(v){if(h){DWORD r=WaitForSingleObject(h,2000);held=r==WAIT_OBJECT_0;if(r==WAIT_ABANDONED)ReleaseMutex(h);}}~Native7BMutex(){if(held)ReleaseMutex(h);} };
static bool Native7BAdapter(IDirect3DDevice9* d9,LUID& luid,UINT& index){
    if(!d9)return false;
    ComPtr<IDirect3D9> api;ComPtr<IDirect3D9Ex> ex;D3DDEVICE_CREATION_PARAMETERS cp{};
    if(FAILED(d9->GetDirect3D(api.GetAddressOf()))||FAILED(api.As(&ex))||FAILED(d9->GetCreationParameters(&cp))||FAILED(ex->GetAdapterLUID(cp.AdapterOrdinal,&luid)))return false;
    ComPtr<IDXGIFactory1> f;if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(f.GetAddressOf()))))return false;
    for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;HRESULT hr=f->EnumAdapters1(i,a.GetAddressOf());if(FAILED(hr))return false;DXGI_ADAPTER_DESC1 ad{};if(SUCCEEDED(a->GetDesc1(&ad))&&Native7BSame(luid,ad.AdapterLuid)){index=i;return true;}}
}
static bool IsTenBitSDR() {
    wchar_t value[2]{};
    return GetEnvironmentVariableW(L"SYNC_SDR10", value, 2) == 1 && value[0] == L'1';
}
static bool Native7BType(const AM_MEDIA_TYPE& mt){
    return mt.majortype==MEDIATYPE_Video&&(mt.subtype==MEDIASUBTYPE_P010 || (IsTenBitSDR() && mt.subtype.Data1==FOURCC_P210))&&mt.formattype==FORMAT_VideoInfo2&&mt.pbFormat&&mt.cbFormat>=sizeof(VIDEOINFOHEADER2);
}
static bool Native7BStage14Enabled() {
    static const bool enabled=[](){wchar_t f[2]{};return GetEnvironmentVariableW(L"SYNC_HDR14_DV_DTM",f,_countof(f))==1&&f[0]==L'1';}();
    return enabled;
}
static void Native7BStage14Log(const char* line) {
    wchar_t path[MAX_PATH]{};
    const DWORD n=GetTempPathW(_countof(path),path);
    if(!n||n>=_countof(path)||FAILED(StringCchCatW(path,_countof(path),L"SyncRenderer_Stage15.log")))return;
    HANDLE f=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){DWORD written=0;WriteFile(f,line,static_cast<DWORD>(std::strlen(line)),&written,nullptr);CloseHandle(f);}
}
struct Stage15Vector { float v[4]{}; };
struct Native7BDvConstants {
    float enableDtm=0,targetPeakPQ=1,sourceMaxPQ=1,sourceAvgPQ=0;
    Stage15Vector matrix[6], params, bounds[3], segments[24], coeff[144];
};
static_assert(sizeof(Native7BDvConstants)==179*16);
static bool Stage15Map(const MediaSideDataDOVIMetadata& m,Native7BDvConstants& f){
    const auto& h=m.Header;
    if(h.rpu_type!=2 || h.bl_bit_depth!=10 || h.coef_log2_denom>32)return false;
    const auto& c=m.ColorMetadata;
    double scale=std::ldexp(1.,-int(h.coef_log2_denom));
    for(int i=0;i<3;i++){
        double sum=0,lin=0;
        for(int j=0;j<3;j++){
            double a=c.ycc_to_rgb_matrix[3*i+j],b=c.rgb_to_lms_matrix[3*i+j];
            if(!(fabs(a)<16&&fabs(b)<16))return false;
            f.matrix[i].v[j]=float(a); f.matrix[i+3].v[j]=float(b);
            sum+=fabs(a);lin+=fabs(b);
        }
        if(sum<0.01||lin<0.01||!(fabs(c.ycc_to_rgb_offset[i])<=1))return false;
        f.matrix[i].v[3]=float(c.ycc_to_rgb_offset[i]);
        const auto& q=m.Mapping.curves[i];
        int n=int(q.num_pivots)-1;
        if(n<1||n>8||q.pivots[n]>1023)return false;
        f.bounds[i]={q.pivots[0]/1023.f,q.pivots[n]/1023.f,float(n),0};
        for(int k=0;k<n;k++){
            if(q.pivots[k]>=q.pivots[k+1])return false;
            int t=i*8+k;
            auto& v=f.segments[t].v;
            v[0]=q.pivots[k+1]/1023.f;
            if(q.mapping_idc[k]==0){
                if(q.poly_order[k]<1||q.poly_order[k]>2)return false;
                for(int j=0;j<=q.poly_order[k];j++)v[j+1]=float(q.poly_coef[k][j]*scale);
            }else if(q.mapping_idc[k]==1){
                int order=q.mmr_order[k];
                if(order<1||order>3)return false;
                v[1]=float(q.mmr_constant[k]*scale);
                f.coeff[6*t].v[3]=float(order);
                for(int j=0;j<order;j++)for(int l=0;l<7;l++)
                    f.coeff[6*t+2*j+(l>=3)].v[l<3?l:l-3]=float(q.mmr_coef[k][j][l]*scale);
            }else return false;
        }
    }
    f.params.v[0]=1;
    return true;
}
static float Native7BNitsToPQ(float nits) {
    const double m1=2610.0/16384.0,m2=2523.0/32.0;
    const double c1=3424.0/4096.0,c2=2413.0/128.0,c3=2392.0/128.0;
    const double l=std::pow(std::max(0.0,std::min(10000.0,static_cast<double>(nits)))/10000.0,m1);
    const double p=std::pow((c1+c2*l)/(1.0+c3*l),m2);
    return static_cast<float>(std::max(0.0,std::min(1.0,p)));
}
static const char* Stage15Read(IMediaSample* sample,Native7BDvConstants& f,bool full){
    ComPtr<IMediaSideData> side;
    if(FAILED(sample->QueryInterface(IID_PPV_ARGS(side.GetAddressOf()))))return "HDR10";
    const BYTE* raw=nullptr;size_t size=0;
    auto readPlus=[&]()->const char*{
    if(!full&&SUCCEEDED(side->GetSideData(IID_MediaSideDataHDR10Plus,&raw,&size))&&raw&&size>=sizeof(MediaSideDataHDR10Plus)){
        MediaSideDataHDR10Plus m{};std::memcpy(&m,raw,sizeof m);
        if(m.num_windows!=1)return "HDR10_WINDOW_FALLBACK";
        auto& w=m.windows[0];
        double peak=0;
        for(double x:w.maxscl){if(!(x>=0&&x<=1))return "HDR10";peak=std::max(peak,x);}
        if(peak>0&&w.average_maxrgb>=0&&w.average_maxrgb<=peak){
            f.sourceMaxPQ=Native7BNitsToPQ(float(peak*10000));
            f.sourceAvgPQ=Native7BNitsToPQ(float(w.average_maxrgb*10000));f.enableDtm=1;
            return "HDR10+_MaxSCL";
        }
    }
        return "HDR10";
    };
    if(SUCCEEDED(side->GetSideData(IID_MediaSideDataDOVIMetadataV2,&raw,&size))&&raw&&size>=sizeof(MediaSideDataDOVIMetadata)){
        MediaSideDataDOVIMetadata m{};
        std::memcpy(&m,raw,sizeof m);
        bool mapped=(bool(m.Header.bl_video_full_range_flag)==full)&&Stage15Map(m,f);
        if(full&&!mapped)return "DV_INVALID";
        if(m.Header.rpu_type==2)for(const auto& e:m.Extensions){
            if(e.level!=1)continue;
            auto& l=e.Level1;
            if(l.max_pq>4095||!l.max_pq||l.avg_pq>l.max_pq||l.min_pq>l.avg_pq)continue;
            f.sourceMaxPQ=l.max_pq/4095.f;f.sourceAvgPQ=l.avg_pq/4095.f;f.enableDtm=1;
            return mapped?"DV_MAP_L1":"DV_L1_BASE";
        }
        if(mapped)return "DV_MAP";
    }
    return readPlus();
}
static float Native7BQueryDisplayPeakNits(ID3D11Device* device,HMONITOR monitor) {
    if(!device)return 1000.0f;
    ComPtr<IDXGIDevice> dxgi;
    if(FAILED(device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()))))return 1000.0f;
    ComPtr<IDXGIAdapter> adapter;
    if(FAILED(dxgi->GetAdapter(adapter.GetAddressOf())))return 1000.0f;
    for(UINT i=0;;++i) {
        ComPtr<IDXGIOutput> output;
        const HRESULT enumHr=adapter->EnumOutputs(i,output.GetAddressOf());
        if(enumHr==DXGI_ERROR_NOT_FOUND)break;
        if(FAILED(enumHr))continue;
        DXGI_OUTPUT_DESC desc{};
        if(FAILED(output->GetDesc(&desc))||(monitor&&desc.Monitor!=monitor))continue;
        ComPtr<IDXGIOutput6> output6;DXGI_OUTPUT_DESC1 desc1{};
        if(SUCCEEDED(output.As(&output6))&&SUCCEEDED(output6->GetDesc1(&desc1))) {
            const float peak=desc1.MaxLuminance;
            if(peak>=100.0f&&peak<=10000.0f)return peak;
        }
    }
    return 1000.0f;
}
static const char kNative7BShader[]=R"HLSL(
Texture2D<uint> YPlane:register(t0);
Texture2D<uint2> UVPlane:register(t1);
cbuffer DvFrameConstants:register(b0) {
  float DvEnable;
  float DvTargetPeakPQ;
  float DvSourceMaxPQ;
  float DvSourceAvgPQ;
  float4 M[6], flags, limits[3], seg[24], weights[144];
};
float4 VS(uint id:SV_VertexID):SV_Position {
  float2 p=id==0?float2(-1,-1):(id==1?float2(-1,3):float2(3,-1));return float4(p,0,1);
}
float3 linearPQ(float3 x){
  float3 t=pow(saturate(x),32.0/2523);
  return pow(max(t-3424.0/4096,0)/(2413.0/128-2392.0/128*t),16384.0/2610);
}
float3 encodePQ(float3 x){
  float3 t=pow(saturate(x),2610.0/16384);
  return pow((3424.0/4096+2413.0/128*t)/(1+2392.0/128*t),2523.0/32);
}
float curve(float3 x,int i){
  int t=i*8;
  [loop] for(int j=1;j<int(limits[i].z);j++){if(x[i]<seg[t].x)break;t++;}
  float4 k=seg[t];
  float v=k.y;
  int count=int(weights[t*6].w);
  if(count==0)v+=x[i]*(k.z+x[i]*k.w);
  else {
    float3 a=x;float4 b=float4(x.x*x.y,x.x*x.z,x.y*x.z,x.x*x.y*x.z);
    float4 base=b;
    [loop] for(int j=0;j<count;j++){
      v+=dot(a,weights[t*6+j*2].xyz)+dot(b,weights[t*6+j*2+1]);
      a*=x;b*=base;
    }
  }
  return clamp(v,limits[i].x,limits[i].y);
}
float3 decodeDV(float3 x){
  float3 z=float3(curve(x,0),curve(x,1),curve(x,2))-float3(M[0].w,M[1].w,M[2].w);
  z=linearPQ(mul(float3x3(M[0].xyz,M[1].xyz,M[2].xyz),z));
  z=mul(float3x3(M[3].xyz,M[4].xyz,M[5].xyz),z);
  return encodePQ(mul(float3x3(3.064397,-2.165961,.101557,-.656131,1.785569,-.129440,.017361,-.047245,1.029889),z));
}
float3 ApplyDvL1ToneMap(float3 pqRgb) {
  float target=clamp(DvTargetPeakPQ,0.01,1.0);
  float sourcePeak=saturate(DvSourceMaxPQ);
  float sourceAverage=saturate(DvSourceAvgPQ);
  float knee=clamp(max(target*0.68,sourceAverage*1.20),target*0.55,target*0.88);
  float peak=max(pqRgb.r,max(pqRgb.g,pqRgb.b));
  if(sourcePeak>target*1.02 && peak>knee) {
    float x=saturate((peak-knee)/max(sourcePeak-knee,1.0e-4));
    // Low-cost PQ-domain shoulder; one scale factor preserves RGB chromaticity.
    float q=(sourcePeak-knee)/(target-knee); float shaped=q*x/(1+(q-1)*x);
    float mappedPeak=knee+(target-knee)*shaped;
    pqRgb=encodePQ(linearPQ(pqRgb)*linearPQ(mappedPeak).x/max(linearPQ(peak).x,1e-8));
  }
  return pqRgb;
}
float4 PS(float4 pos:SV_Position):SV_Target {
  uint2 p=uint2(pos.xy); uint y10=YPlane.Load(int3(p,0))>>6;
  // Limited P010. Clamp to visible extent, not allocation padding.
  float2 uvp=clamp((float2(p)-float2(CHROMA_X,CHROMA_Y))*0.5,float2(0,0),float2(VISIBLE_W/2-1,VISIBLE_H/2-1));
  #if CHROMA_MODE == 0
  uvp=float2(p>>1);
  #endif
  int2 lo=int2(floor(uvp)),hi=min(lo+1,int2(VISIBLE_W/2-1,VISIBLE_H/2-1));float2 f=frac(uvp);
  float2 a=float2(UVPlane.Load(int3(lo,0))>>6),b=float2(UVPlane.Load(int3(hi.x,lo.y,0))>>6);
  float2 c=float2(UVPlane.Load(int3(lo.x,hi.y,0))>>6),d=float2(UVPlane.Load(int3(hi,0))>>6);
  float2 uv=lerp(lerp(a,b,f.x),lerp(c,d,f.x),f.y);
  float y=(float(y10)-64.0)/876.0,cb=(uv.x-512.0)/896.0,cr=(uv.y-512.0)/896.0;
  #if SDR709
  float3 rgb=float3(y+1.5748*cr,y-0.1873242729*cb-0.4681242729*cr,y+1.8556*cb);
  return float4(saturate(rgb),1);
  #else
  float3 rgb=float3(y+1.4746*cr,y-0.1645531268*cb-0.5713531268*cr,y+1.8814*cb);
  if(flags.x>0.5)rgb=decodeDV(float3(float(y10),uv)/1023.0);
  rgb=saturate(rgb);
  if(DvEnable>0.5) rgb=ApplyDvL1ToneMap(rgb);
  return float4(saturate(rgb),1);
  #endif
}
)HLSL";
} // namespace

struct GothSync::SyncNative7BState {
    UINT W=0,H=0,aw=0,ah=0,chroma=0;bool full=false,sdr=false,configured=false;
    CCritSec receiveLock;
    std::atomic_bool cancel{true},ready{false};std::atomic<REFERENCE_TIME> clockStart{0};
    HANDLE mutex=nullptr,shareHandle=nullptr;
    ComPtr<IDirect3DDevice9> d9;ComPtr<IDirect3DTexture9> tex9;ComPtr<IDirect3DSurface9> share9;ComPtr<IDirect3DQuery9> event9;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11Texture2D> plane,target,share11;
    ComPtr<ID3D11ShaderResourceView> yv,uvv;ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11RasterizerState> rs;ComPtr<ID3D11Query> event11;
    ComPtr<ID3D11Buffer> dvConstants;
    HMONITOR displayMonitor=nullptr;float displayPeakNits=1000.0f,displayPeakPQ=0.7518f;bool displayPeakQueried=false;
    unsigned frames=0,doviFrames=0,noDoviFrames=0;double sumMs=0,maxMs=0;
    bool Init11(const D3D11_TEXTURE2D_DESC& sd){
        aw=sd.Width;ah=sd.Height;
        if(!Native7BResult("OpenSharedResource RGB10",dev->OpenSharedResource(shareHandle,IID_PPV_ARGS(share11.GetAddressOf()))))return false;
        D3D11_TEXTURE2D_DESC sh{};share11->GetDesc(&sh);if(sh.Format!=DXGI_FORMAT_R10G10B10A2_UNORM||sh.Width!=W||sh.Height!=H)return false;
        D3D11_TEXTURE2D_DESC d{};d.Width=aw;d.Height=ah;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_P010;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(!Native7BResult("GPU-only P010 texture",dev->CreateTexture2D(&d,nullptr,plane.GetAddressOf())))return false;
        // Explicit plane selection avoids alias ambiguity in D3D11.3.
        ComPtr<ID3D11Device3> d3;
        if(SUCCEEDED(dev.As(&d3))){
            D3D11_SHADER_RESOURCE_VIEW_DESC1 v{};v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;v.Texture2D.MipLevels=1;v.Format=DXGI_FORMAT_R16_UINT;v.Texture2D.PlaneSlice=0;
            ComPtr<ID3D11ShaderResourceView1> y,u;HRESULT hy=d3->CreateShaderResourceView1(plane.Get(),&v,y.GetAddressOf());v.Format=DXGI_FORMAT_R16G16_UINT;v.Texture2D.PlaneSlice=1;HRESULT hu=d3->CreateShaderResourceView1(plane.Get(),&v,u.GetAddressOf());
            Native7BResult("SRV1 Y",hy);Native7BResult("SRV1 UV",hu);if(SUCCEEDED(hy)&&SUCCEEDED(hu)){yv=y;uvv=u;}
        }
        if(!yv||!uvv){yv.Reset();uvv.Reset();D3D11_SHADER_RESOURCE_VIEW_DESC v{};v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;v.Texture2D.MipLevels=1;v.Format=DXGI_FORMAT_R16_UINT;if(!Native7BResult("SRV Y",dev->CreateShaderResourceView(plane.Get(),&v,yv.GetAddressOf())))return false;v.Format=DXGI_FORMAT_R16G16_UINT;if(!Native7BResult("SRV UV",dev->CreateShaderResourceView(plane.Get(),&v,uvv.GetAddressOf())))return false;}
        d.Width=W;d.Height=H;d.Format=DXGI_FORMAT_R10G10B10A2_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(!Native7BResult("RGB10 target",dev->CreateTexture2D(&d,nullptr,target.GetAddressOf()))||!Native7BResult("RGB10 RTV",dev->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf())))return false;
        Native7BDvConstants initialDv{};initialDv.targetPeakPQ=Native7BNitsToPQ(1000.0f);D3D11_SUBRESOURCE_DATA initialDvData{};initialDvData.pSysMem=&initialDv;
        D3D11_BUFFER_DESC dvDesc{};dvDesc.ByteWidth=sizeof(Native7BDvConstants);dvDesc.Usage=D3D11_USAGE_DYNAMIC;dvDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;dvDesc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(!Native7BResult("DV per-frame constant buffer",dev->CreateBuffer(&dvDesc,&initialDvData,dvConstants.GetAddressOf())))return false;
        const std::string ws=std::to_string(W),hs=std::to_string(H),cs=std::to_string(chroma);
        const D3D_SHADER_MACRO defines[]={{"VISIBLE_W",ws.c_str()},{"VISIBLE_H",hs.c_str()},{"CHROMA_MODE",cs.c_str()},{"CHROMA_X",chroma==2?"0.5":"0.0"},{"CHROMA_Y",chroma==1||chroma==2?"0.5":"0.0"},{"SDR709",sdr?"1":"0"},{nullptr,nullptr}};
        auto compile=[&](const char* name,const char* profile,ComPtr<ID3DBlob>& b){ComPtr<ID3DBlob> errors;HRESULT hr=D3DCompile(kNative7BShader,sizeof(kNative7BShader)-1,"Stage7B",defines,nullptr,name,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,b.GetAddressOf(),errors.GetAddressOf());if(FAILED(hr)&&errors)SyncHdr5ALog(static_cast<const char*>(errors->GetBufferPointer()));return Native7BResult(name,hr);};
        ComPtr<ID3DBlob> vb,pb;if(!compile("VS","vs_5_0",vb)||!compile("PS","ps_5_0",pb)||!Native7BResult("VS create",dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||!Native7BResult("PS create",dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return false;
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;D3D11_QUERY_DESC q{};q.Query=D3D11_QUERY_EVENT;
        return Native7BResult("rasterizer",dev->CreateRasterizerState(&rd,rs.GetAddressOf()))&&Native7BResult("D3D11 event",dev->CreateQuery(&q,event11.GetAddressOf()));
    }

    ComPtr<IDirect3DSurface9> upload;
    bool UploadSDR(IMediaSample* sample, const AM_MEDIA_TYPE& mt, IDirect3DSurface9* dest) {
        const auto& video = *reinterpret_cast<const VIDEOINFOHEADER2*>(mt.pbFormat);
        const bool p210 = mt.subtype.Data1 == FOURCC_P210;
        const LONG stride = video.bmiHeader.biWidth;
        const LONG rows = abs(video.bmiHeader.biHeight);
        const LONG bytes = sample->GetActualDataLength();
        BYTE* data = nullptr;
        if (stride < LONG(W) || stride > 16384 || rows < LONG(H) || rows > 8192 ||
            bytes < 2LL * stride * (rows + (p210 ? rows : rows/2)) ||
            FAILED(sample->GetPointer(&data)) || !data) return false;
        ComPtr<IDirect3DDevice9> device;
        D3DSURFACE_DESC desc{};
        if (FAILED(dest->GetDevice(&device)) || FAILED(dest->GetDesc(&desc)) ||
            desc.Format != D3DFMT_A2R10G10B10 || desc.Width != W || desc.Height != H) return false;
        if (!upload && FAILED(device->CreateOffscreenPlainSurface(W,H,desc.Format,D3DPOOL_SYSTEMMEM,&upload,nullptr))) return false;
        D3DLOCKED_RECT lock{};
        if (FAILED(upload->LockRect(&lock,nullptr,0))) return false;
        DXVA2_ExtendedFormat format{};
        if (video.dwControlFlags & AMCONTROL_COLORINFO_PRESENT) format.value = video.dwControlFlags;
        const bool sd = format.VideoTransferMatrix == MFVideoTransferMatrix_BT601 ||
                        (!format.VideoTransferMatrix && H <= 576);
        const bool fullRange = format.NominalRange == DXVA2_NominalRange_0_255;
        const float yScale = fullRange ? 1.f : 1023.f / 876.f;
        const float cScale = fullRange ? 1.f : 1023.f / 896.f;
        const auto* input = reinterpret_cast<const uint16_t*>(data);
        auto quantize = [](float value) { return UINT(std::clamp(value + .5f, 0.f, 1023.f)); };
        for (UINT y = 0; y < H; ++y) {
            auto* dst = reinterpret_cast<DWORD*>(static_cast<BYTE*>(lock.pBits) + y * lock.Pitch);
            const auto* luma = input + stride*y;
            const auto* uv = input + stride*(rows + (p210 ? y : y/2));
            for (UINT x = 0; x < W; x += 2) {
                const float u = ((uv[x] >> 6) - 512) * cScale;
                const float v = ((uv[x+1] >> 6) - 512) * cScale;
                const float r = (sd ? 1.402f : 1.5748f) * v;
                const float g = sd ? -.344136f*u-.714136f*v : -.187324f*u-.468124f*v;
                const float b = (sd ? 1.772f : 1.8556f) * u;
                for (UINT k = x; k < x+2; ++k) {
                    const float l = ((luma[k] >> 6) - (fullRange ? 0 : 64)) * yScale;
                    dst[k] = 0xc0000000u | (quantize(l+r)<<20) | (quantize(l+g)<<10) | quantize(l+b);
                }
            }
        }
        if (FAILED(upload->UnlockRect()) || FAILED(device->UpdateSurface(upload.Get(),nullptr,dest,nullptr))) return false;
        if (!frames++) SyncHdr5ALog(p210 ? "SDR10 P210 -> RGB10\r\n" : "SDR10 P010 -> RGB10\r\n");
        return true;
    }
    bool Convert(IMediaSample* sample,IDirect3DSurface9* dest,HMONITOR monitor){
        ComPtr<IMediaSampleD3D11> nativeSample;
        if(FAILED(sample->QueryInterface(IID_PPV_ARGS(nativeSample.GetAddressOf())))){SyncHdr5ALog("Stage 7B ERROR non-native input; restart with Hybrid\r\n");return false;}
        ComPtr<ID3D11Texture2D> source;UINT slice=0;
        if(FAILED(nativeSample->GetD3D11Texture(0,source.GetAddressOf(),&slice))||!source||!dev||!ctx||!mutex)return false;
        D3D11_TEXTURE2D_DESC sd{};source->GetDesc(&sd);ComPtr<ID3D11Device> srcdev;source->GetDevice(srcdev.GetAddressOf());
        D3DSURFACE_DESC dd{};ComPtr<IDirect3DDevice9> dd9;
        if(sd.Format!=DXGI_FORMAT_P010||sd.Width<W||sd.Height<H||sd.Width>4096||sd.Height>2304||sd.MipLevels!=1||sd.SampleDesc.Count!=1||slice>=sd.ArraySize||srcdev.Get()!=dev.Get()||FAILED(dest->GetDesc(&dd))||dd.Width!=W||dd.Height!=H||dd.Format!=D3DFMT_A2R10G10B10||FAILED(dest->GetDevice(dd9.GetAddressOf())))return false;
        if(!d9){
            d9=dd9;
            if(!Native7BResult("shared RGB10 texture",d9->CreateTexture(W,H,1,D3DUSAGE_RENDERTARGET,D3DFMT_A2B10G10R10,D3DPOOL_DEFAULT,tex9.GetAddressOf(),&shareHandle))||!shareHandle||!Native7BResult("shared RGB10 surface",tex9->GetSurfaceLevel(0,share9.GetAddressOf()))||!Native7BResult("D3D9 event",d9->CreateQuery(D3DQUERYTYPE_EVENT,event9.GetAddressOf())))return false;
        }
        if(dd9.Get()!=d9.Get())return false;
        if(!displayPeakQueried||displayMonitor!=monitor){
            displayMonitor=monitor;displayPeakNits=Native7BQueryDisplayPeakNits(dev.Get(),monitor);displayPeakPQ=Native7BNitsToPQ(displayPeakNits);displayPeakQueried=true;
            char peakLine[192]{};StringCchPrintfA(peakLine,_countof(peakLine),"Stage 14 display peak: monitor=%p MaxLuminance=%.1f nits (1000 nits fallback if EDID unavailable)\r\n",displayMonitor,displayPeakNits);Native7BStage14Log(peakLine);
        }
        const bool stage14Enabled=Native7BStage14Enabled()&&!sdr;
        Native7BDvConstants frameConstants{};
        frameConstants.targetPeakPQ=displayPeakPQ;
        const char* mode=stage14Enabled?Stage15Read(sample,frameConstants,full):"BASE";
        if(full&&!frameConstants.params.v[0]){
            Native7BStage14Log("Stage15 full range requires valid DV mapping. Frame rejected.\r\n");
            return false;
        }
        if(frames==0||((frames+1)%120)==0){
            char line[256]{};
            StringCchPrintfA(line,_countof(line),"Stage15 frame=%u mode=%s sourcePQ=%.4f targetNits=%.1f shoulder=%d\r\n",
                frames+1,mode,frameConstants.sourceMaxPQ,displayPeakNits,int(frameConstants.enableDtm&&frameConstants.sourceMaxPQ>displayPeakPQ*1.02f));
            Native7BStage14Log(line);
        }
        const double t0=Native7BNow();
        {
            Native7BMutex lock(mutex);if(!lock.held){SyncHdr5ALog("Stage 7B decoder mutex timeout\r\n");return false;}
            if(!plane&&!Init11(sd))return false;
            if(sd.Width!=aw||sd.Height!=ah)return false;
            ctx->CopySubresourceRegion(plane.Get(),0,0,0,0,source.Get(),D3D11CalcSubresource(0,slice,sd.MipLevels),nullptr);
            D3D11_MAPPED_SUBRESOURCE dvMapped{};HRESULT dvMapHr=ctx->Map(dvConstants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&dvMapped);
            if(FAILED(dvMapHr)){Native7BResult("Stage 14 DV constants Map",dvMapHr);return false;}
            std::memcpy(dvMapped.pData,&frameConstants,sizeof(frameConstants));ctx->Unmap(dvConstants.Get(),0);
            D3D11_VIEWPORT vp{0,0,float(W),float(H),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(rs.Get());ctx->IASetInputLayout(nullptr);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
            ID3D11Buffer* cb=dvConstants.Get();ctx->PSSetConstantBuffers(0,1,&cb);
            ctx->GSSetShader(nullptr,nullptr,0);ctx->HSSetShader(nullptr,nullptr,0);ctx->DSSetShader(nullptr,nullptr,0);ctx->OMSetBlendState(nullptr,nullptr,0xffffffff);ctx->OMSetDepthStencilState(nullptr,0);
            ID3D11ShaderResourceView* views[]={yv.Get(),uvv.Get()};ctx->PSSetShaderResources(0,2,views);ID3D11RenderTargetView* out=rtv.Get();ctx->OMSetRenderTargets(1,&out,nullptr);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);ID3D11ShaderResourceView* empty[2]={};ctx->PSSetShaderResources(0,2,empty);ID3D11Buffer* emptyCb=nullptr;ctx->PSSetConstantBuffers(0,1,&emptyCb);
            ctx->CopyResource(share11.Get(),target.Get());ctx->VSSetShader(nullptr,nullptr,0);ctx->PSSetShader(nullptr,nullptr,0);ctx->RSSetState(nullptr);ctx->End(event11.Get());ctx->Flush();
            HRESULT hr;const double start=Native7BNow();while((hr=ctx->GetData(event11.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE&&Native7BNow()-start<2000)SwitchToThread();
            if(hr!=S_OK){Native7BResult("D3D11 fence incomplete",hr);return false;}
        }
        const double t9=Native7BNow();HRESULT hr=d9->StretchRect(share9.Get(),nullptr,dest,nullptr,D3DTEXF_NONE);if(FAILED(hr)){Native7BResult("D3D9 StretchRect",hr);return false;}
        if(FAILED(event9->Issue(D3DISSUE_END)))return false;
        while((hr=event9->GetData(nullptr,0,D3DGETDATA_FLUSH))==S_FALSE&&Native7BNow()-t9<2000)SwitchToThread();
        if(hr!=S_OK){Native7BResult("D3D9 fence incomplete",hr);return false;}
        const double dt=Native7BNow()-t0;
        if (sdr && !frames) SyncHdr5ALog("SDR10 D3D11 P010 -> RGB10\r\n");
        ++frames;sumMs+=dt;maxMs=std::max(maxMs,dt);
        if(frames==1||frames%240==0){char b[240]{};StringCchPrintfA(b,_countof(b),"Stage 7B GPU-only completed=%u meanMs=%.3f maxMs=%.3f; CPU video copies=0\r\n",frames,sumMs/frames,maxMs);SyncHdr5ALog(b);}
        return true;
    }
    void ReleasePipeline(){upload.Reset();event11.Reset();dvConstants.Reset();rs.Reset();ps.Reset();vs.Reset();rtv.Reset();yv.Reset();uvv.Reset();plane.Reset();target.Reset();share11.Reset();event9.Reset();share9.Reset();tex9.Reset();d9.Reset();shareHandle=nullptr;aw=ah=0;displayMonitor=nullptr;displayPeakQueried=false;displayPeakNits=1000.0f;displayPeakPQ=Native7BNitsToPQ(1000.0f);}
    void ReleaseAll(){ReleasePipeline();ctx.Reset();dev.Reset();mutex=nullptr;}
    ~SyncNative7BState(){ReleaseAll();}
};

class CSyncNativePin final:public CBaseInputPin,public ID3D11DecoderConfiguration,public ID3D11DecoderTextureConfiguration {
    CSyncAP& ap;
public:
    CSyncNativePin(CBaseFilter* f,CCritSec* lock,HRESULT* hr,CSyncAP& p):CBaseInputPin(NAME("Sync Native Pin"),f,lock,hr,L"EVR Input0"),ap(p){}
    DECLARE_IUNKNOWN;
    STDMETHODIMP NonDelegatingQueryInterface(REFIID id,void** out) override {
        if (IsTenBitSDR() && !GetEnvironmentVariableW(L"SYNC_SDR10_D3D11",nullptr,0)) return CBaseInputPin::NonDelegatingQueryInterface(id,out);
        if(id==__uuidof(ID3D11DecoderConfiguration))return GetInterface(static_cast<ID3D11DecoderConfiguration*>(this),out);
        if(id==__uuidof(ID3D11DecoderTextureConfiguration))return GetInterface(static_cast<ID3D11DecoderTextureConfiguration*>(this),out);
        return CBaseInputPin::NonDelegatingQueryInterface(id,out);
    }
    STDMETHODIMP QueryId(LPWSTR* id) override {return AMGetWideString(L"EVR Input0",id);}
    HRESULT CheckMediaType(const CMediaType* mt) override {return mt&&Native7BType(*mt)?S_OK:VFW_E_TYPE_NOT_ACCEPTED;}
    HRESULT SetMediaType(const CMediaType* mt) override {
        HRESULT hr=CBaseInputPin::SetMediaType(mt);if(SUCCEEDED(hr))hr=ap.NativeConnectType(*mt);return hr;
    }
    STDMETHODIMP GetAllocator(IMemAllocator** out) override {if(IsTenBitSDR() && !GetEnvironmentVariableW(L"SYNC_SDR10_D3D11",nullptr,0))return CBaseInputPin::GetAllocator(out);if(!out)return E_POINTER;*out=nullptr;return E_NOTIMPL;}
    STDMETHODIMP ReceiveCanBlock() override {return S_OK;}
    STDMETHODIMP ActivateD3D11Decoding(ID3D11Device* d,ID3D11DeviceContext* c,HANDLE h,UINT) override{return ap.NativeActivate(d,c,h);}
    STDMETHODIMP_(UINT) GetD3D11AdapterIndex() override{return ap.NativeAdapterIndex();}
    STDMETHODIMP_(UINT) GetD3D11TextureBindFlags() override{return 0;}
    STDMETHODIMP_(UINT) GetD3D11TextureMiscFlags() override{return 0;}
    STDMETHODIMP Receive(IMediaSample* sample) override {
        if(!sample)return E_POINTER;HRESULT hr=CheckStreaming();if(hr!=S_OK)return hr;
        AM_MEDIA_TYPE* change=nullptr;
        HRESULT typeHr=sample->GetMediaType(&change);
        if(typeHr==S_OK&&change){CMediaType mt(*change);DeleteMediaType(change);change=nullptr;if(FAILED(CheckMediaType(&mt))){ap.NativeCancel();m_pFilter->NotifyEvent(EC_ERRORABORT,VFW_E_TYPE_NOT_ACCEPTED,0);return VFW_E_TYPE_NOT_ACCEPTED;}hr=ap.NativeReceive(sample,mt);if(hr==S_OK)CBaseInputPin::SetMediaType(&mt);}
        else {if(change)DeleteMediaType(change);hr=ap.NativeReceive(sample,m_mt);}
        if(FAILED(hr))m_pFilter->NotifyEvent(EC_ERRORABORT,hr,0);
        return hr;
    }
    STDMETHODIMP BeginFlush() override {ap.NativeCancel();HRESULT hr=CBaseInputPin::BeginFlush();ap.NativeFlush();return hr;}
    STDMETHODIMP EndFlush() override {HRESULT hr=CBaseInputPin::EndFlush();if(SUCCEEDED(hr))ap.NativeEndFlush();return hr;}
    STDMETHODIMP NewSegment(REFERENCE_TIME a,REFERENCE_TIME b,double r) override {ap.NativeSegment(a,r);return CBaseInputPin::NewSegment(a,b,r);}
    STDMETHODIMP EndOfStream() override {HRESULT hr=CheckStreaming();if(hr==S_OK)ap.NativeEOS();return hr;}
    HRESULT BreakConnect() override {ap.NativeDisconnect();return CBaseInputPin::BreakConnect();}
};

// The same outer renderer interface remains visible to MPC-HC. Unlike EVR,
// this inner filter has a real native input pin and does not run another mixer.
class GothSync::CSyncNativeFilter final:public CBaseFilter,public IAMFilterMiscFlags {
    CCritSec lock;
    CSyncAP& ap;
    CSyncNativePin* pin=nullptr;
    CComPtr<IUnknown> position;
public:
    CSyncNativeFilter(LPUNKNOWN owner,HRESULT* hr,CSyncAP& p):CBaseFilter(NAME("Sync Native Filter"),owner,&lock,CLSID_EnhancedVideoRenderer,hr),ap(p){ap.AddRef();pin=new CSyncNativePin(this,&lock,hr,ap);}
    ~CSyncNativeFilter(){position.Release();delete pin;ap.Release();}
    DECLARE_IUNKNOWN;
    STDMETHODIMP NonDelegatingQueryInterface(REFIID id,void** out) override {
        if(id==IID_IAMFilterMiscFlags)return GetInterface(static_cast<IAMFilterMiscFlags*>(this),out);
        if(id==IID_IMediaSeeking||id==IID_IMediaPosition){CAutoLock guard(&lock);if(!position){HRESULT hr=CreatePosPassThru(GetOwner(),FALSE,pin,&position);if(FAILED(hr))return hr;}return position->QueryInterface(id,out);}
        return CBaseFilter::NonDelegatingQueryInterface(id,out);
    }
    STDMETHODIMP_(ULONG) GetMiscFlags() override{return AM_FILTER_MISC_FLAGS_IS_RENDERER;}
    int GetPinCount() override{return 1;}
    CBasePin* GetPin(int n) override{return n==0?pin:nullptr;}
    STDMETHODIMP Pause() override {bool stopped=m_State==State_Stopped;HRESULT hr=CBaseFilter::Pause();if(SUCCEEDED(hr)&&pin->IsConnected())hr=ap.NativePause(stopped);return hr;}
    STDMETHODIMP Run(REFERENCE_TIME start) override {HRESULT hr=CBaseFilter::Run(start);if(SUCCEEDED(hr)&&pin->IsConnected())hr=ap.NativeRun(start);return hr;}
    STDMETHODIMP Stop() override {ap.NativeCancel();HRESULT hr=CBaseFilter::Stop();ap.NativeStop();return hr;}
    STDMETHODIMP GetState(DWORD timeout,FILTER_STATE* state) override {
        HRESULT hr=CBaseFilter::GetState(timeout,state);if(FAILED(hr)||*state!=State_Paused||!pin->IsConnected())return hr;
        const ULONGLONG end=GetTickCount64()+std::min<DWORD>(timeout,5000);
        while(!ap.NativeReady()&&GetTickCount64()<end)Sleep(1);
        return ap.NativeReady()?S_OK:VFW_S_STATE_INTERMEDIATE;
    }
};
