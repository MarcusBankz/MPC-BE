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

// UI-thread control. Snapshot decoder resources before beginning renderer work.
// Tick returns S_FALSE pending, S_OK acknowledged, S_END exhausted.
interface __declspec(uuid("A75EB696-6E42-44EC-AB0D-AB22D10611E5")) IMpcBounceControl : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE StartNativeBounce(LPCWSTR path, REFERENCE_TIME a,
        REFERENCE_TIME b, REFERENCE_TIME frameDuration, double rate, ULONGLONG generation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TickNativeBounce(ULONGLONG now, REFERENCE_TIME* pts) = 0;
    virtual HRESULT STDMETHODCALLTYPE StopNativeBounce() = 0;
};

// Optional interfaces keep existing control and presentation vtables intact.
interface __declspec(uuid("D06BA115-CE35-41C0-B747-E8903F9DE19E")) IMpcBounceCapture : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE ArmBounceCapture(BOOL enable) = 0;
};

interface __declspec(uuid("1976E725-64E8-45D5-BBAA-3B17039890CB")) IMpcBounceLead : public IUnknown
{
    // S_OK: cache active. S_FALSE: released, resume strictly below *last.
    virtual HRESULT STDMETHODCALLTYPE PlayBounceLead(ULONGLONG generation,
        REFERENCE_TIME target, REFERENCE_TIME* last, REFERENCE_TIME* boundary) = 0;
};
