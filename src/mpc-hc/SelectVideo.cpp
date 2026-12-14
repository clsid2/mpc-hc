// SyncRenderer contributors modified this file on 2026-12-14. Licensed under GNU GPL v3 or later.
#include <windows.h>
#include <string>
extern "C" {
#include <libavformat/avformat.h>
}
static bool IsPQVideo(const wchar_t* path, bool& sdr10) {
    if (!path || !*path || GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES) return false;
    wchar_t exe[32768];
    DWORD len=GetModuleFileNameW(nullptr,exe,32768);
    if(!len||len>=32768)return false;
    std::wstring dir(exe,len);
    dir.resize(dir.find_last_of(L"\\/")+1);
    static HMODULE dll=LoadLibraryExW((dir+L"LAVFilters64\\avformat-lav-63.dll").c_str(),nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return false;
    auto open=reinterpret_cast<decltype(&avformat_open_input)>(GetProcAddress(dll,"avformat_open_input"));
    auto close=reinterpret_cast<decltype(&avformat_close_input)>(GetProcAddress(dll,"avformat_close_input"));
    auto info=reinterpret_cast<decltype(&avformat_find_stream_info)>(GetProcAddress(dll,"avformat_find_stream_info"));
    auto best=reinterpret_cast<decltype(&av_find_best_stream)>(GetProcAddress(dll,"av_find_best_stream"));
    auto util=GetModuleHandleW(L"avutil-lav-61.dll");
    if(!util||!open||!close||!info||!best)return false;
    auto set=reinterpret_cast<decltype(&av_dict_set)>(GetProcAddress(util,"av_dict_set"));
    auto release=reinterpret_cast<decltype(&av_dict_free)>(GetProcAddress(util,"av_dict_free"));
    if(!set||!release)return false;
    int n=WideCharToMultiByte(CP_UTF8,0,path,-1,nullptr,0,nullptr,nullptr);
    if(n<=1)return false;
    std::string file(n,0);
    WideCharToMultiByte(CP_UTF8,0,path,-1,file.data(),n,nullptr,nullptr);
    AVDictionary* opts=nullptr;
    set(&opts,"protocol_whitelist","file",0);
    set(&opts,"probesize","4194304",0);
    set(&opts,"analyzeduration","1500000",0);
    AVFormatContext* ctx=nullptr;
    int result=open(&ctx,file.c_str(),nullptr,&opts);
    release(&opts);
    if(result<0)return false;
    info(ctx,nullptr);
    int i=best(ctx,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);
    bool pq=false;
    if(i>=0){
        const auto* v=ctx->streams[i]->codecpar;
        if (v && v->width > 0 && v->height > 0 && v->width <= 4096 && v->height <= 2304 &&
            (v->field_order == AV_FIELD_PROGRESSIVE || v->field_order == AV_FIELD_UNKNOWN)) {
            const bool tenBit = v->format == AV_PIX_FMT_YUV420P10LE || v->format == AV_PIX_FMT_P010LE ||
                                v->format == AV_PIX_FMT_YUV422P10LE;
            const bool standard = v->color_trc == AVCOL_TRC_BT709 || v->color_trc == AVCOL_TRC_UNSPECIFIED ||
                                  v->color_trc == AVCOL_TRC_SMPTE170M || v->color_trc == AVCOL_TRC_IEC61966_2_1;
            sdr10 = tenBit && standard && v->color_primaries != AVCOL_PRI_BT2020;
            if (sdr10 && v->format == AV_PIX_FMT_YUV420P10LE && v->color_range != AVCOL_RANGE_JPEG &&
                (v->color_space == AVCOL_SPC_BT709 || (v->color_space == AVCOL_SPC_UNSPECIFIED && v->height > 576)))
                SetEnvironmentVariableW(L"SYNC_SDR10_D3D11", L"1");
        }
        pq=v && v->color_trc==AVCOL_TRC_SMPTE2084 && v->width<=4096 && v->height<=2304 &&
            (v->format==AV_PIX_FMT_YUV420P10LE || v->format==AV_PIX_FMT_P010LE || v->format==AV_PIX_FMT_NONE);
    }
    close(&ctx);
    return pq;
}
void SelectVideoPipeline(const wchar_t* path) {
    SetEnvironmentVariableW(L"SYNC_SDR10_D3D11", nullptr);
    bool sdr10 = false;
    const bool pq = IsPQVideo(path, sdr10);
    SetEnvironmentVariableW(L"SYNC_SDR10", sdr10 ? L"1" : nullptr);
    for(auto key:{L"SYNC_HDR7B_NATIVE",L"SYNC_HDR4D_RGB10",L"SYNC_HDR5A_DXGI",L"SYNC_HDR14_DV_DTM"})
        SetEnvironmentVariableW(key,(pq || sdr10)?L"1":nullptr);
    wchar_t temp[MAX_PATH];
    DWORD n=GetTempPathW(MAX_PATH,temp);
    if(n&&n<MAX_PATH){
        HANDLE log=CreateFileW((std::wstring(temp)+L"SyncRenderer_Auto.log").c_str(),FILE_APPEND_DATA,
            FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(log!=INVALID_HANDLE_VALUE){
            const char* msg=pq?"HDR PQ - native\r\n":sdr10?"SDR10 RGB10\r\n":"SDR or unknown - EVR\r\n";
            DWORD bytes=0;WriteFile(log,msg,lstrlenA(msg),&bytes,nullptr);CloseHandle(log);
        }
    }
}
