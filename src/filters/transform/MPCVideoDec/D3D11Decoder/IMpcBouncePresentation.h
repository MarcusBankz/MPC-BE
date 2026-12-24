#pragma once
#include <unknwn.h>

// Opt-in contract for a renderer that implements paused reverse presentation.
// Existing renderers need not implement it; absence means fallback.
// The renderer must serialize its ordinary input and this endpoint, retain the
// sample until GPU consumption is submitted, and never wait for graph Run.
// Begin/Submit/End must not wait for graph Run. S_FALSE means pending (Poll).
// S_OK acknowledges renderer command submission, not swap-chain Present.
// Caller must separately validate actual display and avoid holding decoder/GPU locks across redraw.
interface __declspec(uuid("E548CC31-7F11-4B76-AD53-0A5825412601")) IMpcBouncePresentation : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE BeginBounce(ULONGLONG generation) = 0;
    virtual HRESULT STDMETHODCALLTYPE SubmitBounce(ULONGLONG generation, IMediaSample* sample, REFERENCE_TIME mediaPts) = 0;
    virtual HRESULT STDMETHODCALLTYPE PollBounce(ULONGLONG generation, REFERENCE_TIME mediaPts) = 0;
    virtual HRESULT STDMETHODCALLTYPE EndBounce(ULONGLONG generation) = 0;
};
