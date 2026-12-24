#pragma once
#include <unknwn.h>

// Opt-in contract for a renderer that implements paused reverse presentation.
// Existing renderers need not implement it; absence means fallback.
// The renderer must serialize its ordinary input and this endpoint, retain the
// sample until GPU consumption is submitted, and never wait for graph Run.
// Begin/Submit/End are nonblocking; S_OK on Submit means actual presentation
// acknowledged, S_FALSE means pending (Poll), any failure aborts the session.
interface __declspec(uuid("E548CC31-7F11-4B76-AD53-0A5825412601")) IMpcBouncePresentation : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE BeginBounce(ULONGLONG generation) = 0;
    virtual HRESULT STDMETHODCALLTYPE SubmitBounce(ULONGLONG generation, IMediaSample* sample, REFERENCE_TIME mediaPts) = 0;
    virtual HRESULT STDMETHODCALLTYPE PollBounce(ULONGLONG generation, REFERENCE_TIME mediaPts) = 0;
    virtual HRESULT STDMETHODCALLTYPE EndBounce(ULONGLONG generation) = 0;
};
