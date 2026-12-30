#include "foley.hpp"
#include <cstddef>
#include <cstdint>
#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#include "foley_samples.inc"
namespace {
HWAVEOUT device{};
WAVEHDR buffer{};
bool prepared{};
bool open_device() noexcept {
    if (device) return true;
    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_PCM;
    format.nChannels=1;
    format.nSamplesPerSec=24000;
    format.wBitsPerSample=16;
    format.nBlockAlign=2;
    format.nAvgBytesPerSec=48000;
    HWAVEOUT opened{};
    if (waveOutOpen(&opened,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) return false;
    device=opened; return true;
}
void reset_buffer() noexcept {
    if (!device || !prepared) return;
    (void)waveOutReset(device);
    if (waveOutUnprepareHeader(device,&buffer,static_cast<UINT>(sizeof buffer))==MMSYSERR_NOERROR) {
        prepared=false;
        buffer={};
    }
}
}
#endif
namespace chambering::live {
bool play_foley(WeaponClass cls,uint32_t hash) noexcept {
#if defined(_WIN32)
    if (!open_device()) return false;
    reset_buffer();
    if (prepared) return false;
    const int16_t* data=medium; std::size_t bytes=sizeof medium;
    switch (cls) {
        case WeaponClass::Pistol: data=light; bytes=sizeof light; break;
        case WeaponClass::Smg: data=light; bytes=sizeof light; break;
        case WeaponClass::Rifle:
            if (hash==0x5DD5E66Du || hash==0xA13BCF8Eu) { data=heavy; bytes=sizeof heavy; }
            break;
        case WeaponClass::Sniper: data=heavy; bytes=sizeof heavy; break;
        case WeaponClass::Shotgun: data=long_cue; bytes=sizeof long_cue; break;
        default: return false;
    }
    buffer.lpData=reinterpret_cast<LPSTR>(const_cast<int16_t*>(data));
    buffer.dwBufferLength=static_cast<DWORD>(bytes);
    if (waveOutPrepareHeader(device,&buffer,static_cast<UINT>(sizeof buffer))!=MMSYSERR_NOERROR) return false;
    prepared=true;
    if (waveOutWrite(device,&buffer,static_cast<UINT>(sizeof buffer))==MMSYSERR_NOERROR) return true;
    reset_buffer(); return false;
#else
    (void)cls; (void)hash; return false;
#endif
}
void stop_foley() noexcept {
#if defined(_WIN32)
    reset_buffer();
#endif
}
void release_foley() noexcept {
#if defined(_WIN32)
    reset_buffer();
    if (device && !prepared && waveOutClose(device)==MMSYSERR_NOERROR) device=nullptr;
#endif
}
}
