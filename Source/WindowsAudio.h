#pragma once
// Lee M4A/AAC en Windows con Media Foundation y lo mezcla a mono.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <functional>
#include <vector>

inline bool readWithWindows(const wchar_t* path, std::vector<float>& mono, double& sampleRate,
                            const std::function<bool()>& stop) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(MFStartup(MF_VERSION))) {
        IMFSourceReader* reader = nullptr;
        IMFMediaType* wanted = nullptr;
        IMFMediaType* actual = nullptr;
        const DWORD stream = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;
        UINT32 channels = 0, rate = 0;
        if (SUCCEEDED(MFCreateSourceReaderFromURL(path, nullptr, &reader))
            && SUCCEEDED(MFCreateMediaType(&wanted))
            && SUCCEEDED(wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
            && SUCCEEDED(wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float))
            && SUCCEEDED(reader->SetCurrentMediaType(stream, nullptr, wanted))
            && SUCCEEDED(reader->GetCurrentMediaType(stream, &actual))
            && SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels))
            && SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate))
            && channels > 0 && rate > 0) {
            sampleRate = rate;
            const size_t limit = (size_t) rate * 600;   // 10 minutos
            while (mono.size() < limit && !stop()) {
                DWORD flags = 0;
                IMFSample* sample = nullptr;
                if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample))) break;
                if (sample != nullptr) {
                    IMFMediaBuffer* buffer = nullptr;
                    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))) {
                        BYTE* data = nullptr;
                        DWORD bytes = 0;
                        if (SUCCEEDED(buffer->Lock(&data, nullptr, &bytes))) {
                            const float* x = reinterpret_cast<const float*>(data);
                            for (size_t i = 0; i + channels <= bytes / sizeof(float); i += channels) {
                                float s = 0;
                                for (UINT32 c = 0; c < channels; ++c) s += x[i + c];
                                mono.push_back(s / (float) channels);
                            }
                            buffer->Unlock();
                        }
                        buffer->Release();
                    }
                    sample->Release();
                }
                if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) break;
            }
        }
        if (actual) actual->Release();
        if (wanted) wanted->Release();
        if (reader) reader->Release();
        MFShutdown();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return !mono.empty();
}
#endif
